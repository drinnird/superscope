# Superscope v0.2.8 - Bluetooth connection wizard

Source update from v0.2.7 (host-tested only); v0.2.6 remains the known physical boot baseline. No new target or physical verification claimed.

## On-device workflow
- Settings > Bluetooth opens the connection-first menu: Pair new device, Connect to existing, Disconnect, Forget device, Bluetooth settings, Back. Opening either connection branch does not itself disconnect an active peer.
- Pair new device: prepare earbuds in pairing mode > Start discovery > select a discovered device > Connect selected > connection status. The discovery list marks known peers Saved. First-boot automatic inquiry still enters the discovery list when enabled; scan settings unchanged. Cancel pending scan or back cancels inquiry/queued scan without restoring a deliberately stopped prior link.
- Connect to existing: show saved devices directly, with Active and Last indicators; select one to connect (or show the already active connection). No scan or additional pairing confirmation required for the known target. If empty, offer Pair new device.
- Connection status shows the selected device and switching, stopping discovery, connecting/authenticating, waiting for teardown, connected with audio pending, audio streaming, failure, or disconnect timeout. Done - listen returns home once A2DP is connected; audio streaming is explicitly separate. Cancel connection or back during a pending attempt requests teardown and clears queued switches/retries; a completed connection remains active when leaving. Retry connection after failure uses the same selected address; after a teardown timeout it retries teardown before starting another peer. No automatic deletion of bonds. Exact failure information depends on SDK callbacks; generic failure if unavailable. If a stale bond is suspected, explicitly forget that peer and pair again.
- Disconnect and Forget device are separate from connection. Forget device shows the catalog, confirms the selected target, disconnects that target if necessary, and requests targeted bond removal using v0.2.7 policy. Settings and test audio moved to Bluetooth settings; all prior radio/scan/reconnect/chime/test controls remain accessible.
- Existing controls unchanged: tap to scroll, hold UP select, hold DOWN back, both hold exit. Two-button exit cancels pending wizard work. No changes to settings schema, NVS catalog capacity, Bluetooth Classic/A2DP stack, DSP, flasher, MEMS pinout, or release workflow logic.

## Reference-first review
- GNOME Bluetooth setup workflow: https://help.gnome.org/gnome-help/bluetooth-connect-device.html — discovery readiness, device selection, confirmation where required, and a connected status.
- BlueZ bluetoothctl: https://github.com/bluez/bluez/blob/master/doc/bluetoothctl.rst — separate inquiry, pair, connect and removal operations; existing bonds need not be erased for a connection.
- v0.2.7 reference review and native ESP-IDF peer authorization/teardown policy remain in force. No upstream code or dependency imported. This is a guided UI over existing native operations, not an authentication protocol fix.

## Physical acceptance (pending)
1. Program Flash without erase after GitHub release passes. Verify existing devices and settings remain. Check that entering Pair new device or Connect to existing and backing out does not disconnect an active headset.
2. Pair new headset: prepare, scan, select, confirm, observe Connecting then Connected / Audio streaming. Done returns to listening. Test audio from Bluetooth settings at low volume off-ear. Try empty discovery and rescan. Verify known devices appear as Saved in discovery.
3. Connect to existing: select active headset; no teardown; then select a different known headset and verify old peer teardown before new connect, no inquiry and no old-peer retry. Both stay saved. Verify empty catalog offers pairing.
4. Back/cancel before scanning, during queued teardown, during scanning, during connecting, and while awaiting old-device switch. Confirm no later queued scan or connection starts. After connected, back and Done retain the link. Verify first-boot scan and unexpected-link-loss reconnect policy unchanged.
5. Try failing/absent device; observe failure and retry/back. Capture actual logs for RB Meta authentication issues; no claim of resolution. If teardown timeout occurs, no overlapping peer connection; retry or restart. Forget active and inactive peers separately and confirm other bonds preserved.
6. Verify display readability, gesture behavior, menu scroll, settings, AVRCP, mute, test loop, power management. MEMS validation still pending; no patient testing.

## Verification
Full `sh test.sh` passed (21 C++ suites including new portable wizard stage tests, existing Bluetooth policy and DSP, settings schema, recording interoperability, synthetic package and WAV replay). Portable tests cover state classification, not the actual ESP32 callback/menu integration. PlatformIO and target hardware unavailable here; Actions target build and physical tests required. Windows flasher v1.2 unchanged byte-for-byte. Release workflow changed only title/notes. See TEST-RESULTS.txt.
