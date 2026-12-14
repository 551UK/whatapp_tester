// Main thread only. Use the same one-shot device query and completion type
// as the legacy app's own resend path. Leave queueing and backoff to WhatsApp.
@interface NSObject (WAMCDeviceQuery)
- (id)syncManager;
- (void)requestLIDsForUserJIDs:(NSSet *)users completion:(id)callback;
- (id)chatManager;
- (void)requestDevicesQuerySyncWithContext:(NSUInteger)context userJIDs:(NSSet *)peers completion:(void (^)(BOOL))completion;
@end
#import "Recovery.h"
static BOOL queryPending;
static NSUInteger queryEpoch;

static UIViewController *openChat(UIViewController *vc) {
    if (!vc || !vc.viewIfLoaded.window || vc.viewIfLoaded.hidden) return nil;
    if ([vc isKindOfClass:NSClassFromString(@"WAChatViewController")]) return vc;
    if ([vc isKindOfClass:UINavigationController.class])
        return openChat(((UINavigationController *)vc).topViewController);
    if ([vc isKindOfClass:UITabBarController.class])
        return openChat(((UITabBarController *)vc).selectedViewController);
    for (UIViewController *child in vc.childViewControllers.reverseObjectEnumerator) {
        UIViewController *found = openChat(child);
        if (found) return found;
    }
    return nil;
}

static void refreshDevices(UIViewController *vc,UIButton *button,BOOL combined,BOOL recover) {
    if (queryPending) return;
    repairStatus = nil;
    delayObserved = -1;
    dispatchObserved = 0;
    @synchronized(traceLock) {
        backfillState = hashState = dropState = nil;
        ++generation;
        deadline = 0;
        trial = NO;
        trialPeer = nil;
        watching = NO;
        token = nil;
        selected = NO;
        ackSummary = receiptSummary = routeSummary = nil;
    }
    id manager = nil, peer = nil, own = nil, signal = nil, provider = nil;
    @try {
        id chat = openChat(vc);
        id session = [chat chatSession];
        id context = [session userContext];
        peer = [session chatJID];
        if (combined || recover) {
            provider = [context accountProvider];
            own = [provider userJID];
        }
        if (!session || ![session isIndividualChat] || [session isMessageYourself] ||
            [addressType(peer) isEqual:@"unknown"]) {
            queryStatus = @"Open a private chat first";
            [button setTitle:@"?" forState:UIControlStateNormal];
            return;
        }
        if ([context respondsToSelector:@selector(syncManager)]) manager = [context syncManager];
        if (!manager && [context respondsToSelector:@selector(chatManager)]) manager = [[context chatManager] syncManager];
        if (![manager isKindOfClass:NSClassFromString(@"WASyncManager")] ||
            !checked("WASyncManager","requestDevicesQuerySyncWithContext:userJIDs:completion:","v40@0:8Q16@24@?32")) {
            queryStatus = @"Device query unavailable";
            [button setTitle:@"?" forState:UIControlStateNormal];
            return;
        }
        if (recover) {
            signal = [manager signalManager];
            if (!own || ![provider isUserLoggedIn] || [provider isEqualToSelfUserJID:peer] ||
                ![signal isKindOfClass:NSClassFromString(@"WASignalManager")]) {
                queryStatus = @"Account or session manager unavailable";
                [button setTitle:@"?" forState:UIControlStateNormal];
                return;
            }
        }
    } @catch (NSException *exception) {
        queryStatus = @"Unable to read active chat";
        [button setTitle:@"?" forState:UIControlStateNormal];
        return;
    }
    queryPending = YES;
    syncWindow = YES;
    NSUInteger epoch = ++queryEpoch;
    queryStatus = @"Device sync pending";
    [button setTitle:@"…" forState:UIControlStateNormal];
    __weak UIButton *indicator = button;
    void (^finish)(NSString *,NSString *) = ^(NSString *status,NSString *title) {
        if (epoch != queryEpoch || !queryPending) return;
        queryPending = NO;
        syncWindow = NO;
        queryStatus = status;
        [indicator setTitle:title forState:UIControlStateNormal];
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 8*NSEC_PER_SEC),dispatch_get_main_queue(),^{
            if (epoch == queryEpoch) [indicator setTitle:@"WA" forState:UIControlStateNormal];
        });
    };
    void (^query)(void) = ^{
        if (epoch != queryEpoch || !queryPending) return;
    @try {
        NSString *lookup = combined ? @" • LID skipped" : @"";
        NSMutableSet *users = [NSMutableSet setWithObject:peer];
        if ((combined || recover) && own && [addressType(own) isEqual:@"phone"]) [users addObject:own];
        if (combined && [addressType(peer) isEqual:@"phone"] &&
            checked("WASyncManager","requestLIDsForUserJIDs:completion:","v32@0:8@16@?24")) {
            // The native missing-address request at 0x2c7d400 also uses nil completion.
            @try { [manager requestLIDsForUserJIDs:[NSSet setWithObject:peer] completion:nil]; lookup = @" • LID requested"; }
            @catch (NSException *exception) { lookup = @" • LID request failed"; }
        }
        [manager requestDevicesQuerySyncWithContext:6 userJIDs:[users copy] completion:^(BOOL ok) {
            dispatch_async(dispatch_get_main_queue(),^{
                if (epoch != queryEpoch || !queryPending) return;
                if (ok && recover) {
                    queryStatus = @"Native bundle fetch pending";
                    prepareSessions(signal,provider,peer,own,^(NSString *detail,BOOL recovered){
                        if (epoch != queryEpoch || !queryPending) return;
                        repairStatus = [NSString stringWithFormat:@"%@\n%@",repairStatus,detail];
                        if (recovered) armTest(NO,nil);
                        finish(recovered ? @"Bundle fetch complete • stock route" : @"Bundle fetch failed or unavailable",recovered ? @"OK" : @"!");
                    });
                    return;
                }
                if (ok) armTest(combined,combined ? peer : nil);
                finish([(ok ? @"Device query OK" : @"Device query failed") stringByAppendingString:lookup],ok ? @"OK" : @"!");
            });
        }];
    } @catch (NSException *exception) { finish(@"Device query unavailable",@"!"); }
    };
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,(recover ? 90 : 30)*NSEC_PER_SEC),dispatch_get_main_queue(),^{
        finish(recover ? @"Recovery callback timeout" : @"No callback in 30s",@"?");
    });
    if (recover) {
        repairStatus = @"Pending device updates • none";
        @try {
            if (checked("WASignalManager","hasAnyStashedDeviceListChangesFromNSE","B16@0:8") &&
                checked("WASignalManager","mergeStashedDeviceListChangesFromNSEWithCompletion:","v24@0:8@?16") &&
                [signal hasAnyStashedDeviceListChangesFromNSE]) {
                repairStatus = @"Merging pending device updates";
                [signal mergeStashedDeviceListChangesFromNSEWithCompletion:^(BOOL flag,long long value){
                    dispatch_async(dispatch_get_main_queue(),^{
                        if (epoch != queryEpoch || !queryPending) return;
                        repairStatus = [NSString stringWithFormat:@"Merge callback %d / %lld",flag,value];
                        query();
                    });
                }];
                return;
            }
        } @catch (NSException *exception) { repairStatus = @"Merge unavailable"; }
    }
    query();
}
