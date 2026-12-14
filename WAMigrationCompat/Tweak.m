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
    observe(stanza,0);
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

@interface WAMCPanel : NSObject
@end
@implementation WAMCPanel
+ (NSString *)label:(int)value {
    return value ? [NSString stringWithFormat:@"Outgoing %d",value] : @"Stock";
}
+ (void)show:(UIGestureRecognizer *)gesture {
    if (gesture.state != UIGestureRecognizerStateBegan) return;
    UIViewController *vc = gesture.view.window.rootViewController;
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
    UIAlertController *alert = [UIAlertController alertControllerWithTitle:@"WAMigrationCompat 0.1.2" message:report preferredStyle:UIAlertControllerStyleAlert];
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
+ (void)attach:(NSNotification *)note {
    UIWindow *window = note.object;
    if (![window isKindOfClass:UIWindow.class] || window.windowLevel != UIWindowLevelNormal) return;
    for (UIGestureRecognizer *g in window.gestureRecognizers)
        if ([g.name isEqualToString:modeKey]) return;
    UILongPressGestureRecognizer *press = [[UILongPressGestureRecognizer alloc] initWithTarget:self action:@selector(show:)];
    press.minimumPressDuration = 1;
    press.numberOfTouchesRequired = 2;
    press.cancelsTouchesInView = NO;
    press.name = modeKey;
    [window addGestureRecognizer:press];
}
@end

__attribute__((constructor)) static void install(void) {
    @autoreleasepool {
        NSBundle *app = NSBundle.mainBundle;
        if (![app.bundleIdentifier isEqualToString:@"net.whatsapp.WhatsApp"] ||
            ![[app objectForInfoDictionaryKey:@"CFBundleShortVersionString"] isEqual:@"25.1.80"]) return;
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
        [NSNotificationCenter.defaultCenter addObserver:WAMCPanel.class selector:@selector(attach:) name:UIWindowDidBecomeKeyNotification object:nil];
    }
}
