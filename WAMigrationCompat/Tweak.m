#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>
#import <objc/runtime.h>
#include <stdatomic.h>
#include <string.h>
#include <math.h>
#import "Trace.h"

static NSString *const modeKey = @"com.551uk.wamigrationcompat.mode";
static void (*originalSend)(id,SEL,id,id);
static void sendEvent(id obj,SEL sel,id stanza,id completion) {
    observe(stanza,0,obj);
    originalSend(obj,sel,stanza,completion);
}

static Method checked(const char *name,const char *key,const char *encoding) {
    Class cls = objc_lookUpClass(name);
    Method method = class_getInstanceMethod(cls,sel_registerName(key));
    return method && !strcmp(method_getTypeEncoding(method),encoding) ? method : NULL;
}
// Publish the saved implementation before installing the replacement.
#define INSTALL(slot, replacement, cls, key, encoding) do { \
    Method m = checked(cls,key,encoding); \
    if (m) { slot = (__typeof__(slot))method_getImplementation(m); \
             method_setImplementation(m,(IMP)replacement); } \
} while (0)

#import "DeviceRefresh.h"
#import "Linked.h"
static NSString *installedVersion;
static char panelKey;
@interface WAMCPanel : NSObject
+ (void)refresh:(NSNotification *)note;
+ (void)presentIn:(UIWindow *)window;
@end
@implementation WAMCPanel
+ (void)show:(UIGestureRecognizer *)gesture {
    if (gesture.state != UIGestureRecognizerStateBegan) return;
    [self presentIn:gesture.view.window];
}
+ (void)tap:(UIButton *)button {
    [self presentIn:button.window];
}
+ (void)presentIn:(UIWindow *)window {
    UIViewController *vc = window.rootViewController;
    while (vc.presentedViewController) vc = vc.presentedViewController;
    if (!vc || [vc isKindOfClass:UIAlertController.class]) return;
    BOOL supported = [installedVersion isEqual:@"25.1.80"] || [installedVersion isEqual:@"26.46.74"];
    BOOL ready = supported && originalSend && originalRawAck && (originalReceipt || newReceipt);
    NSString *report = [NSString stringWithFormat:@"WhatsApp %@\n%@\n%@",installedVersion ?: @"unknown", [installedVersion isEqual:@"25.1.80"] ? modeReport() : @"Read only",
        ready ? traceStatus() : (supported ? @"Required send or receipt hook unavailable" : @"Unsupported version")];
    if (repairStatus) report = [report stringByAppendingFormat:@"\n%@",repairStatus];
    NSString *extra = deliveryReport();
    if (extra.length) report = [NSString stringWithFormat:@"%@\n%@",report,extra];
    if (supported) report = [report stringByAppendingString:linkedReport()];
    UIAlertController *alert = [UIAlertController alertControllerWithTitle:@"WAMigrationCompat 0.7.0" message:report preferredStyle:UIAlertControllerStyleAlert];
    if (!queryPending && [installedVersion isEqual:@"25.1.80"]) {
        __weak UIViewController *presenter = vc;
        __weak UIButton *button = objc_getAssociatedObject(window,&panelKey);
        if (ready) [alert addAction:[UIAlertAction actionWithTitle:@"Prepare devices + sessions" style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
            refreshDevices(presenter,button,NO,YES);
        }]];
        if (ready && available()) [alert addAction:[UIAlertAction actionWithTitle:@"Refresh + LID message ID" style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
            refreshDevices(presenter,button,YES,NO);
        }]];
        [alert addAction:[UIAlertAction actionWithTitle:@"Refresh chat devices" style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
            refreshDevices(presenter,button,NO,NO);
        }]];
    }
    if (ready && !queryPending && available()) [alert addAction:[UIAlertAction actionWithTitle:@"Send with verified LID (30s)" style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
        repairStatus = queryStatus = nil; armTest(YES,nil);
    }]];
    if (ready && !queryPending) [alert addAction:[UIAlertAction actionWithTitle:@"Test next message (90s)" style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
        repairStatus = queryStatus = nil; armTest(NO,nil);
    }]];
    if (supported) [alert addAction:[UIAlertAction actionWithTitle:@"Compare latest message" style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
        NSString *info = localRecord(vc);
        UIAlertController *record = [UIAlertController alertControllerWithTitle:@"Linked comparison" message:info preferredStyle:UIAlertControllerStyleAlert];
        [record addAction:[UIAlertAction actionWithTitle:@"Close" style:UIAlertActionStyleCancel handler:nil]];
        [vc presentViewController:record animated:YES completion:nil];
    }]];
    if (handleOriginal && discardOriginal && !linkedActive) [alert addAction:[UIAlertAction actionWithTitle:@"Watch linked copies (90s)" style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
        startLinked();
    }]];
    [alert addAction:[UIAlertAction actionWithTitle:@"Close" style:UIAlertActionStyleCancel handler:nil]];
    [vc presentViewController:alert animated:YES completion:nil];
}
+ (void)drag:(UIPanGestureRecognizer *)pan {
    UIView *button = pan.view;
    UIWindow *window = button.window;
    if (!window) return;
    CGRect area = UIEdgeInsetsInsetRect(window.bounds,window.safeAreaInsets);
    CGPoint delta = [pan translationInView:window];
    button.center = CGPointMake(MAX(CGRectGetMinX(area)+24,MIN(CGRectGetMaxX(area)-24,button.center.x+delta.x)),
                                MAX(CGRectGetMinY(area)+24,MIN(CGRectGetMaxY(area)-24,button.center.y+delta.y)));
    [pan setTranslation:CGPointZero inView:window];
}
+ (void)attachWindow:(UIWindow *)window {
    if (!window.rootViewController || window.hidden || window.alpha < 0.01) return;
    UIButton *button = objc_getAssociatedObject(window,&panelKey);
    if (button.superview == window) {
        [window bringSubviewToFront:button];
        return;
    }
    button = [UIButton buttonWithType:UIButtonTypeCustom];
    button.frame = CGRectMake(CGRectGetWidth(window.bounds)-56,CGRectGetHeight(window.bounds)*0.35,46,46);
    button.autoresizingMask = UIViewAutoresizingFlexibleLeftMargin | UIViewAutoresizingFlexibleTopMargin | UIViewAutoresizingFlexibleBottomMargin;
    button.layer.cornerRadius = 23;
    button.layer.borderWidth = 2;
    button.layer.borderColor = UIColor.whiteColor.CGColor;
    button.backgroundColor = [UIColor colorWithRed:0.08 green:0.33 blue:0.85 alpha:1];
    [button setTitle:@"WA" forState:UIControlStateNormal];
    button.accessibilityLabel = @"Open WAMigrationCompat";
    [button addTarget:self action:@selector(tap:) forControlEvents:UIControlEventTouchUpInside];
    [button addGestureRecognizer:[[UIPanGestureRecognizer alloc] initWithTarget:self action:@selector(drag:)]];
    objc_setAssociatedObject(window,&panelKey,button,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [window addSubview:button];
    for (UIGestureRecognizer *g in window.gestureRecognizers)
        if ([g.name isEqualToString:modeKey]) return;
    UILongPressGestureRecognizer *press = [[UILongPressGestureRecognizer alloc] initWithTarget:self action:@selector(show:)];
    press.minimumPressDuration = 1;
    press.numberOfTouchesRequired = 2;
    press.cancelsTouchesInView = NO;
    press.name = modeKey;
    [window addGestureRecognizer:press];
}
+ (void)scan {
    UIApplication *app = UIApplication.sharedApplication;
    for (UIScene *scene in app.connectedScenes) {
        if (![scene isKindOfClass:UIWindowScene.class] || scene.activationState != UISceneActivationStateForegroundActive) continue;
        UIWindowScene *ws = (UIWindowScene *)scene;
        for (UIWindow *window in ws.windows) {
            if (window.isKeyWindow || window.windowLevel == UIWindowLevelNormal) [self attachWindow:window];
        }
    }
    // Older clients may use an application delegate window without scenes.
    if ([app.delegate respondsToSelector:@selector(window)] && app.delegate.window)
        [self attachWindow:app.delegate.window];
}
+ (void)refresh:(NSNotification *)note {
    if ([note.object isKindOfClass:UIWindow.class]) {
        UIWindow *candidate = note.object;
        dispatch_async(dispatch_get_main_queue(),^{
            if (candidate.isKeyWindow || candidate.windowLevel == UIWindowLevelNormal) [self attachWindow:candidate];
        });
    }
    dispatch_async(dispatch_get_main_queue(),^{ [self scan]; });
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW,NSEC_PER_SEC),dispatch_get_main_queue(),^{ [self scan]; });
}
@end

__attribute__((constructor)) static void install(void) {
    @autoreleasepool {
        NSBundle *app = NSBundle.mainBundle;
        if (![app.bundleIdentifier isEqualToString:@"net.whatsapp.WhatsApp"]) return;
        NSURL *url = [app.bundleURL URLByAppendingPathComponent:@"Info.plist"];
        NSDictionary *info = [NSDictionary dictionaryWithContentsOfURL:url error:nil];
        installedVersion = info[@"CFBundleShortVersionString"] ?: [app objectForInfoDictionaryKey:@"CFBundleShortVersionString"];
        for (NSString *event in @[UIApplicationDidBecomeActiveNotification, UISceneDidActivateNotification,
                                  UIWindowDidBecomeKeyNotification, UIWindowDidBecomeVisibleNotification]) {
            [NSNotificationCenter.defaultCenter addObserver:WAMCPanel.class selector:@selector(refresh:) name:event object:nil];
        }
        [WAMCPanel refresh:nil];
        BOOL modern = [installedVersion isEqual:@"26.46.74"];
        if (!modern && ![installedVersion isEqual:@"25.1.80"]) return;
        traceLock = [NSObject new];
        INSTALL(earlyOriginal,earlyLinked,"XMPPConnectionMain","processIncomingMessageStanza:","v24@0:8@16");
        INSTALL(handleOriginal,handleLinked,"XMPPConnectionMain","handleIncomingMessageStanza:","B24@0:8@16");
        INSTALL(discardOriginal,discardLinked,"XMPPConnectionMain","ackAndDropIncomingMessageStanza:withMessageDropReason:","v32@0:8@16q24");
        INSTALL(originalRawAck,rawAck,"XMPPConnectionMain","processIncomingAckStanza:","v24@0:8@16");
        if (modern) {
            INSTALL(newReceipt,receipt26,"XMPPConnectionMain","processIncomingReceiptStanza:","v24@0:8@16");
        } else {
            Method generator = class_getClassMethod(objc_lookUpClass("XMPPStanza"),sel_registerName("generateUniqueMessageIdentifierWithUserJID:"));
            if (generator && !strcmp(method_getTypeEncoding(generator),"@24@0:8@16")) {
                generateOriginal = (__typeof__(generateOriginal))method_getImplementation(generator);
                method_setImplementation(generator,(IMP)generateForInsert);
            }
            INSTALL(checkOriginal,checkSessions,"WASignalKeyStore","deviceJIDsWithoutSessionsFromSet:useDeprecatedSessions:","@28@0:8@16B24");
            INSTALL(delayOriginal,delayProbe,"WASyncManager","remainingQuerySyncBackoffForMetadataProtocolKey:context:","d32@0:8@16Q24");
            INSTALL(pendingOriginal,dispatchProbe,"WASyncManager","sendPendingDevicesQuerySyncRequestWithContext:","v24@0:8Q16");
            INSTALL(mutableChat,sessionAddress,"WAMutableChatSession","chatJID","@16@0:8");
            INSTALL(managedChat,managedAddress,"WAChatSession","chatJID","@16@0:8");
            INSTALL(nativeInsert,insertOutgoing,"WAChatSessionTransaction","insertOutgoingMessageOfType:withCapabilities:ephemeralDisabledOverride:date:caption:includeBotRecipient:includeStatusMentionsJIDs:isCommentMessage:","@68@0:8i16Q20B28@32@40@48@56B64");
            INSTALL(originalReceipt,receipt,"XMPPConnectionMain","processIncomingReceiptStanza:dateReceived:isReceivedByNSE:","v36@0:8@16@24B32");
        }
        INSTALL(backfillOriginal,backfill,"WAMessagingService","shouldCreateBackfillRequestAfterSendingMessageWithID:serverPhash:","B32@0:8@16@24");
        INSTALL(mismatchOriginal,mismatch,"WAMessagingService","submitPhashMismatchFieldStatsWithMessageID:revoke:","v28@0:8@16B24");
        INSTALL(dropOriginal,drop,"WAMessagingService","didFailToSendMessageWithID:dropReason:","v32@0:8@16q24");
        INSTALL(originalSend,sendEvent,"XMPPConnection","sendMessageStanza:completion:","v32@0:8@16@?24");
    }
}
