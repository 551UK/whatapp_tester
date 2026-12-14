#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#include <string.h>

static const char *keys[] = {
    "lid_one_to_one_migration_outgoing_stanzas",
    "single_e2ee_session_migration_state_outgoing",
    "single_e2ee_session_migration_state_incoming",
    "single_e2ee_session_enabled_for_general_outgoing_lid_stanzas"
};

static void recordRead(SEL selector) {
    static dispatch_once_t once[4];
    for (int i = 0; i < 4; ++i) {
        if (strcmp(sel_getName(selector), keys[i]) == 0) {
            dispatch_once(&once[i], ^{
                NSLog(@"[WAMigrationCompat] First read %s -> 0", keys[i]);
            });
            return;
        }
    }
}

static long long zeroState(id object, SEL selector) {
    recordRead(selector);
    return 0;
}

static BOOL disabledFlag(id object, SEL selector) {
    recordRead(selector);
    return NO;
}

__attribute__((constructor)) static void installMigrationOverrides(void) {
    @autoreleasepool {
        NSBundle *app = NSBundle.mainBundle;
        if (![app.bundleIdentifier isEqualToString:@"net.whatsapp.WhatsApp"] ||
            ![[app objectForInfoDictionaryKey:@"CFBundleShortVersionString"] isEqual:@"25.1.80"]) return;
        Class cls = objc_lookUpClass("WAABProperties");
        Method methods[4];
        // Validate the entire set before changing any implementation.
        for (int i = 0; i < 4; ++i) {
            methods[i] = class_getInstanceMethod(cls, sel_registerName(keys[i]));
            if (!methods[i] || strcmp(method_getTypeEncoding(methods[i]),
                                      i == 3 ? "B16@0:8" : "q16@0:8") != 0) {
                NSLog(@"[WAMigrationCompat] Inactive, unexpected or missing %s", keys[i]);
                return;
            }
        }
        for (int i = 0; i < 4; ++i)
            method_setImplementation(methods[i], i == 3 ? (IMP)disabledFlag : (IMP)zeroState);
        NSLog(@"[WAMigrationCompat] Installed four overrides on 25.1.80");
    }
}
