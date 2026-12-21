// WAE2eeSessionFix — standalone test tweak
//
// Symptom under test: on WhatsApp 25.1.80, polls send normally (two ticks),
// regular text messages stick at one tick. Both message types are confirmed
// to route through the same generic outbox pipeline, but a specific function
// (traced in WAPBOutboxItem-adjacent code inside SharedModules) decides an
// outgoing message's encryption-session/addressing mode by reading two
// WAABProperties flags plus an unidentified second argument. Two of that
// function's three possible outcomes converge on the same "legacy" result
// once the general LID-stanza flag is forced false.
//
// This is a GUESS, not a confirmed fix. It is combined with logging so a
// single test run tells you whether sending recovers AND gives you the raw
// evidence (what each flag actually reads as, for a poll-send vs a
// text-send) to judge whether this was the real mechanism or not.
//
// This only touches the message-content ENCRYPTION/ADDRESSING layer, not
// message content itself — WAPBMessage_ExtendedTextMessage is never touched,
// so this cannot change how a message looks to the recipient.

#import <Foundation/Foundation.h>
#import <objc/runtime.h>

#define WAE2EE_LOG(fmt, ...) NSLog(@"[WAE2eeSessionFix] " fmt, ##__VA_ARGS__)

// ---- The fix attempt: force both flags so the decision function returns 0
// (full legacy mode) on every call, regardless of message type or the
// unidentified second argument. ----

static NSInteger legacySessionMode(id receiver, SEL selector) {
    WAE2EE_LOG(@"migration_state_outgoing forced -> 0");
    return 0;
}

static BOOL lidStanzasDisabled(id receiver, SEL selector) {
    WAE2EE_LOG(@"general_lid_enabled forced -> NO");
    return NO;
}

static void installFix(void) {
    Class cls = NSClassFromString(@"WAABProperties");
    if (!cls) {
        WAE2EE_LOG(@"WAABProperties class not found — fix not installed");
        return;
    }

    SEL migrationSel = sel_registerName("single_e2ee_session_migration_state_outgoing");
    Method migrationMethod = class_getInstanceMethod(cls, migrationSel);
    if (migrationMethod && method_getNumberOfArguments(migrationMethod) == 2) {
        char result[16] = {0};
        method_getReturnType(migrationMethod, result, sizeof(result));
        if (!strcmp(result,"q") || !strcmp(result,"i") || !strcmp(result,"l")) {
            class_replaceMethod(cls, migrationSel, (IMP)legacySessionMode, method_getTypeEncoding(migrationMethod));
            WAE2EE_LOG(@"installed: single_e2ee_session_migration_state_outgoing -> 0");
        } else {
            WAE2EE_LOG(@"migration_state_outgoing return type unexpected (%s) — skipped", result);
        }
    } else {
        WAE2EE_LOG(@"single_e2ee_session_migration_state_outgoing not found on this build");
    }

    SEL lidSel = sel_registerName("single_e2ee_session_enabled_for_general_outgoing_lid_stanzas");
    Method lidMethod = class_getInstanceMethod(cls, lidSel);
    if (lidMethod && method_getNumberOfArguments(lidMethod) == 2) {
        char result[16] = {0};
        method_getReturnType(lidMethod, result, sizeof(result));
        if (!strcmp(result,"B") || !strcmp(result,"c")) {
            class_replaceMethod(cls, lidSel, (IMP)lidStanzasDisabled, method_getTypeEncoding(lidMethod));
            WAE2EE_LOG(@"installed: single_e2ee_session_enabled_for_general_outgoing_lid_stanzas -> NO");
        } else {
            WAE2EE_LOG(@"general_lid_enabled return type unexpected (%s) — skipped", result);
        }
    } else {
        WAE2EE_LOG(@"single_e2ee_session_enabled_for_general_outgoing_lid_stanzas not found on this build");
    }
}

%ctor {
    WAE2EE_LOG(@"loaded into %@", [[NSBundle mainBundle] bundleIdentifier]);
    installFix();
}
