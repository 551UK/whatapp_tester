// Match asynchronous app-level delivery decisions against the trace digest.
// These callbacks always return WhatsApp's original decision.
@interface NSObject (WAMCDelivery)
- (id)stanzaID;
@end
static BOOL (*backfillOriginal)(id,SEL,id,id);
static void (*mismatchOriginal)(id,SEL,id,BOOL);
static void (*dropOriginal)(id,SEL,id,long long);
static double (*delayOriginal)(id,SEL,id,NSUInteger);
static void (*pendingOriginal)(id,SEL,NSUInteger);
static atomic_bool syncWindow;
static atomic_int delayObserved, dispatchObserved;
static NSString *backfillState, *hashState, *dropState;
static BOOL matchesTrace(id message) {
    if (!watching || !token || ![message respondsToSelector:@selector(stanzaID)]) return NO;
    id key = [message stanzaID];
    if (![key isKindOfClass:NSString.class] || ![key length] || [key length] > 512) return NO;
    NSData *bytes = [key dataUsingEncoding:NSUTF8StringEncoding];
    if (!bytes.length) return NO;
    unsigned char digest[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(bytes.bytes,(CC_LONG)bytes.length,digest);
    return [token isEqual:[NSData dataWithBytes:digest length:sizeof digest]];
}
static BOOL backfill(id obj,SEL sel,id message,id serverHash) {
    BOOL result = backfillOriginal(obj,sel,message,serverHash);
    if (watching) @synchronized(traceLock) {
        if (matchesTrace(message))
            backfillState = [NSString stringWithFormat:@"Server hash %@ • backfill %@",
                [serverHash respondsToSelector:@selector(length)] && [serverHash length] ? @"yes":@"no",result?@"yes":@"no"];
    }
    return result;
}
static void mismatch(id obj,SEL sel,id message,BOOL revoke) {
    if (watching) @synchronized(traceLock) {
        if (matchesTrace(message)) hashState = @"Device hash mismatch reported";
    }
    mismatchOriginal(obj,sel,message,revoke);
}
static void drop(id obj,SEL sel,id message,long long reason) {
    if (watching) @synchronized(traceLock) {
        if (matchesTrace(message)) dropState = [NSString stringWithFormat:@"Drop reason %lld",reason];
    }
    dropOriginal(obj,sel,message,reason);
}
static double delayProbe(id obj,SEL sel,id key,NSUInteger context) {
    double seconds = delayOriginal(obj,sel,key,context);
    if (syncWindow && context == 6 && isfinite(seconds))
        delayObserved = seconds > 0 ? (int)MIN(ceil(seconds),2147483647.0) : 0;
    return seconds;
}
static void dispatchProbe(id obj,SEL sel,NSUInteger context) {
    if (syncWindow && context == 6) dispatchObserved = 1;
    pendingOriginal(obj,sel,context);
}
static NSString *deliveryReport(void) {
    NSMutableArray *lines = [NSMutableArray array];
    if (queryStatus) {
        [lines addObject:queryStatus];
        int seconds = atomic_load(&delayObserved);
        NSString *time = seconds < 0 ? @"unseen" : [NSString stringWithFormat:@"%ds",seconds];
        [lines addObject:[NSString stringWithFormat:@"Delay %@ • dispatch %@",time,dispatchObserved?@"seen":@"unseen"]];
    }
    @synchronized(traceLock) {
        if (backfillState) [lines addObject:backfillState];
        if (hashState) [lines addObject:hashState];
        if (dropState) [lines addObject:dropState];
    }
    return [lines componentsJoinedByString:@"\n"];
}
