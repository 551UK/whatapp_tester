#import <QuartzCore/QuartzCore.h>
#import <UIKit/UIKit.h>
#import <objc/runtime.h>
#include <stdatomic.h>
#include <string.h>
#import "Trace.h"

static NSString *const modeKey = @"com.551uk.wamigrationcompat.mode";
static int mode;
static atomic_int reads, sends, acks, errors, retries;
static _Atomic(long long) lastState, lastCode, lastError;
static long long (*originalState)(id,SEL);
static void (*originalSend)(id,SEL,id,id);
static void (*originalAck)(id,SEL,id,id,id,long long);
static void (*originalRetry)(id,SEL,id,id,id,BOOL,id,unsigned char);

static long long state(id obj,SEL sel) {
    long long value = originalState(obj,sel);
    lastState = value;
    ++reads;
    return mode ? mode : value;
}
static void sendEvent(id obj,SEL sel,id stanza,id completion) {
    observe(stanza,0,obj);
    ++sends;
    originalSend(obj,sel,stanza,completion);
}
static void ackEvent(id obj,SEL sel,id mid,id jid,id date,long long code) {
    lastCode = code;
    if (code) { lastError = code; ++errors; }
    ++acks;
    originalAck(obj,sel,mid,jid,date,code);
}
static void retryEvent(id obj,SEL sel,id mid,id chat,id device,BOOL old,id reg,unsigned char count) {
    ++retries;
    originalRetry(obj,sel,mid,chat,device,old,reg,count);
}

static atomic_int deviceReads, results;
static _Atomic(unsigned long long) lastDevices;
static _Atomic(long long) lastResult, resultCode;
static unsigned long long (*originalDevices)(id,SEL);
static void (*originalResult)(id,SEL,id,long long,BOOL,BOOL,unsigned long long,id,long long);
static unsigned long long devices(id obj,SEL sel) {
    unsigned long long n = originalDevices(obj,sel);
    lastDevices = n;
    ++deviceReads;
    return n;
}
static void resultEvent(id obj,SEL sel,id task,long long result,BOOL terminal,BOOL backfill,unsigned long long retryCount,id error,long long code) {
    lastResult = result;
    resultCode = code;
    ++results;
    originalResult(obj,sel,task,result,terminal,backfill,retryCount,error,code);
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

static NSString *installedVersion;
static char panelKey;
@interface WAMCPanel : NSObject
+ (void)refresh:(NSNotification *)note;
+ (void)presentIn:(UIWindow *)window;
@end
@implementation WAMCPanel
+ (NSString *)label:(int)value {
    return value ? [NSString stringWithFormat:@"Outgoing %d",value] : @"Stock";
}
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
    NSString *report = [NSString stringWithFormat:
        @"%@\nActive: %@\nOutgoing reads: %d (last native: %@)\nSend calls: %@\nServer ACK calls: %@\nLast code: %@\nNonzero codes: %d (last: %@)\nRetry calls: %@\n\nLast device count: %@\nLast result / server code: %@ / %@\nApp-wide since launch. Relaunch after mode changes.",
        traceStatus(),originalState ? [self label:mode] : @"Getter missing",atomic_load(&reads),
        reads ? (id)@(atomic_load(&lastState)) : @"–",
        originalSend ? (id)@(atomic_load(&sends)) : @"–",
        originalAck ? (id)@(atomic_load(&acks)) : @"–",
        acks ? (id)@(atomic_load(&lastCode)) : @"–",atomic_load(&errors),
        errors ? (id)@(atomic_load(&lastError)) : @"–",
        originalRetry ? (id)@(atomic_load(&retries)) : @"–",
        deviceReads ? (id)@(atomic_load(&lastDevices)) : @"–",
        results ? (id)@(atomic_load(&lastResult)) : @"–",
        results ? (id)@(atomic_load(&resultCode)) : @"–"];
    if (![installedVersion isEqualToString:@"25.1.80"]) {
        NSString *reason = [NSString stringWithFormat:@"Installed version %@. Messaging hooks require 25.1.80.",installedVersion ?: @"unavailable"];
        UIAlertController *info = [UIAlertController alertControllerWithTitle:@"WAMigrationCompat loaded" message:reason preferredStyle:UIAlertControllerStyleAlert];
        [info addAction:[UIAlertAction actionWithTitle:@"Close" style:UIAlertActionStyleCancel handler:nil]];
        [vc presentViewController:info animated:YES completion:nil];
        return;
    }
    UIAlertController *alert = [UIAlertController alertControllerWithTitle:@"WAMigrationCompat 0.1.4" message:report preferredStyle:UIAlertControllerStyleAlert];
    [alert addAction:[UIAlertAction actionWithTitle:@"Test next message (90s)" style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
        armTest();
    }]];
    for (int i=0;i<3;i++) {
        [alert addAction:[UIAlertAction actionWithTitle:[self label:i] style:UIAlertActionStyleDefault handler:^(UIAlertAction *action) {
            [NSUserDefaults.standardUserDefaults setInteger:i forKey:modeKey];
        }]];
    }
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
        if (![installedVersion isEqualToString:@"25.1.80"]) return;
        NSNumber *saved = [NSUserDefaults.standardUserDefaults objectForKey:modeKey];
        mode = saved ? saved.intValue : 0;
        if (mode < 0 || mode > 2) mode = 0;
        traceLock = [NSObject new];
        INSTALL(originalRawAck,rawAck,"XMPPConnectionMain","processIncomingAckStanza:","v24@0:8@16");
        INSTALL(originalReceipt,receipt,"XMPPConnectionMain","processIncomingReceiptStanza:dateReceived:isReceivedByNSE:","v36@0:8@16@24B32");
        INSTALL(originalState,state,"WAABProperties","single_e2ee_session_migration_state_outgoing","q16@0:8");
        INSTALL(originalSend,sendEvent,"XMPPConnection","sendMessageStanza:completion:","v32@0:8@16@?24");
        INSTALL(originalAck,ackEvent,"WAMessagingService","didReceiveServerAckForMessageID:deviceJID:onDate:serverErrorCode:","v48@0:8@16@24@32q40");
        INSTALL(originalRetry,retryEvent,"WASignalManager","processRetryReceiptForMessageStanzaID:chatJID:deviceJID:useDeprecatedSessionsOrSenderKeys:withRecipientRegistrationId:atRetryCount:","v56@0:8@16@24@32B40@44C52");
        INSTALL(originalDevices,devices,"WARegularMessagingSendTask","recipientDeviceCount","Q16@0:8");
        INSTALL(originalResult,resultEvent,"WAMessagingService","submitSendEventForSendTask:result:terminal:backfill:retryCount:error:serverErrorCode:","v64@0:8@16q24B32B36Q40@48q56");

    }
}
