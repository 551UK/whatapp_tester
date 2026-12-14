// Only the first message stanza after a manual test is selected.
// Keep a short-lived SHA-256 digest for matching, never log identifiers.
#import <CommonCrypto/CommonDigest.h>
@interface NSObject (WAMCAttributes)
- (id)stanza;
- (id)firstChildWithName:(NSString *)name;
- (id)childrenWithName:(NSString *)name;
- (id)attributeByName:(NSString *)name;
- (id)userJIDValue;
- (id)stringValue_sanitize:(BOOL)sanitize;
- (id)deviceJIDValue;
- (id)userJID;
- (id)userContext;
- (id)accountProvider;
- (BOOL)isEqualToSelfUserJID:(id)user;
- (id)attributeByName:(NSString *)key sanitize:(BOOL)sanitize;
@end

static void (*newReceipt)(id,SEL,id);
static void (*originalRawAck)(id,SEL,id);
static void (*originalReceipt)(id,SEL,id,id,BOOL);
static NSObject *traceLock;
static NSData *token;
static NSString *ackSummary, *receiptSummary;
static atomic_bool watching;
static NSUInteger generation;
static BOOL selected;

static NSString *routeSummary;

static NSString *addressType(id user) {
    if ([user isKindOfClass:NSClassFromString(@"WALIDUserJID")]) return @"LID";
    if ([user isKindOfClass:NSClassFromString(@"WAPhoneNumberUserJID")]) return @"phone";
    return @"unknown";
}

static id textAttr(id obj, NSString *key) {
    id value = [obj attributeByName:key sanitize:NO];
    if ([value respondsToSelector:@selector(stringValue_sanitize:)]) return [value stringValue_sanitize:NO];
    return value;
}

static NSString *formatOf(id node) {
    if (![node respondsToSelector:@selector(firstChildWithName:)]) return @"unknown";
    id enc = [node firstChildWithName:@"enc"];
    if (!enc) return @"none";
    id type = textAttr(enc,@"type");
    return type && [@[@"msg",@"pkmsg",@"skmsg"] containsObject:type] ? type : @"other";
}

// Read the typed address attribute directly. Account aliases can differ.
// Always check for an enc element even if the address could not be resolved.
static NSString *routes(id stanza,id connection) {
    if (![stanza respondsToSelector:@selector(firstChildWithName:)]) return @"Targets unavailable";
    id participants = [stanza firstChildWithName:@"participants"];
    id targets = [participants respondsToSelector:@selector(childrenWithName:)] ? [participants childrenWithName:@"to"] : nil;
    id address = [stanza attributeByName:@"to"];
    id dest = [address respondsToSelector:@selector(userJIDValue)] ? [address userJIDValue] : nil;
    if (!dest && [address respondsToSelector:@selector(deviceJIDValue)]) {
        id device = [address deviceJIDValue];
        if ([device respondsToSelector:@selector(userJID)]) dest = [device userJID];
    }
    id context = [connection respondsToSelector:@selector(userContext)] ? [connection userContext] : nil;
    id provider = [context respondsToSelector:@selector(accountProvider)] ? [context accountProvider] : nil;
    BOOL canCheck = [provider respondsToSelector:@selector(isEqualToSelfUserJID:)];
    if (targets && ![targets conformsToProtocol:@protocol(NSFastEnumeration)]) return @"Targets unreadable";
    int total = 0, encrypted = 0;
    NSMutableArray *lines = [NSMutableArray array];
    for (id node in targets) {
        NSString *format = formatOf(node);
        ++total;
        if (![format isEqual:@"none"] && ![format isEqual:@"unknown"]) ++encrypted;
        if (total > 5) continue;
        id attr = [node respondsToSelector:@selector(attributeByName:)] ? [node attributeByName:@"jid"] : nil;
        id device = [attr respondsToSelector:@selector(deviceJIDValue)] ? [attr deviceJIDValue] : nil;
        id user = [device respondsToSelector:@selector(userJID)] ? [device userJID] : nil;
        NSString *role = @"unmatched";
        if (user && canCheck && [provider isEqualToSelfUserJID:user]) role = @"own";
        else if (user && [user isEqual:dest]) role = @"chat";
        [lines addObject:[NSString stringWithFormat:@"%@ • %@ • %@",role,addressType(user),format]];
    }
    return [NSString stringWithFormat:@"To %@ • direct %@\nTargets %d • with enc %d\n%@%@\nIdentity %@ • phash %@",
            addressType(dest),formatOf(stanza),total,encrypted,[lines componentsJoinedByString:@"\n"],total>5?@"\n…":@"",
            [stanza firstChildWithName:@"device-identity"] ? @"yes":@"no",[stanza attributeByName:@"phash"] ? @"yes":@"no"];
}

// Only change the native one-to-one selector before the first outgoing
// stanza. No JIDs, keys, session records or ciphertext are rewritten.
static long long (*nativeAddressMode)(id,SEL);
static BOOL trial;
static int modeReads;
static long long lastMode;
static NSTimeInterval deadline;
static long long addressMode(id obj,SEL cmd) {
    long long actual = nativeAddressMode(obj,cmd);
    if (!watching) return actual;
    @synchronized(traceLock) {
        if (!watching || selected || CACurrentMediaTime() >= deadline) return actual;
        ++modeReads;
        lastMode = actual;
        return trial && actual >= 0 && actual <= 2 ? 2 : actual;
    }
}
static NSString *modeReport(void) {
    @synchronized(traceLock) {
        if (!nativeAddressMode) return @"Address test unavailable";
        if (!generation) return @"Default routing";
        NSString *label = trial ? @"Account test" : @"Default";
        if (!modeReads) return [label stringByAppendingString:@" • no mode reads"];
        return [NSString stringWithFormat:@"%@ • reads %d • native %lld",label,modeReads,lastMode];
    }
}
static void armTest(BOOL account) {
    __block NSUInteger test;
    @synchronized(traceLock) {
        test = ++generation;
        modeReads = 0;
        trial = account;
        deadline = CACurrentMediaTime() + 30;
        token = nil;
        selected = NO;
        ackSummary = receiptSummary = routeSummary = nil;
        watching = YES;
    }
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 90 * NSEC_PER_SEC),dispatch_get_main_queue(),^{
        @synchronized(traceLock) {
            if (test == generation) { watching = NO; token = nil; }
        }
    });
}

static void inspectStanza(id stanza, int kind, id connection) {
    if (!watching) return;
    if (kind && [stanza respondsToSelector:@selector(stanza)]) stanza = [stanza stanza];
    if (![stanza respondsToSelector:@selector(attributeByName:sanitize:)]) return;
    NSString *identifier = textAttr(stanza,@"id");
    if (![identifier isKindOfClass:NSString.class] || !identifier.length || identifier.length > 512) return;
    NSData *data = [identifier dataUsingEncoding:NSUTF8StringEncoding];
    if (!data.length) return;
    unsigned char bytes[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(data.bytes,(CC_LONG)data.length,bytes);
    NSData *digest = [NSData dataWithBytes:bytes length:sizeof bytes];
    @synchronized(traceLock) {
        if (!watching) return;
        if (kind == 0) {
            if (!token) {
                token = digest;
                selected = YES;
                @try { routeSummary = routes(stanza,connection); }
                @catch (NSException *exception) { routeSummary = @"Target lookup unavailable"; }
            }
            return;
        }
        if (![digest isEqual:token]) return;
        if (kind == 1) {
            id cls = textAttr(stanza,@"class");
            if (![cls isEqual:@"message"]) return;
            id error = textAttr(stanza,@"error");
            id refresh = textAttr(stanza,@"refresh_lid");
            NSString *code = !error ? @"absent" : [error respondsToSelector:@selector(longLongValue)] ? [@( [error longLongValue] ) stringValue] : @"unknown";
            NSString *flag = !refresh ? @"absent" : [refresh respondsToSelector:@selector(boolValue)] ? ([refresh boolValue] ? @"yes" : @"no") : @"unknown";
            if (!ackSummary) ackSummary = [NSString stringWithFormat:@"ACK error %@, refresh_lid %@",code,flag];
        } else {
            id type = textAttr(stanza,@"type");
            if (!type) type = @"untyped";
            if (![@[@"untyped",@"delivery",@"retry",@"read",@"sender",@"error",@"inactive",@"played"] containsObject:type]) type = @"other";
            if (!receiptSummary) receiptSummary = type;
            else if (![receiptSummary containsString:type]) receiptSummary = [receiptSummary stringByAppendingFormat:@", %@",type];
        }
    }
}
static void observe(id stanza,int kind,id connection) {
    if (!watching) return;
    if (kind == 0) {
        @synchronized(traceLock) { deadline = 0; }
    }
    @try { inspectStanza(stanza,kind,connection); }
    @catch (NSException *exception) {
        @synchronized(traceLock) { watching = NO; token = nil; selected = YES; routeSummary = @"Inspection failed"; }
    }
}
static void receipt26(id obj,SEL cmd,id stanza) {
    observe(stanza,2,obj);
    newReceipt(obj,cmd,stanza);
}
static void rawAck(id obj,SEL cmd,id stanza) {
    observe(stanza,1,obj);
    originalRawAck(obj,cmd,stanza);
}
static void receipt(id obj,SEL cmd,id stanza,id date,BOOL nse) {
    observe(stanza,2,obj);
    originalReceipt(obj,cmd,stanza,date,nse);
}
static NSString *traceStatus(void) {
    @synchronized(traceLock) {
        if (!originalRawAck || (!originalReceipt && !newReceipt)) return @"Trace hooks unavailable";
        if (!generation) return @"Test idle";
        if (!selected) return watching ? @"Waiting for next message" : @"No message ID captured";
        return [NSString stringWithFormat:@"%@ • %@\nReceipt types: %@\n%@",watching ? @"Tracking" : @"Ended",ackSummary ?: @"No matching ACK observed",receiptSummary ?: @"none observed",routeSummary ?: @""];
    }
}
