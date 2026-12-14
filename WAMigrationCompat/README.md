# WAMigrationCompat 0.2.1

Rootless iOS 15+. WhatsApp 25.1.80 uses stock behaviour until you tap **Test account route (30s)**. Version 26.46.74 remains read only.

In an ordinary private chat tap WA, select Test account route and send one harmless text immediately. Keep WhatsApp open and check the panel after 20 seconds. Confirm delivery with the recipient. Use Test next message for a stock comparison.

During the account test the one-to-one outgoing address property temporarily returns mode 2 for known values. This can affect concurrent sends in the app. The override ends at the first observed send or after 30 seconds, whichever comes first. Selecting the ordinary test cancels the override. Quit and reopen to reset. No persistent setting is written.

Native mode 2 can still resolve to a phone address. Reads count property calls during the window, including unrelated ones. Check To and the chat and own rows for the actual addresses. A matching ACK and a missing receipt can occur even on a delivered message.

The trace matches the first captured message by a temporary in-memory digest for 90 seconds. No plaintext, keys or raw addresses are logged. Crop screenshots to the panel.
