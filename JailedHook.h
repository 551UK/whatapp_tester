#ifndef WAOSVERSION_TESTER_JAILED_HOOK_H
#define WAOSVERSION_TESTER_JAILED_HOOK_H

#import <objc/runtime.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

struct waosversion_tester_rebinding {
    const char *name;
    void *replacement;
    void **replaced;
};

#ifdef WAOSVERSION_TESTER_JAILED
void MSHookMessageEx(Class _class, SEL message, IMP hook, IMP *old);
#endif
int waosversion_tester_rebind_symbols(struct waosversion_tester_rebinding rebindings[], size_t rebindings_nel);

#ifdef __cplusplus
}
#endif

#endif
