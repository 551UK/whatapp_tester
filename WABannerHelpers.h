// OS-update banner and Quick Promotion detection helpers.
#pragma once
#import <UIKit/UIKit.h>
#import <Foundation/Foundation.h>
#import <objc/runtime.h>
#import <objc/message.h>

static BOOL waosversion_tester_isProxyObject(id obj) {
    if (!obj) return YES;
    Class cls = object_getClass(obj);
    if (!cls || class_isMetaClass(cls)) return YES;
    Class proxyClass = [NSProxy class];
    while (cls) {
        if (cls == proxyClass) return YES;
        cls = class_getSuperclass(cls);
    }
    return NO;
}

static BOOL waosversion_tester_inheritsFromNSObject(Class cls) {
    Class root = [NSObject class];
    while (cls) {
        if (cls == root) return YES;
        cls = class_getSuperclass(cls);
    }
    return NO;
}

static BOOL waosversion_tester_textIsOSUpdateWarning(NSString *text) {
    if (!text || waosversion_tester_isProxyObject(text) || ![text isKindOfClass:[NSString class]] || text.length == 0) return NO;
    // Hindi OS update notice on older localized clients.
    if (([text localizedCaseInsensitiveContainsString:@"iOS"] &&
         ([text containsString:@"अपडेट करना ज़रूरी है"] || [text containsString:@"अपडेट करना जरूरी है"])) ||
        ([text containsString:@"सुरक्षित रखने के लिए"] &&
         ([text containsString:@"सॉफ़्टवेयर अपडेट"] || [text containsString:@"सॉफ्टवेयर अपडेट"] || [text containsString:@"सॉफ़्टवेयर को अपडेट"] || [text containsString:@"सॉफ्टवेयर को अपडेट"]))) {
        return YES;
    }
    if ([text localizedCaseInsensitiveContainsString:@"iOS update required"] ||
        [text localizedCaseInsensitiveContainsString:@"Update your software to protect your account"] ||
        [text localizedCaseInsensitiveContainsString:@"software to log back in"] ||
        [text localizedCaseInsensitiveContainsString:@"Update your phone's software"] ||
        [text localizedCaseInsensitiveContainsString:@"Update your phone to a newer version of iOS"] ||
        [text localizedCaseInsensitiveContainsString:@"stop supporting this version of iOS"] ||
        [text localizedCaseInsensitiveContainsString:@"Update to the latest version of iOS"] ||
        [text localizedCaseInsensitiveContainsString:@"unsupported version of iOS"] ||
        [text localizedCaseInsensitiveContainsString:@"WhatsApp will stop supporting"] ||
        [text localizedCaseInsensitiveContainsString:@"no longer supports older versions of iOS"] ||
        [text localizedCaseInsensitiveContainsString:@"no longer supports your phone"] ||
        [text localizedCaseInsensitiveContainsString:@"Settings > General > Software Update"]) {
        return YES;
    }
    BOOL mentionsOS = ([text localizedCaseInsensitiveContainsString:@"iOS"] ||
                       [text localizedCaseInsensitiveContainsString:@"operating system"] ||
                       [text localizedCaseInsensitiveContainsString:@"phone's software"] ||
                       [text localizedCaseInsensitiveContainsString:@"device's software"] ||
                       [text localizedCaseInsensitiveContainsString:@"your software"]);
    if (mentionsOS &&
        ([text localizedCaseInsensitiveContainsString:@"Software Update"] ||
         [text localizedCaseInsensitiveContainsString:@"protect your account"] ||
         [text localizedCaseInsensitiveContainsString:@"security update"] ||
         [text localizedCaseInsensitiveContainsString:@"continue using WhatsApp"] ||
         [text localizedCaseInsensitiveContainsString:@"newer version"] ||
         [text localizedCaseInsensitiveContainsString:@"latest version"] ||
         [text localizedCaseInsensitiveContainsString:@"outdated"])) {
        return YES;
    }
    return NO;
}

static BOOL waosversion_tester_urlIsOSUpdateTarget(NSString *urlStr) {
    if (!urlStr || waosversion_tester_isProxyObject(urlStr) || ![urlStr isKindOfClass:[NSString class]] || urlStr.length == 0) return NO;
    if ([urlStr localizedCaseInsensitiveContainsString:@"SOFTWARE_UPDATE"] ||
        [urlStr localizedCaseInsensitiveContainsString:@"about-supported-operating-systems"] ||
        [urlStr localizedCaseInsensitiveContainsString:@"supported-operating-systems"]) {
        return YES;
    }
    if ([urlStr localizedCaseInsensitiveContainsString:@"faq.whatsapp.com"] &&
        ([urlStr containsString:@"235550611220347"] ||
         [urlStr containsString:@"525561442958906"] ||
         [urlStr containsString:@"1464212650794302"])) {
        return YES;
    }
    return NO;
}

static id waosversion_tester_safeObjectProperty(id obj, SEL sel) {
    if (!obj || !sel || waosversion_tester_isProxyObject(obj)) return nil;
    Class cls = object_getClass(obj);
    Method m = class_getInstanceMethod(cls, sel);
    if (!m && waosversion_tester_inheritsFromNSObject(cls)) {
        @try {
            if ([cls resolveInstanceMethod:sel]) {
                m = class_getInstanceMethod(cls, sel);
            }
        } @catch (NSException *e) {
            return nil;
        }
    }
    if (!m || method_getNumberOfArguments(m) != 2) return nil;
    char retType[16] = {0};
    method_getReturnType(m, retType, sizeof(retType));
    if (retType[0] != '@') return nil;
    @try {
        id val = ((id (*)(id, SEL))objc_msgSend)(obj, sel);
        if (!val || waosversion_tester_isProxyObject(val)) return nil;
        return val;
    } @catch (NSException *e) {}
    return nil;
}

static NSString *waosversion_tester_safeStringProperty(id obj, SEL sel) {
    id val = waosversion_tester_safeObjectProperty(obj, sel);
    if (!val) return nil;
    @try {
        if ([val isKindOfClass:[NSString class]]) return (NSString *)val;
        if ([val isKindOfClass:[NSAttributedString class]]) return [(NSAttributedString *)val string];
    } @catch (NSException *e) {}
    return nil;
}

static BOOL waosversion_tester_isOSUpdateQuickPromotion(id promo) {
    if (!promo) return NO;
    id creative = waosversion_tester_safeObjectProperty(promo, NSSelectorFromString(@"qpCreative"));
    if (!creative) return NO;

    NSArray<NSString *> *textSels = @[@"title", @"content", @"header", @"footer"];
    for (NSString *selName in textSels) {
        NSString *s = waosversion_tester_safeStringProperty(creative, NSSelectorFromString(selName));
        if (waosversion_tester_textIsOSUpdateWarning(s)) return YES;
    }

    NSArray<NSString *> *actionSels = @[@"primaryAction", @"secondaryAction"];
    for (NSString *selName in actionSels) {
        id action = waosversion_tester_safeObjectProperty(creative, NSSelectorFromString(selName));
        if (!action) continue;
        if (waosversion_tester_textIsOSUpdateWarning(waosversion_tester_safeStringProperty(action, NSSelectorFromString(@"title")))) {
            return YES;
        }
        if (waosversion_tester_urlIsOSUpdateTarget(waosversion_tester_safeStringProperty(action, NSSelectorFromString(@"URL"))) ||
            waosversion_tester_urlIsOSUpdateTarget(waosversion_tester_safeStringProperty(action, NSSelectorFromString(@"fallbackURL")))) {
            return YES;
        }
    }

    id bullets = waosversion_tester_safeObjectProperty(creative, NSSelectorFromString(@"bulletListArray"));
    if ([bullets isKindOfClass:[NSArray class]]) {
        for (id bullet in (NSArray *)bullets) {
            if (waosversion_tester_textIsOSUpdateWarning(waosversion_tester_safeStringProperty(bullet, NSSelectorFromString(@"title"))) ||
                waosversion_tester_textIsOSUpdateWarning(waosversion_tester_safeStringProperty(bullet, NSSelectorFromString(@"subtitle")))) {
                return YES;
            }
        }
    }
    return NO;
}

static NSArray *waosversion_tester_filterOSUpdatePromotions(NSArray *promotions) {
    if (!promotions || waosversion_tester_isProxyObject(promotions) || ![promotions isKindOfClass:[NSArray class]] || promotions.count == 0) return promotions;
    NSMutableArray *filtered = nil;
    for (NSUInteger i = 0; i < promotions.count; i++) {
        id promo = promotions[i];
        if (waosversion_tester_isOSUpdateQuickPromotion(promo)) {
            if (!filtered) {
                filtered = [NSMutableArray arrayWithCapacity:promotions.count - 1];
                for (NSUInteger j = 0; j < i; j++) {
                    [filtered addObject:promotions[j]];
                }
            }
        } else if (filtered) {
            [filtered addObject:promo];
        }
    }
    return filtered ? [filtered copy] : promotions;
}

static BOOL waosversion_tester_bannerViewContainsOSUpdateWarning(UIView *v, int depth, BOOL allowTableCells) {
    if (!v || depth > 10 || waosversion_tester_isProxyObject(v)) return NO;
    if ([v isKindOfClass:[UITabBar class]] || [v isKindOfClass:[UINavigationBar class]]) {
        return NO;
    }
    if (!allowTableCells && ([v isKindOfClass:[UITableView class]] || [v isKindOfClass:[UITableViewCell class]])) {
        return NO;
    }

    if ([v isKindOfClass:[UILabel class]]) {
        UILabel *lbl = (UILabel *)v;
        if (waosversion_tester_textIsOSUpdateWarning(lbl.text) ||
            waosversion_tester_textIsOSUpdateWarning(lbl.attributedText.string)) {
            return YES;
        }
    } else if ([v isKindOfClass:[UITextView class]]) {
        UITextView *tv = (UITextView *)v;
        if (waosversion_tester_textIsOSUpdateWarning(tv.text) ||
            waosversion_tester_textIsOSUpdateWarning(tv.attributedText.string)) {
            return YES;
        }
    } else if ([v isKindOfClass:[UIButton class]]) {
        UIButton *btn = (UIButton *)v;
        if (waosversion_tester_textIsOSUpdateWarning(btn.currentTitle) ||
            waosversion_tester_textIsOSUpdateWarning(btn.currentAttributedTitle.string)) {
            return YES;
        }
    } else {
        // Handles custom WhatsApp text views such as WDSAttributedLabel (UIView subclass with -text)
        // and WDSInsetBanner (with -config returning WDSBannerConfiguration having -title and -body).
        if (waosversion_tester_textIsOSUpdateWarning(waosversion_tester_safeStringProperty(v, @selector(text))) ||
            waosversion_tester_textIsOSUpdateWarning(waosversion_tester_safeStringProperty(v, @selector(attributedText)))) {
            return YES;
        }
        id cfg = waosversion_tester_safeObjectProperty(v, NSSelectorFromString(@"config"));
        if (cfg) {
            if (waosversion_tester_textIsOSUpdateWarning(waosversion_tester_safeStringProperty(cfg, NSSelectorFromString(@"title"))) ||
                waosversion_tester_textIsOSUpdateWarning(waosversion_tester_safeStringProperty(cfg, NSSelectorFromString(@"body")))) {
                return YES;
            }
        }
    }

    @try {
        if (waosversion_tester_textIsOSUpdateWarning(v.accessibilityLabel) ||
            waosversion_tester_textIsOSUpdateWarning(v.accessibilityValue)) {
            return YES;
        }
    } @catch (NSException *e) {}

    for (UIView *sub in v.subviews) {
        if (waosversion_tester_bannerViewContainsOSUpdateWarning(sub, depth + 1, allowTableCells)) {
            return YES;
        }
    }
    return NO;
}
