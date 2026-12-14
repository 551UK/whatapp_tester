# WAMigrationCompat 0.8.0

## Native key-bundle recovery on WhatsApp 25.1.80

Open a private chat and choose **WA → Refresh devices + key bundles**. Wait for the blue button to show OK, then send one new text normally. Check whether it actually reaches the other person. Unlike 0.7.0, this requests fresh prekey bundles for the exact peer and the sender's linked devices even if local sessions already exist. It first merges pending device changes if present and refreshes the device list. The normal WhatsApp bundle fetcher processes responses and identity checks; the tweak does not delete local sessions, force acceptance of changed identities, fabricate receipts, bypass backoff or automatically resend messages. Normal WhatsApp recovery may update key state or handle invalid devices according to its own rules. OK now means the bundle fetch callback returned without reported errors, not that delivery is fixed. If the callback times out, the native request may still be pending. The newer phone remains read only.

For simultaneous observation, arm **Watch linked copies (90s)** on 26.46.74 first. A matching code means the copy reached an observed incoming handler. A missing code is inconclusive. The newer phone remains read only.

## Linked comparison on either version

Open the same chat on both devices and tap **WA → Compare latest message**. If the newest message is outgoing, compare its eight-character code and raw local status. A matching code is evidence of the same message in both local histories. Receipt state can differ between clients. Neither code proves receipt by the contact.

For a live comparison, select **Watch linked copies (90s)** on the receiving linked phone. Leave WhatsApp open there. On the sending phone select **Test next message (90s)** and send one new text. Compare the Send code with the linked watch results. An arrival means the app saw a same-account copy. A drop is the app's own decision for that copy. An empty result can also mean another processing path, a missed hook or unrecognized self address. Watch keeps up to four short hashes with event labels in memory for three minutes. No chat text is read.

## Combined experiment on 25.1.80

The combined option also tries the verified local LID as input to the native message ID generator during the selected insertion. **ID input LID • send matched** means the transmitted ID matched that generated value. **Route scoped • ID unchanged** means no substitution was observed. Neither confirms delivery. The separate address test keeps the original identifier input.

In a private chat choose **WA → Refresh + LID message ID**. This requests a recipient LID if applicable and a device refresh for the peer and available local phone identity. When the blue button shows **OK**, send one new text in that chat within 30 seconds. OK refers only to the device callback. Address lookup runs independently and can still be pending. The alternate route is limited to this peer. Reopen WA for the result. The trace selects the first outgoing stanza, so avoid simultaneous sends.

## Device refresh on 25.1.80

In a private chat tap **WA → Refresh chat devices**. This asks the app to query that recipient’s devices once. It cancels any armed address trial. **OK** means the app returned success, which may include an empty lookup. It does not confirm a change to the cache or message delivery. Send one new plain text after OK. The normal send is observed for 90 seconds. **!** or **?** means open the panel for the reason. The app controls network scheduling and backoff. No keys are deleted and no messages are resent.

## Separate address test

Experimental rootless build. Default sending is unchanged. WhatsApp 26.46.74 is read only. On 25.1.80 open an existing private chat and use **WA → Send with verified LID (30s)** before sending one short, non-sensitive text. Only the first eligible outgoing insertion within the window can use the alternate address. Avoid concurrent sends. Closing the app cancels the test.

The build checks the local account's LID device and verifies a recipient phone → LID → phone round trip through WhatsApp. An unavailable or inconsistent mapping leaves the send on the default path. The alternate address is scoped to the same chat and thread during message creation. WhatsApp still constructs, stores and encrypts the message. A test message can remain in history under the alternate address. The tweak makes no direct edits to saved contacts, session keys or encrypted messages.

Reopen WA to inspect the actual send. "Insert scoped" only confirms the input selection. Check the destination and target rows, then confirm delivery with the other person. The 90-second trace may miss receipts even on delivered messages. Test next message uses stock routing. No message content or addresses are logged.
