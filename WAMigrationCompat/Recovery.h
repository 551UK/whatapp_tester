// Explicit, one-chat recovery using the legacy client's native prekey fetcher.
@interface NSObject (WAMCRecovery)
- (id)signalManager;
- (BOOL)hasAnyStashedDeviceListChangesFromNSE;
- (void)mergeStashedDeviceListChangesFromNSEWithCompletion:(void (^)(BOOL,long long))done;
- (id)fetchDeviceListsForUserJIDs:(NSSet *)users inferringPrimaryDevices:(BOOL)infer;
- (NSSet *)deviceJIDs;
- (BOOL)isEqualToSelfDeviceJID:(id)device;
- (BOOL)isUserLoggedIn;
- (id)deviceJID;
- (id)prekeyFetcher;
- (void)requestPrekeysForDeviceJIDs:(NSSet *)devices chatJID:(id)chat forIdentityChange:(BOOL)identityChange useDeprecatedSessions:(BOOL)legacy context:(long long)context completion:(void (^)(NSDictionary *errors))completion;
@end
static NSString *repairStatus;
// Main-thread state; a native fetch may finish after the UI deadline.
static BOOL freshPending;
static void prepareSessions(id signal,id provider,id peer,id own,void (^done)(NSString *,BOOL)) {
    if (freshPending) { done(@"Previous native bundle fetch still pending",NO); return; }
    @try {
        if (![provider isUserLoggedIn] || ![provider deviceJID] ||
            ![provider isEqualToSelfDeviceJID:[provider deviceJID]] ||
            ![[provider userJID] isEqual:own]) { done(@"Account/device check failed",NO); return; }
        if (!checked("WASignalManager","fetchDeviceListsForUserJIDs:inferringPrimaryDevices:","@28@0:8@16B24") ||
            !checked("WASignalManager","prekeyFetcher","@16@0:8") ||
            !checked("WASignalManagerPrekeyFetcher","requestPrekeysForDeviceJIDs:chatJID:forIdentityChange:useDeprecatedSessions:context:completion:","v56@0:8@16@24B32B36q40@?48")) {
            done(@"Native bundle API unavailable",NO); return;
        }
        id fetcher = [signal prekeyFetcher];
        if (![fetcher isKindOfClass:NSClassFromString(@"WASignalManagerPrekeyFetcher")]) {
            done(@"Native bundle fetcher unavailable",NO); return;
        }
        id lists = [signal fetchDeviceListsForUserJIDs:[NSSet setWithObjects:peer,own,nil] inferringPrimaryDevices:NO];
        NSSet *devices = [lists deviceJIDs];
        if (![devices isKindOfClass:NSSet.class]) { done(@"Device list unavailable",NO); return; }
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
        if (!recipient) { done(@"No exact peer devices • skipped",NO); return; }
        // SharedModules 25.1.80: normal send calls this fetcher at 0x1520b3c
        // with identityChange=NO and context=1. Its block is v16@?0@"NSDictionary"8.
        // Unlike the IfNeeded helper this requests bundles for known devices
        // even when their local sessions already exist. No manual key deletion,
        // identity acceptance override, retry receipt fabrication, or backoff bypass.
        NSString *scope = [NSString stringWithFormat:@"Local ID OK • peer %d • linked %d",recipient,linked];
        freshPending = YES;
        [fetcher requestPrekeysForDeviceJIDs:[targets copy] chatJID:peer forIdentityChange:NO
            useDeprecatedSessions:NO context:1 completion:^(NSDictionary *errors) {
                dispatch_async(dispatch_get_main_queue(), ^{
                    if (!freshPending) return;
                    freshPending = NO;
                    BOOL recognized = !errors || [errors isKindOfClass:NSDictionary.class];
                    NSUInteger count = recognized ? errors.count : 0;
                    BOOL ok = recognized && count == 0;
                    NSString *result = !recognized ? @"Unexpected bundle callback" :
                        [NSString stringWithFormat:@"Native bundle fetch complete • errors %lu",(unsigned long)count];
                    done([NSString stringWithFormat:@"%@\n%@",scope,result],ok);
                });
            }];
    } @catch (NSException *exception) {
        freshPending = NO;
        done(@"Native bundle request unavailable",NO);
    }
}
