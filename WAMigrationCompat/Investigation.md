# One-to-one delivery comparison

Scope covers standard iOS WhatsApp 25.1.80 and 26.46.74. These are static observations and opt-in client tests. The server and recipient processing paths are not available in the sender IPA.

## What the captures establish

Both sends had two encrypted participant entries of type msg, one for the chat and one for the local account. Both had matching acknowledgements without explicit errors or refresh_lid. Neither showed a top-level encrypted element, device identity element or outgoing phash. The newer client showed delivery even though the trace detected no receipt. Receipt absence in this panel is inconclusive. Only the address family differed among these observed fields. Device role, registration and software version were not controlled independently.

## Code reviewed

Offsets below are hexadecimal file offsets in the inspected arm64 images. They are evidence for review only. No offset patches are used.

| Path | 25.1.80 | 26.46.74 | Interpretation |
|---|---|---|---|
| Chat insertion in WhatsApp | 2ee3ffc reads chatJID, 2ee41d4 requests outbox configuration, 2ee449c creates recipients | 431a430 reads chatJID, 431a62c requests configuration, 431a7f0 creates recipients | Test a verified alias at creation, before the encryption task. Changing just outgoingChatJID did not change the captured targets. |
| Message identifier in WhatsApp | 2ee4038 reads userJID | 431a418 reads lidUserJID | The identifier uses sender data and randomness. A different seed does not establish a validation failure. |
| Encryption request in WhatsApp | WARegularMessagingSendTask at 1ced704 uses an error output | WAE2EEMessagingSendTask at 81d70c uses a completion | Different pipelines. Both observed messages still had two encrypted entries. No cryptographic state is edited. |
| Server acknowledgement in WhatsApp | 2c2a3bc compares error to zero | 82afc4 checks 500 and 82b22c checks 419 | No applicable nonzero code observed. No blind resend. |
| Incoming receipt in WhatsApp | 311ad60 uses three arguments | a8e4b0 uses one | Use the correct callback for each release. Batch and alternate receipt paths remain possible. |
| Device reconciliation in WhatsApp | 2c2a9d4 compares the server participant hash and 2c270e8 invokes device query with context 6 | b0ef20 also evaluates device hashes | A manual native device query tests stale device state without modifying addresses. Outgoing phash absence does not determine what the server returned. |

## Timing and registration

In 25.1.80 SharedModules, the sync error parser at 1493e9c checks for an error element. It reads code and backoff. Missing or invalid details can produce the fallback error 520 and 10,800 seconds at 1493fac. A device sync response handler calls this parser at 960d38. That is a delay after an error, not a timer triggered by registration. The numeric error inside a sync response is separate from a message acknowledgement. Other three-hour constants include media routing and status logic.

The newer release includes primary identity refresh, scoped encryption sessions and companion contact mapping repair. Feature presence alone does not tell us whether these ran for a specific message. The same applies to registration markers, privacy tokens and server configuration. Changing these without a demonstrated failure could disrupt working reception or linked devices.

## Test boundaries

The two individual tests in 0.4.0 are independent. Refresh chat devices asks for the current private peer only. A positive callback can also mean that the app filtered all query candidates. Send with verified LID requires an exact round trip and a consistent local identity. It applies only during a matching insertion. A screenshot of an address change is not a delivery test. Use direct recipient confirmation of the same new text.

## Native sync path in 0.4.0

The legacy resend handler at 0x2c270e0 requests a device query with context 6. In remainingQuerySyncBackoffForMetadataProtocolKey:context: at 0x2c833fc, contexts 6 and 7 return zero for the local delay. The combined experiment requests that built-in query once. It leaves the app's scheduling, network handling and server responses intact. The delay and pending dispatch indicators are app-wide observations for context 6 during that request. A dispatch observation does not prove transmission. The separate LID lookup follows the nil completion call at 0x2c7d400.

The trace also checks for matching message IDs in device backfill decisions, participant hash mismatch reports and send failures. These callbacks preserve native results. Absence of a report does not establish success.

## 0.5.0 sender input and receipt coverage

On 0.4.0 the old client produced two encrypted LID targets and a matching ACK without an explicit error. The test still showed one tick. The device query completed, dispatch was seen, no delay measurement was captured and the backfill decision was negative. This weakens the address-only explanation.

The call at 0x2ee4048 takes the account userJID. The newer call at 0x431a420 passes lidUserJID through the class selector stub at 0x6ba0c10. Both generators consume stringRepresentation and random data. There is no evidence the server validates this input. The combined experiment changes the input once if both identities are recognized as self. The original generator supplies the ID. A temporary digest compares the result with the outgoing stanza.

The receipt handlers read stanzaIDs at 0x311b028 and 0x818ee0. The trace now checks this collection in addition to the top-level ID, including receipts for multiple messages. The trace leaves receipt processing and tick state alone.

## 0.6.0 linked-device evidence

0.5.0 matched the sender LID experiment to the actual outgoing ID. A single tick remained visible. Further ID changes are low priority. Both versions expose WAMutableChatSession.lastMessage, WAMessage.messageID and WAMessageIDBase.stanzaID. Compare the first four SHA-256 bytes of that ID independently of the earlier trace. Numeric local statuses are left untranslated across versions.

For live linked copies the two incoming handlers are at 0x3118e74 and 0x4af324. The explicit ACK-and-drop paths are at 0x3118d94 and 0x30b57d8. Neither hook changes processing. A match on a linked device establishes an independent observation on the sender's account only. It cannot establish what happened to the recipient copy.

## 0.7.0 distribution and session preparation

The linked phone still showed the earlier incoming message while two later sends were visible only on the older phone. No matching saved outgoing record was available on that screen. This does not locate the loss at the server.

In 25.1.80 the notification extension can leave device changes for WASignalManager. The main app uses the merge completion at 0x312073c with block descriptor 0x4072cd0 (BOOL and signed 64-bit value). The test reports the raw callback values. The resend path at 0x2c26d08 fetches device lists and then reads deviceJIDs. Preparation disables primary-device inference and excludes the sending device. The native prekey helper at 0x151fab8 checks for absent sessions at 0x1520be0 before the fetch at 0x1520b3c. The count is an observation during preparation and can include concurrent work. An existing session can still be stale. In 26.46.74 the store uses a session scope at 0x5393c0 and has a separate PQ check at 0x683184. These APIs are not interchangeable.

The legacy registration marker getter can create a UUID at 0x152788c. Reading it would not prove server registration. Only local account and device consistency are checked. The panel also compares participant encryption version and meta presence. Incoming observation starts at 0x3118b08 and 0x479a28 before the later handlers. Self-device recognition, foreground processing and a matching identifier are still required.

## 0.8.0 native bundle recovery

The 0.7.0 trial showed zero missing sessions on the broken phone and did not restore delivery. Two-tick messages in the screenshots were sent from the working phone. Existing sessions are not evidence of compatible or current remote key state. In the old SharedModules the native prekey-fetcher class implements requestPrekeysForDeviceJIDs:chatJID:forIdentityChange:useDeprecatedSessions:context:completion: at 0x152b420 (encoding v56@0:8@16@24B32B36q40@?48). The normal encryption path calls it at 0x1520b3c with identity-change false and context 1; its completion block descriptor at 0x2141af0 points to v16@?0@"NSDictionary"8. WAPendingPrekeyTask adds errors at 0x177d520 and its error dictionary is initially nil. The new explicit operation calls the native fetcher for checked exact devices after device refresh, with identity-change false and non-deprecated sessions. It waits for the actual callback instead of assuming two seconds means success. It neither deletes keys nor forces identity trust. Native key-bundle refresh is a candidate recovery, not a confirmed fix; a missing delivery result after an error-free fetch would weaken stale key-bundle explanations.
