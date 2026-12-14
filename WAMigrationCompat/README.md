# WAMigrationCompat 0.2.0

Rootless comparison build for WhatsApp 25.1.80 and 26.46.74. Replaces 0.1.4. All migration overrides are removed. Previous mode preferences are ignored. This build observes sends and receipts without changing delivery.

Tap the blue WA button in a private chat, select Test next message, send one short text and reopen the panel after 20 seconds. Confirm receipt with the other person. Test on the working client too if already available. Keep existing registration and app data intact. Crop screenshots to the panel.

Each target shows its relationship to the destination or local account, address format and encrypted element type. Unmatched can include aliases. The direct field covers the top-level element only. Participants can carry all encrypted elements. The panel lists up to five targets and counts all. Identity and phash indicate presence only.

A 90-second in-memory digest links the first observed outgoing ID to the first matching message ACK and individual receipt types. Background sends, batched receipts or alternate paths may affect results. No plaintext, key material, target addresses or raw identifiers are logged. No receipt proves who physically read a message.
