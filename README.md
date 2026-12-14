# WAOSVersion_tester

A standalone rootful WhatsApp compatibility test build. Hooks are enabled automatically. No settings bundle or preference UI is included. The device-matched OS target table and hook implementations are retained.

## Build

Requires Theos, an iOS SDK and a Substrate-compatible rootful jailbreak. Run `make clean package FINALPACKAGE=1`. The package uses `iphoneos-arm` and the traditional `/Library/MobileSubstrate/DynamicLibraries` installation path.

The deployment target is iOS 14.0. Version 0.1.1 is arm64-only and uses runtime Objective-C hooking without a hard-linked injection library. Native function hooking is resolved dynamically when available. A local Library/Caches/WAOSVersion_tester-startup.txt marker reports constructor progress and whether selected app classes are present; it contains no account or message data. Runtime compatibility on iOS 14 has not yet been verified. Remove other WhatsApp OS-version tweaks before testing to avoid overlapping hooks. Fully close and reopen WhatsApp after installing or removing this package.

#

## Extension experiment (0.1.3)

Based on the published 0.1.1 main-app behavior. Adds the three audited consumer extension bundle IDs: ServiceExtension, Intents and ShareExtension. Extensions install shared OS/version reporting and payload hooks only, not chat UI, camera, registration, integrity or expiry overrides. Each process writes a local startup marker in its own cache directory. Other extensions are not targeted; no settings are added. Experimental, not a verified messaging fix.
