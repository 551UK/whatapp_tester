// Only the UI send transaction on the current thread can see the alias.
// Never edit an already encrypted stanza, contact record or security session.
@interface NSObject (WAMCTransaction)
- (id)chatSession;
- (id)managedChatSession;
- (id)chatJID;
- (id)accountService;
- (id)fetchLIDForUserJID:(id)user;
- (id)fetchPhoneNumberForUserJID:(id)user;
- (id)lidUserJID;
- (id)lidDeviceJID;
- (BOOL)isIndividualChat;
- (BOOL)isMessageYourself;
@end
typedef id (*InsertFn)(id,SEL,int,unsigned long long,BOOL,id,id,id,id,BOOL);
static InsertFn nativeInsert;
static id (*mutableChat)(id,SEL), (*managedChat)(id,SEL);
static BOOL trial;
static id trialPeer;
static NSTimeInterval deadline;
static NSString *trialResult;
static NSString *const scopeKey = @"com.551uk.wamigrationcompat.insert";
static BOOL available(void) { return nativeInsert && mutableChat && managedChat; }
static NSString *modeReport(void) {
    @synchronized(traceLock) {
        if (!available()) return @"Insert hooks unavailable";
        if (!trial) return @"Default routing";
        if (trialResult) return trialResult;
        return CACurrentMediaTime() < deadline ? @"Waiting for private send" : @"No matching insert";
    }
}
static atomic_bool inScope;
static id (*generateOriginal)(id,SEL,id);
static NSData *expectedID;
static id generateForInsert(id obj,SEL cmd,id sender) {
    if (!atomic_load(&inScope)) return generateOriginal(obj,cmd,sender);
    NSMutableDictionary *dict = NSThread.currentThread.threadDictionary;
    NSArray *scope = dict[scopeKey];
    if (scope.count != 7 || ![sender isEqual:scope[4]]) return generateOriginal(obj,cmd,sender);
    // Limit substitution to one matching generator call on this transaction thread.
    dict[scopeKey] = [scope subarrayWithRange:NSMakeRange(0,4)];
    id result = generateOriginal(obj,cmd,scope[5]);
    @synchronized(traceLock) {
        if (watching && generation == [scope[6] unsignedIntegerValue]) {
            expectedID = digestOf(result);
            trialResult = @"ID input LID • awaiting send";
        }
    }
    return result;
}
static id projected(id obj,id native) {
    if (!atomic_load(&inScope)) return native;
    NSArray *scope = NSThread.currentThread.threadDictionary[scopeKey];
    if (!scope || (obj != scope[0] && obj != scope[1]) || ![native isEqual:scope[2]]) return native;
    return scope[3];
}
static id sessionAddress(id obj,SEL cmd) { return projected(obj,mutableChat(obj,cmd)); }
static id managedAddress(id obj,SEL cmd) { return projected(obj,managedChat(obj,cmd)); }

static NSArray *resolvePair(id tx,NSString **reason,NSUInteger test,BOOL combined) {
    id session = [tx chatSession];
    if (![session respondsToSelector:@selector(isIndividualChat)] || ![session isIndividualChat] ||
        ![session respondsToSelector:@selector(isMessageYourself)] || [session isMessageYourself]) return nil;
    id phone = [session chatJID];
    if (![addressType(phone) isEqual:@"phone"]) return nil;
    id managed = [session managedChatSession];
    if (!managed || ![[managed chatJID] isEqual:phone]) return nil;
    id ctx = [session userContext], provider = [ctx accountProvider];
    if (![addressType([provider lidUserJID]) isEqual:@"LID"] ||
        ![[[provider lidDeviceJID] userJID] isEqual:[provider lidUserJID]]) {
        *reason = @"Stock • no matching own LID"; return nil;
    }
    id service = [ctx accountService];
    id lid = [service fetchLIDForUserJID:phone];
    if (![addressType(lid) isEqual:@"LID"]) { *reason = @"Stock • no recipient LID"; return nil; }
    if ([provider isEqualToSelfUserJID:lid] || ![[service fetchPhoneNumberForUserJID:lid] isEqual:phone]) {
        *reason = @"Stock • mapping unconfirmed"; return nil;
    }
    id own = [provider userJID];
    if (combined && generateOriginal && [addressType(own) isEqual:@"phone"] &&
        [provider isEqualToSelfUserJID:own] && [provider isEqualToSelfUserJID:[provider lidUserJID]])
        return @[session,managed,phone,lid,own,[provider lidUserJID],@(test)];
    return @[session,managed,phone,lid];
}

static id insertOutgoing(id tx,SEL cmd,int type,unsigned long long caps,BOOL ephemeral,id date,id caption,id bot,id mentions,BOOL comment) {
    NSMutableDictionary *dictionary = nil;
    NSArray *scope = nil;
    NSUInteger test = 0;
    id expected = nil;
    if (watching && !comment && !bot && !mentions && !atomic_load(&inScope)) {
        @synchronized(traceLock) {
            if (watching && trial && !selected && CACurrentMediaTime() < deadline) { test = generation; expected = trialPeer; }
        }
    }
    if (test) {
        NSString *reason = nil;
        @try {
            if (!expected || [expected isEqual:[[tx chatSession] chatJID]]) scope = resolvePair(tx,&reason,test,expected != nil);
        }
        @catch (NSException *exception) { reason = @"Stock • lookup unavailable"; }
        @synchronized(traceLock) {
            if (test != generation || !watching || selected || CACurrentMediaTime() >= deadline) scope = nil;
            else if (scope || reason) {
                deadline = 0;
                trialPeer = nil;
                trialResult = reason ?: @"Route scoped • ID unchanged";
            }
        }
    }
    if (scope) {
        dictionary = NSThread.currentThread.threadDictionary;
        dictionary[scopeKey] = scope;
        atomic_store(&inScope,YES);
    }
    @try { return nativeInsert(tx,cmd,type,caps,ephemeral,date,caption,bot,mentions,comment); }
    @finally {
        if (scope) {
            atomic_store(&inScope,NO);
            [dictionary removeObjectForKey:scopeKey];
        }
    }
}
