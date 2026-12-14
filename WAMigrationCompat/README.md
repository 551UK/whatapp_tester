# WAMigrationCompat 0.1.1

Experimental rootless build for standard WhatsApp 25.1.80 on iOS 15+. Replaces 0.1.0. Leave expiry support unchanged and disable conflicting messaging tweaks.

The default is Outgoing 2. Only the outgoing migration state is overridden. Stock passes through the original value. Outgoing 1 selects the other explicit branch. Other properties including incoming migration follow WhatsApp. The selected mode persists in app preferences.

Hold two fingers still for one second in Chats to see the panel. Compare before and after sending one fresh text to an online contact. Confirm receipt directly. Counters include background activity and count method calls, not unique messages. No message contents or identifiers are saved. A server ACK does not prove delivery.

Fully quit and reopen after selecting a mode. Verify Active in the panel. If delivery works, repeat after four hours. If receiving or sending gets worse, select Stock and relaunch or uninstall and relaunch.

The last device count and send result are raw values from separate callbacks. A dash means no observation. Numeric results are not interpreted as success or failure.
