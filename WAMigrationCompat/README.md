# WAMigrationCompat 0.1.0

Rootless iOS 15+, standard WhatsApp 25.1.80 only. Experimental. Requires active tweak injection. Keep any required expiry workaround unchanged. Disable other migration overrides (including WAMessageCompat) and WAPropsFreeze for a clean comparison.

Three integer getters and one Boolean getter return zero throughout the main process, including the incoming migration state. This could affect receiving too. No persistent flag edits or receipt changes. Remove the package and fully relaunch to restore stock getters.

Fully quit and reopen WhatsApp. Filter device console for WAMigrationCompat to check installation and first reads. Send a fresh text to an online contact and have them confirm the text arrived. Test their reply too. Repeat after four hours without re-registering. A first read confirms interception only. Record failures with elapsed time, no message contents or identifiers.
