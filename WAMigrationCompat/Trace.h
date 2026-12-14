// Only the first message stanza after a manual test is selected.
// Keep a short-lived SHA-256 digest for matching, never log identifiers.
#import <CommonCrypto/CommonDigest.h>
@interface NSObject (WAMCAttributes)
- (id)stanza;
- (id)stanzaIDs;
- (id)rawType;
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
        id enc = [node respondsToSelector:@selector(firstChildWithName:)] ? [node firstChildWithName:@"enc"] : nil;
        id version = [enc respondsToSelector:@selector(attributeByName:sanitize:)] ? textAttr(enc,@"v") : nil;
        NSString *v = [version respondsToSelector:@selector(integerValue)] ? @([version integerValue]).stringValue : @"?";
        [lines addObject:[NSString stringWithFormat:@"%@ • %@ • %@ v%@",role,addressType(user),format,v]];
    }
    NSString *meta = [stanza firstChildWithName:@"meta"] ? @"yes" : @"no";
    NSString *participantsHash = [stanza attributeByName:@"phash"] ? @"yes" : @"no";
    return [NSString stringWithFormat:@"To %@ • direct %@\nTargets %d • with enc %d\n%@%@\nIdentity %@ • phash %@ • meta %@",
            addressType(dest),formatOf(stanza),total,encrypted,[lines componentsJoinedByString:@"\n"],total>5?@"\n…":@"",
            [stanza firstChildWithName:@"device-identity"] ? @"yes":@"no",participantsHash,meta];
}

static NSData *digestOf(id value) {
    if (![value isKindOfClass:NSString.class] || ![value length] || [value length] > 512) return nil;
    NSData *data = [value dataUsingEncoding:NSUTF8StringEncoding];
    if (!data.length) return nil;
    unsigned char bytes[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(data.bytes,(CC_LONG)data.length,bytes);
    return [NSData dataWithBytes:bytes length:sizeof bytes];
}
static NSString *shortCode(NSData *digest);
static NSString *queryStatus;
#import "Delivery.h"
#import "Route.h"
static void armTest(BOOL account,id peer) {
    __block NSUInteger test;
    @synchronized(traceLock) {
        test = ++generation;
        trialResult = nil; expectedID = nil;
        backfillState = hashState = dropState = nil;
        trial = account;
        trialPeer = peer;
        deadline = CACurrentMediaTime() + 30;
        token = nil;
        selected = NO;
        ackSummary = receiptSummary = routeSummary = nil;
        watching = YES;
    }
    if (peer) dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 30*NSEC_PER_SEC),dispatch_get_main_queue(),^{
        @synchronized(traceLock) {
            if (test == generation) { deadline = 0; trialPeer = nil; }
        }
    });
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 90 * NSEC_PER_SEC),dispatch_get_main_queue(),^{
        @synchronized(traceLock) {
            if (test == generation) { watching = NO; token = nil; expectedID = nil; }
        }
    });
}

static void recordType(id type) {
    if (!type) type = @"untyped";
    if (![@[@"untyped",@"delivery",@"retry",@"read",@"sender",@"error",@"inactive",@"played"] containsObject:type]) type = @"other";
    if (!receiptSummary) receiptSummary = type;
    else if (![receiptSummary containsString:type]) receiptSummary = [receiptSummary stringByAppendingFormat:@", %@",type];
}
static void inspectBatch(id wrapper) {
    if (!watching) return;
    @try {
        id stanza = [wrapper respondsToSelector:@selector(stanza)] ? [wrapper stanza] : wrapper;
        if (![stanza isKindOfClass:NSClassFromString(@"XMPPReceiptStanza")]) return;
        id ids = [stanza stanzaIDs];
        if (![ids conformsToProtocol:@protocol(NSFastEnumeration)]) return;
        id type = [stanza rawType];
        for (id item in ids) {
            NSData *candidate = digestOf(item);
            @synchronized(traceLock) {
                if (!watching || !token) return;
                if ([token isEqual:candidate]) { recordType(type); return; }
            }
        }
    } @catch (NSException *exception) { /* Observation is optional. */ }
}
static void inspectStanza(id stanza, int kind, id connection) {
    if (!watching) return;
    if (kind && [stanza respondsToSelector:@selector(stanza)]) stanza = [stanza stanza];
    if (![stanza respondsToSelector:@selector(attributeByName:sanitize:)]) return;
    NSString *identifier = textAttr(stanza,@"id");
    NSData *digest = digestOf(identifier);
    if (!digest) return;
    @synchronized(traceLock) {
        if (!watching) return;
        if (kind == 0) {
            if (!token) {
                if (expectedID && ![digest isEqual:expectedID]) return;
                if (expectedID) trialResult = @"ID input LID • send matched";
                token = digest;
                selected = YES;
                @try { routeSummary = [NSString stringWithFormat:@"Send %@ • %@",shortCode(digest),routes(stanza,connection)]; }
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
            if (!ackSummary) ackSummary = [NSString stringWithFormat:@"ACK error %@ • refresh %@ • hash %@",code,flag,textAttr(stanza,@"phash") ? @"yes" : @"no"];
        } else {
            id type = textAttr(stanza,@"type");
            recordType(type);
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
        @synchronized(traceLock) { watching = NO; token = nil; expectedID = nil; selected = YES; routeSummary = @"Inspection failed"; }
    }
}
static void receipt26(id obj,SEL cmd,id stanza) {
    inspectBatch(stanza);
    observe(stanza,2,obj);
    newReceipt(obj,cmd,stanza);
}
static void rawAck(id obj,SEL cmd,id stanza) {
    observe(stanza,1,obj);
    originalRawAck(obj,cmd,stanza);
}
static void receipt(id obj,SEL cmd,id stanza,id date,BOOL nse) {
    inspectBatch(stanza);
    observe(stanza,2,obj);
    originalReceipt(obj,cmd,stanza,date,nse);
}
static NSString *traceStatus(void) {
    @synchronized(traceLock) {
        if (!originalRawAck || (!originalReceipt && !newReceipt)) return @"Trace hooks unavailable";
        if (!generation || (!watching && !selected && !deadline)) return @"Test idle";
        if (!selected) return watching ? @"Waiting for next message" : @"No message ID captured";
        return [NSString stringWithFormat:@"%@ • %@\nReceipt types: %@\n%@",watching ? @"Tracking" : @"Ended",ackSummary ?: @"No matching ACK observed",receiptSummary ?: @"none observed",routeSummary ?: @""];
    }
}
