# WAMigrationCompat 0.1.4

Experimental rootless build for standard WhatsApp 25.1.80 on iOS 15+. Replaces 0.1.3. Leave expiry support unchanged and disable conflicting messaging tweaks.

New installs default to Stock. Previously selected modes persist. Only the outgoing migration state is overridden. Stock passes through the original value. Outgoing 1 selects the other explicit branch. Other properties including incoming migration follow WhatsApp. The selected mode persists in app preferences.

Tap the blue WA button on the right in Chats to see the panel. Compare before and after sending one fresh text to an online contact. Confirm receipt directly. Counters include background activity and count method calls, not unique messages. No message contents or identifiers are saved. A server ACK does not prove delivery.

Fully quit and reopen after selecting a mode. Verify Active in the panel. If delivery works, repeat after four hours. If receiving or sending gets worse, select Stock and relaunch or uninstall and relaunch.

The last device count and send result are raw values from separate callbacks. A dash means no observation. Numeric results are not interpreted as success or failure.

## Single-message test

Select Stock and relaunch before comparing clients. In an ordinary one-to-one chat tap the blue WA button, tap **Test next message (90s)** and send one fresh text immediately. Keep WhatsApp open and reopen the panel after 15 seconds. The top section matches the first outgoing stanza with a usable ID to the first matching message ACK and receipt types. The remaining counters are app-wide. A short-lived digest is used only in memory. Re-arming resets the test.

A missing error attribute is different from a missing ACK. Neither an ACK nor an untyped receipt proves the intended person received the text. Background sends may win the first slot. Batched receipts, alternate paths or a suspended app can leave observations incomplete. No automatic retries or changes to receipt handling.

Drag the button to move it. The two-finger hold remains available. A version mismatch opens an explanation and leaves messaging unchanged. If the button is missing, check that injection is enabled for WhatsApp and WAMigrationCompat, then fully close and reopen WhatsApp.

## Participant counts in 0.1.4

For a private chat, Chat counts explicit targets matching the destination user address. Its enc count checks for an encrypted child element only. Own counts local account matches and ? means the check was unavailable. Unmatched includes alternate forms of the same address and unreadable entries. Direct enc indicates a separate top-level encrypted element. No target identifiers or message bodies are recorded. These counts do not establish delivery or decryption.
