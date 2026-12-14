# WAOSVersion_tester

A standalone rootful WhatsApp compatibility test build. All original Lite hooks are enabled automatically. No settings bundle or preference UI is included. The device-matched OS target table and hook implementations are retained.

## Build

Requires Theos, an iOS SDK and a Substrate-compatible rootful jailbreak. Run `make clean package FINALPACKAGE=1`. The package uses `iphoneos-arm` and the traditional `/Library/MobileSubstrate/DynamicLibraries` installation path.

The deployment target is iOS 14.0. Runtime compatibility on iOS 14 has not yet been verified. Remove other WhatsApp OS-version tweaks before testing to avoid overlapping hooks. Fully close and reopen WhatsApp after installing or removing this package.

## Licence

Original MIT-licensed code by TurkBro; rootful port and package naming by 551UK. See LICENSE for the original copyright and licence.
