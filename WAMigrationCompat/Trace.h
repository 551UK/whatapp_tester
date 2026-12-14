// Only the first message stanza after a manual test is selected.
// Keep a short-lived SHA-256 digest for matching, never log identifiers.
#import <CommonCrypto/CommonDigest.h>
@interface NSObject (WAMCAttributes)
- (id)stanza;
- (id)attributeByName:(NSString *)key sanitize:(BOOL)sanitize;
@end

static void (*originalRawAck)(id,SEL,id);
static void (*originalReceipt)(id,SEL,id,id,BOOL);
static NSObject *traceLock;
static NSData *token;
static NSString *ackSummary, *receiptSummary;
static atomic_bool watching;
static NSUInteger generation;
static BOOL selected;

static void armTest(void) {
    __block NSUInteger test;
    @synchronized(traceLock) {
        test = ++generation;
        token = nil;
        selected = NO;
        ackSummary = receiptSummary = nil;
        watching = YES;
    }
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 90 * NSEC_PER_SEC),dispatch_get_main_queue(),^{
        @synchronized(traceLock) {
            if (test == generation) { watching = NO; token = nil; }
        }
    });
}

static void observe(id stanza, int kind) {
    if (!watching) return;
    if (kind && [stanza respondsToSelector:@selector(stanza)]) stanza = [stanza stanza];
    if (![stanza respondsToSelector:@selector(attributeByName:sanitize:)]) return;
    NSString *identifier = [stanza attributeByName:@"id" sanitize:NO];
    if (![identifier isKindOfClass:NSString.class] || !identifier.length || identifier.length > 512) return;
    NSData *data = [identifier dataUsingEncoding:NSUTF8StringEncoding];
    if (!data.length) return;
    unsigned char bytes[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(data.bytes,(CC_LONG)data.length,bytes);
    NSData *digest = [NSData dataWithBytes:bytes length:sizeof bytes];
    @synchronized(traceLock) {
        if (!watching) return;
        if (kind == 0) {
            if (!token) { token = digest; selected = YES; }
            return;
        }
        if (![digest isEqual:token]) return;
        if (kind == 1) {
            id cls = [stanza attributeByName:@"class" sanitize:NO];
            if (![cls isEqual:@"message"]) return;
            id error = [stanza attributeByName:@"error" sanitize:NO];
            id refresh = [stanza attributeByName:@"refresh_lid" sanitize:NO];
            NSString *code = !error ? @"absent" : [error respondsToSelector:@selector(longLongValue)] ? [@( [error longLongValue] ) stringValue] : @"unknown";
            NSString *flag = !refresh ? @"absent" : [refresh respondsToSelector:@selector(boolValue)] ? ([refresh boolValue] ? @"yes" : @"no") : @"unknown";
            if (!ackSummary) ackSummary = [NSString stringWithFormat:@"ACK error %@, refresh_lid %@",code,flag];
        } else {
            id type = [stanza attributeByName:@"type" sanitize:NO];
            if (!type) type = @"untyped";
            if (![@[@"untyped",@"delivery",@"retry",@"read",@"sender",@"error",@"inactive",@"played"] containsObject:type]) type = @"other";
            if (!receiptSummary) receiptSummary = type;
            else if (![receiptSummary containsString:type]) receiptSummary = [receiptSummary stringByAppendingFormat:@", %@",type];
        }
    }
}
static void rawAck(id obj,SEL cmd,id stanza) {
    observe(stanza,1);
    originalRawAck(obj,cmd,stanza);
}
static void receipt(id obj,SEL cmd,id stanza,id date,BOOL nse) {
    observe(stanza,2);
    originalReceipt(obj,cmd,stanza,date,nse);
}
static NSString *traceStatus(void) {
    @synchronized(traceLock) {
        if (!originalRawAck || !originalReceipt) return @"Trace hooks unavailable";
        if (!generation) return @"Test idle";
        if (!selected) return watching ? @"Waiting for next message" : @"No message ID captured";
        return [NSString stringWithFormat:@"%@ • %@\nReceipt types: %@",watching ? @"Tracking" : @"Ended",ackSummary ?: @"No matching ACK observed",receiptSummary ?: @"none observed"];
    }
}
