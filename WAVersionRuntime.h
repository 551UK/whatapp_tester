#pragma once
#import <objc/runtime.h>
#import <objc/message.h>
#include <unistd.h>
#if __has_feature(ptrauth_calls)
#include <ptrauth.h>
#endif

static NSInteger gRealMajor, gRealMinor, gRealPatch;
static BOOL gShouldSpoofNetwork;
static NSString *gRealVersionStr, *gRealBuildStr, *gNetworkOSVersion, *gNetworkOSBuild, *gDeviceMachine;
static char gNetworkOSBuildCStr[32];
static int gBuildVersionMIB[CTL_MAXNAME];
static size_t gBuildVersionMIBLen;
static int (*_orig_sysctlbyname)(const char *, void *, size_t *, void *, size_t);
static int (*_orig_sysctl)(int *, u_int, void *, size_t *, void *, size_t);

static NSString *waosversion_tester_readSystemString(const char *key) {
    char buf[128] = {0};
    size_t len = sizeof(buf);
    if (sysctlbyname(key, buf, &len, NULL, 0) != 0 || len < 2 ||
        len > sizeof(buf) || buf[len - 1] != '\0') return nil;
    return [NSString stringWithUTF8String:buf];
}

static void waosversion_tester_initSpoofConfig(void) {
    static dispatch_once_t once;
    dispatch_once(&once, ^{
        NSOperatingSystemVersion real = NSProcessInfo.processInfo.operatingSystemVersion;
        gRealMajor = real.majorVersion;
        gRealMinor = real.minorVersion;
        gRealPatch = real.patchVersion;
        gRealVersionStr = waosversion_tester_readSystemString("kern.osproductversion") ?: UIDevice.currentDevice.systemVersion;
        gDeviceMachine = waosversion_tester_readSystemString("hw.machine");
        gRealBuildStr = waosversion_tester_readSystemString("kern.osversion");
        gNetworkOSVersion = gRealVersionStr;
        gNetworkOSBuild = gRealBuildStr;
        if (!gDeviceMachine.length || !gRealBuildStr.length || !gRealVersionStr.length ||
            gRealMajor <= 0 || gRealMajor > 27) return;
        NSString *version = nil, *build = nil;
        waosversion_tester_selectSpoofTarget(gDeviceMachine, gRealMajor, waosversion_tester_configuredProfile(), &version, &build);
        if (!version.length || !build.length || [version compare:gRealVersionStr options:NSNumericSearch] == NSOrderedAscending ||
            [build lengthOfBytesUsingEncoding:NSUTF8StringEncoding] >= sizeof(gNetworkOSBuildCStr)) return;
        gNetworkOSVersion = version;
        gNetworkOSBuild = build;
        snprintf(gNetworkOSBuildCStr, sizeof(gNetworkOSBuildCStr), "%s", build.UTF8String);
        size_t count = CTL_MAXNAME;
        if (sysctlnametomib("kern.osversion", gBuildVersionMIB, &count) == 0 && count <= CTL_MAXNAME)
            gBuildVersionMIBLen = count;
        gShouldSpoofNetwork = YES;
    });
}

static NSString * (*_orig_METAOSGetVersionString)(void) = NULL;
static NSString *_new_METAOSGetVersionString(void) {
    waosversion_tester_initSpoofConfig();
    if (gShouldSpoofNetwork && gNetworkOSVersion.length > 0) {
        return gNetworkOSVersion;
    }
    return _orig_METAOSGetVersionString ? _orig_METAOSGetVersionString() : gRealVersionStr;
}

typedef BOOL (^WAOSVersion_testerBoolCheckBlock)(void);
static WAOSVersion_testerBoolCheckBlock _new_WADeferredCheckMethodExistsInClass(void) {
    static WAOSVersion_testerBoolCheckBlock cleanBlock = ^BOOL(void) { return NO; };
    return cleanBlock;
}

// Rewrites both WhatsApp ("/<ver> Device/") and Facebook/Tigon ("FBSV/<ver>;") User-Agent OS tokens.
static NSString *waosversion_tester_rewriteUserAgentString(NSString *ua) {
    waosversion_tester_initSpoofConfig();
    if (![ua isKindOfClass:[NSString class]] || !ua.length || !gShouldSpoofNetwork || !gNetworkOSVersion.length) {
        return ua;
    }
    NSString *majorMinor = [NSString stringWithFormat:@"%ld.%ld", (long)gRealMajor, (long)gRealMinor];
    NSString *threePart = [NSString stringWithFormat:@"%ld.%ld.%ld", (long)gRealMajor, (long)gRealMinor, (long)gRealPatch];
    NSMutableArray<NSString *> *realTokens = [NSMutableArray arrayWithCapacity:3];
    if (gRealVersionStr.length > 0) [realTokens addObject:gRealVersionStr];
    if (![realTokens containsObject:threePart]) [realTokens addObject:threePart];
    if (![realTokens containsObject:majorMinor]) [realTokens addObject:majorMinor];

    NSString *out = ua;
    NSString *waTarget = [NSString stringWithFormat:@"/%@ Device/", gNetworkOSVersion];
    NSString *fbSemiTarget = [NSString stringWithFormat:@"FBSV/%@;", gNetworkOSVersion];
    NSString *fbBracketTarget = [NSString stringWithFormat:@"FBSV/%@]", gNetworkOSVersion];
    for (NSString *ver in realTokens) {
        if (!ver.length || [ver isEqualToString:gNetworkOSVersion]) continue;
        NSString *waCand = [NSString stringWithFormat:@"/%@ Device/", ver];
        if ([out containsString:waCand]) {
            out = [out stringByReplacingOccurrencesOfString:waCand withString:waTarget];
        }
        NSString *fbSemiCand = [NSString stringWithFormat:@"FBSV/%@;", ver];
        if ([out containsString:fbSemiCand]) {
            out = [out stringByReplacingOccurrencesOfString:fbSemiCand withString:fbSemiTarget];
        }
        NSString *fbBracketCand = [NSString stringWithFormat:@"FBSV/%@]", ver];
        if ([out containsString:fbBracketCand]) {
            out = [out stringByReplacingOccurrencesOfString:fbBracketCand withString:fbBracketTarget];
        }
    }
    return out;
}

typedef void (*WAHookFnPtr)(void *, void *, void **);

static void waosversion_tester_safelyHookSymbol(const char *name, void *replacement, void **orig, WAHookFnPtr hookFn, const char *logTag) {
    if (!hookFn) return;
    void *sym = dlsym(RTLD_DEFAULT, name);
    if (!sym && name[0] != '_') {
        char prefixed[128];
        snprintf(prefixed, sizeof(prefixed), "_%s", name);
        sym = dlsym(RTLD_DEFAULT, prefixed);
    }
    if (!sym) {
        NSLog(@"[%s] Symbol unavailable: %s", logTag, name);
        return;
    }
#if __has_feature(ptrauth_calls)
    const uint32_t *insnPtr = (const uint32_t *)ptrauth_strip(sym, ptrauth_key_asia);
#else
    const uint32_t *insnPtr = (const uint32_t *)sym;
#endif
    if ((uintptr_t)insnPtr % sizeof(uint32_t)) return;
    // ARM64 inline trampolines patch up to 16 bytes (4 instructions). Skip 4-byte B thunks
    // and <16-byte functions that return or tail-branch in instructions 0..2.
    for (int i = 0; i < 3; i++) {
        uint32_t insn = 0;
        memcpy(&insn, insnPtr + i, sizeof(insn));
        if ((insn & 0xFC000000) == 0x14000000 ||
            (insn & 0xFFFFFC1F) == 0xD61F0000 ||
            insn == 0xD65F03C0 || insn == 0xD65F0BFF || insn == 0xD65F0FFF) {
            NSLog(@"[%s] Skipping short ARM64 stub at %s (insn[%d]=0x%08x)", logTag, name, i, insn);
            return;
        }
    }
    NSLog(@"[%s] Successfully hooked symbol %s", logTag, name);
    hookFn(sym, replacement, orig);
}

static Method waosversion_tester_resolveInstanceMethod(Class cls, SEL sel) {
    if (!cls || !sel) return NULL;
    Method m = class_getInstanceMethod(cls, sel);
    if (!m) {
        // Pure Swift classes (_TtCs12_SwiftObject) and NSProxy subclasses do not implement
        // +resolveInstanceMethod:, and _SwiftObject aborts via swift::fatalError instead of NSException.
        Class meta = object_getClass((id)cls);
        if (meta && class_respondsToSelector(meta, @selector(resolveInstanceMethod:))) {
            @try {
                if ([cls resolveInstanceMethod:sel]) m = class_getInstanceMethod(cls, sel);
            } @catch (NSException *e) {}
        }
    }
    return m;
}

static Method waosversion_tester_resolveClassMethod(Class cls, SEL sel) {
    if (!cls || !sel) return NULL;
    Class meta = object_getClass((id)cls);
    if (!meta) return NULL;
    Method m = class_getInstanceMethod(meta, sel);
    if (!m && class_respondsToSelector(meta, @selector(resolveClassMethod:))) {
        @try {
            if ([cls resolveClassMethod:sel]) m = class_getInstanceMethod(meta, sel);
        } @catch (NSException *e) {}
    }
    return m;
}

static BOOL waosversion_tester_isBoolEncoding(char c) {
    return c == 'B' || c == 'c';
}

static void waosversion_tester_hookZeroArgBoolWhenSpoofing(Class cls, SEL sel) {
    Method m = waosversion_tester_resolveInstanceMethod(cls, sel);
    if (!m || method_getNumberOfArguments(m) != 2) return;
    char ret[16] = {0};
    method_getReturnType(m, ret, sizeof(ret));
    if (!waosversion_tester_isBoolEncoding(ret[0])) return;
    IMP orig = method_getImplementation(m);
    IMP hook = imp_implementationWithBlock(^BOOL(id receiver) {
        waosversion_tester_initSpoofConfig();
        if (gShouldSpoofNetwork) return NO;
        return ((BOOL (*)(id, SEL))orig)(receiver, sel);
    });
    class_replaceMethod(cls, sel, hook, method_getTypeEncoding(m));
}

static void waosversion_tester_hookZeroArgBoolAlwaysNO(Class cls, SEL sel) {
    Method m = waosversion_tester_resolveInstanceMethod(cls, sel);
    if (!m || method_getNumberOfArguments(m) != 2) return;
    char ret[16] = {0};
    method_getReturnType(m, ret, sizeof(ret));
    if (!waosversion_tester_isBoolEncoding(ret[0])) return;
    IMP hook = imp_implementationWithBlock(^BOOL(id receiver) {
        return NO;
    });
    class_replaceMethod(cls, sel, hook, method_getTypeEncoding(m));
}

static void waosversion_tester_invokeZeroArgVoidIfPresent(id obj, SEL sel) {
    if (!obj || !sel) return;
    Class cls = object_getClass(obj);
    if (!cls || !class_respondsToSelector(cls, sel)) return;
    Method m = class_getInstanceMethod(cls, sel);
    if (!m || method_getNumberOfArguments(m) != 2) return;
    char ret[16] = {0};
    method_getReturnType(m, ret, sizeof(ret));
    if (ret[0] != 'v') return;
    ((void (*)(id, SEL))objc_msgSend)(obj, sel);
}

static void waosversion_tester_hookUserAgentMethod0(Class targetClass, SEL sel) {
    Method m = class_getInstanceMethod(targetClass, sel);
    if (!m || method_getNumberOfArguments(m) != 2) return;
    char ret[16] = {0};
    method_getReturnType(m, ret, sizeof(ret));
    if (ret[0] != '@') return;
    IMP orig = method_getImplementation(m);
    IMP hook = imp_implementationWithBlock(^id(id receiver) {
        id ua = ((id (*)(id, SEL))orig)(receiver, sel);
        return waosversion_tester_rewriteUserAgentString(ua);
    });
    class_replaceMethod(targetClass, sel, hook, method_getTypeEncoding(m));
}

static void waosversion_tester_hookUserAgentMethod1(Class targetClass, SEL sel) {
    Method m = class_getInstanceMethod(targetClass, sel);
    if (!m || method_getNumberOfArguments(m) != 3) return;
    char ret[16] = {0}, a2[16] = {0};
    method_getReturnType(m, ret, sizeof(ret));
    method_getArgumentType(m, 2, a2, sizeof(a2));
    if (ret[0] != '@' || a2[0] != '@') return;
    IMP orig = method_getImplementation(m);
    IMP hook = imp_implementationWithBlock(^id(id receiver, id arg0) {
        id ua = ((id (*)(id, SEL, id))orig)(receiver, sel, arg0);
        return waosversion_tester_rewriteUserAgentString(ua);
    });
    class_replaceMethod(targetClass, sel, hook, method_getTypeEncoding(m));
}

// Closes pre-login registration and Tigon leaks:
// 1. Suppresses Apple DCAppAttestService registration/session payloads (whose Apple-signed X.509
//    certificate embeds the real SEP/kernel iOS version on App Store installs) and clears cached keys.
// 2. Rewrites Tigon / FOA / GraphQL User-Agents ("FBSV/<ver>;" and "/<ver> Device/").
// 3. Forces jailbroken=NO on /v2/code verification requests and log uploader dependencies.
// 4. Spoofs METATerminationReporterTerminationReportMetricData OS version strings.
static void waosversion_tester_installRegistrationAndIntegrityHooks(const char *logTag) {
    waosversion_tester_initSpoofConfig();

    // 1. DCAppAttestService & WAAttestation gating
    Class dcCls = NSClassFromString(@"DCAppAttestService");
    if (dcCls) {
        waosversion_tester_hookZeroArgBoolWhenSpoofing(dcCls, NSSelectorFromString(@"isSupported"));
    }

    Class abCls = NSClassFromString(@"WAABProperties");
    if (abCls) {
        SEL rolloutSel = NSSelectorFromString(@"ios_key_attestation_at_reg_rollout");
        Method rm = waosversion_tester_resolveInstanceMethod(abCls, rolloutSel);
        if (rm && method_getNumberOfArguments(rm) == 2) {
            char ret[16] = {0};
            method_getReturnType(rm, ret, sizeof(ret));
            IMP orig = method_getImplementation(rm);
            if (ret[0] == 'q' || ret[0] == 'Q' || ret[0] == 'l' || ret[0] == 'L') {
                IMP hook = imp_implementationWithBlock(^long long(id receiver) {
                    waosversion_tester_initSpoofConfig();
                    if (gShouldSpoofNetwork) return 0;
                    return ((long long (*)(id, SEL))orig)(receiver, rolloutSel);
                });
                class_replaceMethod(abCls, rolloutSel, hook, method_getTypeEncoding(rm));
            } else if (ret[0] == 'i' || ret[0] == 'I' || ret[0] == 's' || ret[0] == 'S' || waosversion_tester_isBoolEncoding(ret[0])) {
                IMP hook = imp_implementationWithBlock(^int(id receiver) {
                    waosversion_tester_initSpoofConfig();
                    if (gShouldSpoofNetwork) return 0;
                    return ((int (*)(id, SEL))orig)(receiver, rolloutSel);
                });
                class_replaceMethod(abCls, rolloutSel, hook, method_getTypeEncoding(rm));
            }
        }
        waosversion_tester_hookZeroArgBoolWhenSpoofing(abCls, NSSelectorFromString(@"ios_attestation_enabled"));
        waosversion_tester_hookZeroArgBoolWhenSpoofing(abCls, NSSelectorFromString(@"ban_appeals_app_attest_collection"));
        waosversion_tester_hookZeroArgBoolWhenSpoofing(abCls, NSSelectorFromString(@"ban_appeals_app_attest_collection_online"));
    }

    NSArray<NSString *> *regAttestNames = @[
        @"_TtC13WAAttestation34RegistrationAttestationManagerImpl",
        @"WARegistrationAttestationManager"
    ];
    for (NSString *clsName in regAttestNames) {
        Class regAttestCls = objc_getClass(clsName.UTF8String);
        if (!regAttestCls) continue;
        SEL clearCacheSel = NSSelectorFromString(@"clearCache");

        SEL prepSel = NSSelectorFromString(@"prepareWithCompletion:");
        Method pm = waosversion_tester_resolveInstanceMethod(regAttestCls, prepSel);
        if (pm && method_getNumberOfArguments(pm) == 3) {
            char ret[16] = {0}, a2[16] = {0};
            method_getReturnType(pm, ret, sizeof(ret));
            method_getArgumentType(pm, 2, a2, sizeof(a2));
            if (ret[0] == 'v' && a2[0] == '@') {
                IMP orig = method_getImplementation(pm);
                IMP hook = imp_implementationWithBlock(^(id receiver, id completion) {
                    waosversion_tester_initSpoofConfig();
                    if (gShouldSpoofNetwork) {
                        waosversion_tester_invokeZeroArgVoidIfPresent(receiver, clearCacheSel);
                    }
                    ((void (*)(id, SEL, id))orig)(receiver, prepSel, completion);
                });
                class_replaceMethod(regAttestCls, prepSel, hook, method_getTypeEncoding(pm));
            }
        }

        SEL payloadSel = NSSelectorFromString(@"attestationPayloadForRegistrationFor:");
        Method plm = waosversion_tester_resolveInstanceMethod(regAttestCls, payloadSel);
        if (plm && method_getNumberOfArguments(plm) == 3) {
            char ret[16] = {0}, a2[16] = {0};
            method_getReturnType(plm, ret, sizeof(ret));
            method_getArgumentType(plm, 2, a2, sizeof(a2));
            if (ret[0] == '@' && a2[0] == '@') {
                IMP orig = method_getImplementation(plm);
                IMP hook = imp_implementationWithBlock(^id(id receiver, id endpoint) {
                    waosversion_tester_initSpoofConfig();
                    if (gShouldSpoofNetwork) {
                        waosversion_tester_invokeZeroArgVoidIfPresent(receiver, clearCacheSel);
                        return nil;
                    }
                    return ((id (*)(id, SEL, id))orig)(receiver, payloadSel, endpoint);
                });
                class_replaceMethod(regAttestCls, payloadSel, hook, method_getTypeEncoding(plm));
            }
        }

        SEL assertSel = NSSelectorFromString(@"assertionFor:path:");
        Method am = waosversion_tester_resolveInstanceMethod(regAttestCls, assertSel);
        if (am && method_getNumberOfArguments(am) == 4) {
            char ret[16] = {0}, a2[16] = {0}, a3[16] = {0};
            method_getReturnType(am, ret, sizeof(ret));
            method_getArgumentType(am, 2, a2, sizeof(a2));
            method_getArgumentType(am, 3, a3, sizeof(a3));
            if (ret[0] == '@' && a2[0] == '@' && a3[0] == '@') {
                IMP orig = method_getImplementation(am);
                IMP hook = imp_implementationWithBlock(^id(id receiver, id arg0, id arg1) {
                    waosversion_tester_initSpoofConfig();
                    if (gShouldSpoofNetwork) {
                        waosversion_tester_invokeZeroArgVoidIfPresent(receiver, clearCacheSel);
                        return nil;
                    }
                    return ((id (*)(id, SEL, id, id))orig)(receiver, assertSel, arg0, arg1);
                });
                class_replaceMethod(regAttestCls, assertSel, hook, method_getTypeEncoding(am));
            }
        }
    }

    Class attestMgrCls = NSClassFromString(@"WAAttestationManager");
    if (attestMgrCls) {
        SEL obsSel = NSSelectorFromString(@"observeConnectionStateChanges");
        SEL clearSel = NSSelectorFromString(@"clear");
        Method om = waosversion_tester_resolveInstanceMethod(attestMgrCls, obsSel);
        if (om && method_getNumberOfArguments(om) == 2) {
            char ret[16] = {0};
            method_getReturnType(om, ret, sizeof(ret));
            if (ret[0] == 'v') {
                IMP orig = method_getImplementation(om);
                IMP hook = imp_implementationWithBlock(^(id receiver) {
                    waosversion_tester_initSpoofConfig();
                    if (gShouldSpoofNetwork) {
                        waosversion_tester_invokeZeroArgVoidIfPresent(receiver, clearSel);
                    }
                    ((void (*)(id, SEL))orig)(receiver, obsSel);
                });
                class_replaceMethod(attestMgrCls, obsSel, hook, method_getTypeEncoding(om));
            }
        }
    }

    // 2. Tigon / FOA / GraphQL User-Agent hooks
    Class foaCls = NSClassFromString(@"WAFOASessionStatelessAdapterImpl");
    if (foaCls) {
        waosversion_tester_hookUserAgentMethod0(foaCls, NSSelectorFromString(@"httpLoggedOutUserAgent"));
        waosversion_tester_hookUserAgentMethod1(foaCls, NSSelectorFromString(@"httpUserAgentForABProperties:"));
    }

    Class gqlHelpersCls = NSClassFromString(@"WAGraphQLHelpers");
    if (gqlHelpersCls) {
        Class meta = object_getClass((id)gqlHelpersCls);
        NSArray<NSString *> *sels = @[
            @"facebookStyleUserAgent:",
            @"facebookStyleUserAgentWithUnprocessedLanguage:",
            @"waffleStyleUserAgent:",
            @"inAppSupportStyleUserAgent:",
            @"pitaStyleUserAgent:"
        ];
        for (NSString *s in sels) {
            SEL sel = NSSelectorFromString(s);
            if (waosversion_tester_resolveClassMethod(gqlHelpersCls, sel)) {
                waosversion_tester_hookUserAgentMethod1(meta, sel);
            }
        }
    }

    Class gqlUACls = NSClassFromString(@"WAGraphQLHTTPUserAgent");
    if (gqlUACls) {
        Class meta = object_getClass((id)gqlUACls);
        NSArray<NSString *> *sels = @[
            @"facebookStyleUserAgentWithAbProperties:",
            @"facebookStyleUserAgentWithUnprocessedLanguageWithAbProperties:",
            @"waffleStyleUserAgentWithAbProperties:",
            @"inAppSupportStyleUserAgentWithAbProperties:",
            @"pitaStyleUserAgentWithAbProperties:"
        ];
        for (NSString *s in sels) {
            SEL sel = NSSelectorFromString(s);
            if (waosversion_tester_resolveClassMethod(gqlUACls, sel)) {
                waosversion_tester_hookUserAgentMethod1(meta, sel);
            }
        }
    }

    // 3. Registration /v2/code jailbroken=1 & log uploader jailbreak flag suppression
    NSArray<NSString *> *regURLNames = @[
        @"_TtC14WARegistration24WARegistrationURLBuilder",
        @"WARegistrationURLBuilder"
    ];
    const char *codePrefix = "verificationCodeRequestURLWithBaseURL:method:jailbroken:";
    size_t codePrefixLen = strlen(codePrefix);
    for (NSString *clsName in regURLNames) {
        Class regURLCls = objc_getClass(clsName.UTF8String);
        if (!regURLCls) continue;
        unsigned int mCount = 0;
        Method *methods = class_copyMethodList(regURLCls, &mCount);
        if (!methods) continue;
        for (unsigned int mi = 0; mi < mCount; mi++) {
            Method cm = methods[mi];
            SEL codeSel = method_getName(cm);
            const char *selName = codeSel ? sel_getName(codeSel) : NULL;
            if (!selName || strncmp(selName, codePrefix, codePrefixLen) != 0) continue;
            unsigned int nArgs = method_getNumberOfArguments(cm);
            if (nArgs < 10 || nArgs > 16) continue;
            char ret[16] = {0}, a4[16] = {0};
            method_getReturnType(cm, ret, sizeof(ret));
            method_getArgumentType(cm, 4, a4, sizeof(a4));
            BOOL argsValid = (ret[0] == '@' && waosversion_tester_isBoolEncoding(a4[0]));
            for (unsigned int idx = 2; argsValid && idx < nArgs; idx++) {
                if (idx == 4) continue;
                char at[16] = {0};
                method_getArgumentType(cm, idx, at, sizeof(at));
                if (at[0] != '@') argsValid = NO;
            }
            if (!argsValid) continue;
            IMP orig = method_getImplementation(cm);
            IMP hook = NULL;
            if (nArgs == 10) {
                hook = imp_implementationWithBlock(^id(id r, id b, id m, BOOL jb, id x0, id x1, id x2, id x3, id x4) {
                    return ((id (*)(id, SEL, id, id, BOOL, id, id, id, id, id))orig)(r, codeSel, b, m, NO, x0, x1, x2, x3, x4);
                });
            } else if (nArgs == 11) {
                hook = imp_implementationWithBlock(^id(id r, id b, id m, BOOL jb, id x0, id x1, id x2, id x3, id x4, id x5) {
                    return ((id (*)(id, SEL, id, id, BOOL, id, id, id, id, id, id))orig)(r, codeSel, b, m, NO, x0, x1, x2, x3, x4, x5);
                });
            } else if (nArgs == 12) {
                hook = imp_implementationWithBlock(^id(id r, id b, id m, BOOL jb, id x0, id x1, id x2, id x3, id x4, id x5, id x6) {
                    return ((id (*)(id, SEL, id, id, BOOL, id, id, id, id, id, id, id))orig)(r, codeSel, b, m, NO, x0, x1, x2, x3, x4, x5, x6);
                });
            } else if (nArgs == 13) {
                hook = imp_implementationWithBlock(^id(id r, id b, id m, BOOL jb, id x0, id x1, id x2, id x3, id x4, id x5, id x6, id x7) {
                    return ((id (*)(id, SEL, id, id, BOOL, id, id, id, id, id, id, id, id))orig)(r, codeSel, b, m, NO, x0, x1, x2, x3, x4, x5, x6, x7);
                });
            } else if (nArgs == 14) {
                hook = imp_implementationWithBlock(^id(id r, id b, id m, BOOL jb, id x0, id x1, id x2, id x3, id x4, id x5, id x6, id x7, id x8) {
                    return ((id (*)(id, SEL, id, id, BOOL, id, id, id, id, id, id, id, id, id))orig)(r, codeSel, b, m, NO, x0, x1, x2, x3, x4, x5, x6, x7, x8);
                });
            } else if (nArgs == 15) {
                hook = imp_implementationWithBlock(^id(id r, id b, id m, BOOL jb, id x0, id x1, id x2, id x3, id x4, id x5, id x6, id x7, id x8, id x9) {
                    return ((id (*)(id, SEL, id, id, BOOL, id, id, id, id, id, id, id, id, id, id))orig)(r, codeSel, b, m, NO, x0, x1, x2, x3, x4, x5, x6, x7, x8, x9);
                });
            } else if (nArgs == 16) {
                hook = imp_implementationWithBlock(^id(id r, id b, id m, BOOL jb, id x0, id x1, id x2, id x3, id x4, id x5, id x6, id x7, id x8, id x9, id x10) {
                    return ((id (*)(id, SEL, id, id, BOOL, id, id, id, id, id, id, id, id, id, id, id))orig)(r, codeSel, b, m, NO, x0, x1, x2, x3, x4, x5, x6, x7, x8, x9, x10);
                });
            }
            if (hook) {
                class_replaceMethod(regURLCls, codeSel, hook, method_getTypeEncoding(cm));
            }
        }
        free(methods);
    }

    Class logDepsCls = NSClassFromString(@"WALogUploaderContextDependencies");
    if (logDepsCls) {
        waosversion_tester_hookZeroArgBoolAlwaysNO(logDepsCls, NSSelectorFromString(@"isDeviceJailbroken"));
    }

    Class safeLogCls = NSClassFromString(@"WASafeModeLogUploaderDependencies");
    if (safeLogCls) {
        waosversion_tester_hookZeroArgBoolAlwaysNO(safeLogCls, NSSelectorFromString(@"isDeviceJailbroken"));

        SEL setJbSel = NSSelectorFromString(@"setDeviceJailbroken:");
        Method sjm = waosversion_tester_resolveInstanceMethod(safeLogCls, setJbSel);
        if (sjm && method_getNumberOfArguments(sjm) == 3) {
            char ret[16] = {0}, a2[16] = {0};
            method_getReturnType(sjm, ret, sizeof(ret));
            method_getArgumentType(sjm, 2, a2, sizeof(a2));
            if (ret[0] == 'v' && waosversion_tester_isBoolEncoding(a2[0])) {
                IMP orig = method_getImplementation(sjm);
                IMP hook = imp_implementationWithBlock(^(id receiver, BOOL jb) {
                    ((void (*)(id, SEL, BOOL))orig)(receiver, setJbSel, NO);
                });
                class_replaceMethod(safeLogCls, setJbSel, hook, method_getTypeEncoding(sjm));
            }
        }

        SEL initJbSel = NSSelectorFromString(@"initWithPreferences:currentProcessPreferences:notificationCenter:userLibraryDirectoryURL:primaryAccount:multiAccountEnabled:deviceJailbroken:");
        Method ijm = waosversion_tester_resolveInstanceMethod(safeLogCls, initJbSel);
        if (ijm && method_getNumberOfArguments(ijm) == 9) {
            char ret[16] = {0};
            method_getReturnType(ijm, ret, sizeof(ret));
            BOOL argsValid = (ret[0] == '@');
            for (unsigned int idx = 2; argsValid && idx < 6; idx++) {
                char at[16] = {0};
                method_getArgumentType(ijm, idx, at, sizeof(at));
                if (at[0] != '@') argsValid = NO;
            }
            for (unsigned int idx = 6; argsValid && idx < 9; idx++) {
                char at[16] = {0};
                method_getArgumentType(ijm, idx, at, sizeof(at));
                if (!waosversion_tester_isBoolEncoding(at[0])) argsValid = NO;
            }
            if (argsValid) {
                IMP orig = method_getImplementation(ijm);
                IMP hook = imp_implementationWithBlock(^id(id receiver, id prefs, id curPrefs, id nc, id url,
                                                           BOOL primary, BOOL multi, BOOL jb) {
                    return ((id (*)(id, SEL, id, id, id, id, BOOL, BOOL, BOOL))orig)(
                        receiver, initJbSel, prefs, curPrefs, nc, url, primary, multi, NO);
                });
                class_replaceMethod(safeLogCls, initJbSel, hook, method_getTypeEncoding(ijm));
            }
        }
    }

    // 4. Termination report OS version telemetry
    Class termCls = NSClassFromString(@"METATerminationReporterTerminationReportMetricData");
    if (termCls) {
        NSArray<NSString *> *verGetters = @[@"osVersion", @"nextOSVersion"];
        for (NSString *g in verGetters) {
            SEL gSel = NSSelectorFromString(g);
            Method gm = waosversion_tester_resolveInstanceMethod(termCls, gSel);
            if (gm && method_getNumberOfArguments(gm) == 2) {
                char ret[16] = {0};
                method_getReturnType(gm, ret, sizeof(ret));
                if (ret[0] == '@') {
                    IMP orig = method_getImplementation(gm);
                    IMP hook = imp_implementationWithBlock(^id(id receiver) {
                        id val = ((id (*)(id, SEL))orig)(receiver, gSel);
                        waosversion_tester_initSpoofConfig();
                        if (gShouldSpoofNetwork && gNetworkOSVersion.length > 0 && (![g isEqualToString:@"nextOSVersion"] || val != nil)) {
                            return gNetworkOSVersion;
                        }
                        return val;
                    });
                    class_replaceMethod(termCls, gSel, hook, method_getTypeEncoding(gm));
                }
            }
        }

        SEL setNextSel = NSSelectorFromString(@"setNextOSVersion:");
        Method snm = waosversion_tester_resolveInstanceMethod(termCls, setNextSel);
        if (snm && method_getNumberOfArguments(snm) == 3) {
            char ret[16] = {0}, a2[16] = {0};
            method_getReturnType(snm, ret, sizeof(ret));
            method_getArgumentType(snm, 2, a2, sizeof(a2));
            if (ret[0] == 'v' && a2[0] == '@') {
                IMP orig = method_getImplementation(snm);
                IMP hook = imp_implementationWithBlock(^(id receiver, id nextVer) {
                    waosversion_tester_initSpoofConfig();
                    id rep = (gShouldSpoofNetwork && gNetworkOSVersion.length > 0 && nextVer != nil) ? gNetworkOSVersion : nextVer;
                    ((void (*)(id, SEL, id))orig)(receiver, setNextSel, rep);
                });
                class_replaceMethod(termCls, setNextSel, hook, method_getTypeEncoding(snm));
            }
        }
    }

    NSLog(@"[%s] Installed registration, App Attest, Tigon User-Agent, and integrity hooks", logTag);
}

static int waosversion_tester_writeSysctlString(const char *str, void *oldp, size_t *oldlenp) {
    if (!oldlenp) {
        errno = EFAULT;
        return -1;
    }
    size_t len = strlen(str) + 1;
    if (!oldp) {
        *oldlenp = len;
        return 0;
    }
    size_t copied = (*oldlenp < len) ? *oldlenp : len;
    memcpy(oldp, str, copied);
    *oldlenp = copied;
    if (copied < len) {
        errno = ENOMEM;
        return -1;
    }
    return 0;
}

static int _new_sysctl(int *name, u_int namelen, void *oldp, size_t *oldlenp, void *newp, size_t newlen) {
    if (gShouldSpoofNetwork && !newp && newlen == 0 && name && gBuildVersionMIBLen &&
        namelen == gBuildVersionMIBLen && !memcmp(name, gBuildVersionMIB, namelen * sizeof(int)))
        return waosversion_tester_writeSysctlString(gNetworkOSBuildCStr, oldp, oldlenp);
    return (_orig_sysctl ?: sysctl)(name, namelen, oldp, oldlenp, newp, newlen);
}

static int _new_sysctlbyname(const char *name, void *oldp, size_t *oldlenp, void *newp, size_t newlen) {
    if (gShouldSpoofNetwork && !newp && newlen == 0 && name && !strcmp(name, "kern.osversion"))
        return waosversion_tester_writeSysctlString(gNetworkOSBuildCStr, oldp, oldlenp);
    return (_orig_sysctlbyname ?: sysctlbyname)(name, oldp, oldlenp, newp, newlen);
}
