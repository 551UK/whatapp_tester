// Only the app's normal device-list and missing-session APIs initiate work.
@interface NSObject (WAMCRecovery)
- (id)signalManager;
- (BOOL)hasAnyStashedDeviceListChangesFromNSE;
- (void)mergeStashedDeviceListChangesFromNSEWithCompletion:(void (^)(BOOL,long long))done;
- (id)fetchDeviceListsForUserJIDs:(NSSet *)users inferringPrimaryDevices:(BOOL)infer;
- (NSSet *)deviceJIDs;
- (BOOL)isEqualToSelfDeviceJID:(id)device;
- (BOOL)isUserLoggedIn;
- (id)deviceJID;
- (void)requestPrekeysIfNeededForDeviceJIDs:(NSSet *)devices chatJID:(id)chat;
@end
static NSString *repairStatus;
static atomic_bool preparing;
static atomic_int missingCount;
static id (*checkOriginal)(id,SEL,id,BOOL);
static id checkSessions(id obj,SEL cmd,id devices,BOOL legacy) {
    id result = checkOriginal(obj,cmd,devices,legacy);
    if (preparing && !legacy && [result isKindOfClass:NSSet.class])
        missingCount = (int)[result count];
    return result;
}
static NSString *prepareSessions(id signal,id provider,id peer,id own) {
    @try {
        if (![provider isUserLoggedIn] || ![provider deviceJID] ||
            ![provider isEqualToSelfDeviceJID:[provider deviceJID]] ||
            ![[provider userJID] isEqual:own]) return @"Account/device check failed";
        if (!checked("WASignalManager","fetchDeviceListsForUserJIDs:inferringPrimaryDevices:","@28@0:8@16B24") ||
            !checked("WASignalManager","requestPrekeysIfNeededForDeviceJIDs:chatJID:","v32@0:8@16@24"))
            return @"Session API unavailable";
        id lists = [signal fetchDeviceListsForUserJIDs:[NSSet setWithObjects:peer,own,nil] inferringPrimaryDevices:NO];
        NSSet *devices = [lists deviceJIDs];
        if (![devices isKindOfClass:NSSet.class]) return @"Device list unavailable";
        NSMutableSet *targets = [NSMutableSet set];
        int linked = 0, recipient = 0;
        for (id device in devices) {
            if ([provider isEqualToSelfDeviceJID:device]) continue;
            id user = [device userJID];
            if ([user isEqual:peer] && ![provider isEqualToSelfUserJID:user]) recipient++;
            else if ([provider isEqualToSelfUserJID:user]) linked++;
            else continue;
            [targets addObject:device];
        }
        if (!recipient) return @"No exact peer devices • skipped";
        missingCount = -1;
        preparing = YES;
        @try { [signal requestPrekeysIfNeededForDeviceJIDs:[targets copy] chatJID:peer]; }
        @finally { preparing = NO; }
        int count = atomic_load(&missingCount);
        return [NSString stringWithFormat:@"Local ID OK • peer %d • linked %d\nMissing sessions %@",recipient,linked,
            count < 0 ? @"unseen" : @(count).stringValue];
    } @catch (NSException *exception) { return @"Session check unavailable"; }
}
