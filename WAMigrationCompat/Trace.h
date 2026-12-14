// Only the first message stanza after a manual test is selected.
// Keep a short-lived SHA-256 digest for matching, never log identifiers.
#import <CommonCrypto/CommonDigest.h>
@interface NSObject (WAMCAttributes)
- (id)stanza;
- (id)firstChildWithName:(NSString *)name;
- (id)childrenWithName:(NSString *)name;
- (id)attributeByName:(NSString *)name;
- (id)toRemoteJID;
- (id)deviceJIDValue;
- (id)userJID;
- (id)userContext;
- (id)accountProvider;
- (BOOL)isEqualToSelfUserJID:(id)user;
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

static NSString *routeSummary;

static NSString *addressType(id user) {
    if ([user isKindOfClass:NSClassFromString(@"WALIDUserJID")]) return @"LID";
    if ([user isKindOfClass:NSClassFromString(@"WAPhoneNumberUserJID")]) return @"phone";
    return @"unknown";
}

// Match the explicit participant targets on this stanza only. A different
// address domain can refer to the same person, so keep unmatched counts.
static NSString *routes(id stanza,id connection) {
    if (![stanza respondsToSelector:@selector(firstChildWithName:)]) return @"Targets unavailable";
    id participants = [stanza firstChildWithName:@"participants"];
    id targets = [participants respondsToSelector:@selector(childrenWithName:)] ? [participants childrenWithName:@"to"] : nil;
    id dest = [stanza respondsToSelector:@selector(toRemoteJID)] ? [stanza toRemoteJID] : nil;
    if ([dest respondsToSelector:@selector(userJID)]) dest = [dest userJID];
    id context = [connection respondsToSelector:@selector(userContext)] ? [connection userContext] : nil;
    id provider = [context respondsToSelector:@selector(accountProvider)] ? [context accountProvider] : nil;
    BOOL canCheck = [provider respondsToSelector:@selector(isEqualToSelfUserJID:)];
    int chat = 0, own = 0, other = 0, encrypted = 0, lid = 0, phone = 0;
    BOOL direct = [stanza firstChildWithName:@"enc"] != nil;
    if (targets && ![targets conformsToProtocol:@protocol(NSFastEnumeration)]) return @"Targets unreadable";
    for (id node in targets) {
        id attr = [node respondsToSelector:@selector(attributeByName:)] ? [node attributeByName:@"jid"] : nil;
        id device = [attr respondsToSelector:@selector(deviceJIDValue)] ? [attr deviceJIDValue] : nil;
        id user = [device respondsToSelector:@selector(userJID)] ? [device userJID] : nil;
        NSString *kind = addressType(user);
        if ([kind isEqual:@"LID"]) ++lid;
        if ([kind isEqual:@"phone"]) ++phone;
        if (user && canCheck && [provider isEqualToSelfUserJID:user]) ++own;
        else if (user && [user isEqual:dest]) {
            ++chat;
            if ([node respondsToSelector:@selector(firstChildWithName:)] && [node firstChildWithName:@"enc"]) ++encrypted;
        } else ++other;
    }
    return [NSString stringWithFormat:@"To %@ • direct enc %@\nChat %d (enc %d), own %@, unmatched %d\nTargets by ID: phone %d, LID %d",
            addressType(dest),direct ? @"yes":@"no",chat,encrypted,canCheck ? (id)@(own) : @"?",other,phone,lid];
}

static void armTest(void) {
    __block NSUInteger test;
    @synchronized(traceLock) {
        test = ++generation;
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

static void observe(id stanza, int kind, id connection) {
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
    observe(stanza,1,obj);
    originalRawAck(obj,cmd,stanza);
}
static void receipt(id obj,SEL cmd,id stanza,id date,BOOL nse) {
    observe(stanza,2,obj);
    originalReceipt(obj,cmd,stanza,date,nse);
}
static NSString *traceStatus(void) {
    @synchronized(traceLock) {
        if (!originalRawAck || !originalReceipt) return @"Trace hooks unavailable";
        if (!generation) return @"Test idle";
        if (!selected) return watching ? @"Waiting for next message" : @"No message ID captured";
        return [NSString stringWithFormat:@"%@ • %@\nReceipt types: %@\n%@",watching ? @"Tracking" : @"Ended",ackSummary ?: @"No matching ACK observed",receiptSummary ?: @"none observed",routeSummary ?: @""];
    }
}
