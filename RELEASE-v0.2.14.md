# Superscope v0.2.14 / Windows Flasher v1.3

## Bluetooth startup reconnect

The old `btpause` flag was persisted by manual disconnect, discovery, device switching and teardown timeout. On a later boot or deep-sleep wake it could suppress the last successfully connected peer indefinitely despite both Auto reconnect and Reconnect on wake being enabled. This is a source-confirmed policy problem; the owner's exact hardware failure has not yet been verified against startup logs.

The pause now lives only in RAM, so a new operating session starts unpaused. Legacy `btpause` values are ignored (not erased, for rollback). Auto reconnect and Reconnect on wake remain persistent user settings; the last successful A2DP address/name, peer catalog and Classic bonds are unchanged. A fresh cold boot attempts the preferred peer if Auto reconnect is enabled; deep-sleep wake also requires Reconnect on wake. No preferred peer retains the existing Scan on boot behavior. The startup decision respects any manual stop already made in the current session. Manual disconnect, discovery, cancellation and switching still suppress unwanted retries in the current session; explicit successful connection resumes normal automatic retry policy. Retry delays and limits are unchanged.

Adds a concise `[BT] startup:` policy line reporting wake, auto reconnect, wake reconnect, saved peer, pause, stop and selected action. Uses the existing native Bluetooth stack; no new dependencies. Reference: ESP32-A2DP source `handle_reconnect_logic()` and common `disconnect()` distinguish last-address startup reconnect from current connection authorization (https://github.com/pschatzmann/ESP32-A2DP).

## Verification and limits

Full firmware host regression script passed, including additional startup policy tests (cold boot, wake, both reconnect switches, manual pause, no preferred peer, shutdown and session reset), existing Bluetooth wizard and retry tests, DSP, schema and package checks. Host tests do not execute ESP32/NVS hardware integration. Target compilation and physical testing pending. Flasher v1.3 code, DSP, settings schema, release workflow logic and archived compatibility work unchanged; only version/release metadata updated. The earlier shutdown race remains unresolved; do not interpret this release as a fix for that crash or Meta interoperability.

## Physical bench test

Program Flash after normal GitHub CI passes; no erase. Enable Bluetooth > Bluetooth settings > Auto reconnect and Settings > Power > Reconnect on wake. Connect a working saved headset, cold reset and verify automatic A2DP/audio. Then use Power off now (or inactivity timeout), wake and verify reconnect. Manually disconnect, ensure no retry occurs while awake, and reset/wake to verify automatic reconnect resumes. Select a second saved headset, verify the first does not interfere, and verify the second becomes the preferred startup target. Toggle Auto reconnect Off and verify no automatic startup connection; toggle it On and Reconnect on wake Off and verify wake does not initiate reconnection. Keep the complete startup log including the new policy line if any check fails. Research prototype, not for clinical use.
