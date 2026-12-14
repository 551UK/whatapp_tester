// Main thread only. Use the same one-shot device query and completion type
// as the legacy app's own resend path. Leave queueing and backoff to WhatsApp.
@interface NSObject (WAMCDeviceQuery)
- (id)syncManager;
- (id)chatManager;
- (void)requestDevicesQuerySyncWithContext:(NSUInteger)context userJIDs:(NSSet *)peers completion:(void (^)(BOOL))completion;
@end
static BOOL queryPending;
static NSUInteger queryEpoch;
static NSString *queryStatus;
static UIViewController *openChat(UIViewController *vc) {
    if (!vc || !vc.viewIfLoaded.window || vc.viewIfLoaded.hidden) return nil;
    if ([vc isKindOfClass:NSClassFromString(@"WAChatViewController")]) return vc;
    if ([vc isKindOfClass:UINavigationController.class])
        return openChat(((UINavigationController *)vc).topViewController);
    if ([vc isKindOfClass:UITabBarController.class])
        return openChat(((UITabBarController *)vc).selectedViewController);
    for (UIViewController *child in vc.children.reverseObjectEnumerator) {
        UIViewController *found = openChat(child);
        if (found) return found;
    }
    return nil;
}

static void refreshDevices(UIViewController *vc,UIButton *button) {
    if (queryPending) return;
    @synchronized(traceLock) {
        ++generation;
        deadline = 0;
        trial = NO;
        watching = NO;
        token = nil;
        selected = NO;
        ackSummary = receiptSummary = routeSummary = nil;
    }
    id manager = nil, peer = nil;
    @try {
        id chat = openChat(vc);
        id session = [chat chatSession];
        id context = [session userContext];
        peer = [session chatJID];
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
    } @catch (NSException *exception) {
        queryStatus = @"Unable to read active chat";
        [button setTitle:@"?" forState:UIControlStateNormal];
        return;
    }
    queryPending = YES;
    NSUInteger epoch = ++queryEpoch;
    queryStatus = @"Device sync pending";
    [button setTitle:@"…" forState:UIControlStateNormal];
    __weak UIButton *indicator = button;
    void (^finish)(NSString *,NSString *) = ^(NSString *status,NSString *title) {
        if (epoch != queryEpoch || !queryPending) return;
        queryPending = NO;
        queryStatus = status;
        [indicator setTitle:title forState:UIControlStateNormal];
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 8*NSEC_PER_SEC),dispatch_get_main_queue(),^{
            if (epoch == queryEpoch) [indicator setTitle:@"WA" forState:UIControlStateNormal];
        });
    };
    @try {
        [manager requestDevicesQuerySyncWithContext:6 userJIDs:[NSSet setWithObject:peer] completion:^(BOOL ok) {
            dispatch_async(dispatch_get_main_queue(),^{
                if (epoch != queryEpoch || !queryPending) return;
                if (ok) armTest(NO);
                finish(ok ? @"Device query returned OK" : @"Device query failed",ok ? @"OK" : @"!");
            });
        }];
    } @catch (NSException *exception) { finish(@"Device query unavailable",@"!"); }
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,30*NSEC_PER_SEC),dispatch_get_main_queue(),^{
        finish(@"No callback in 30s",@"?");
    });
}
