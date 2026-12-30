# Superscope v0.2.7 - Bluetooth device management

Source update from v0.2.6, whose physical boot remains the known baseline. Not yet a verified target build or hardware release.

## Behavior
- Bluetooth > Saved devices lists up to 10 entries keyed by Bluetooth address; select an entry to Connect or Forget device. Active and last-successful devices are labeled. No automatic eviction. If the catalog is full, forget a chosen entry first. The stack may impose its own bond capacity.
- Disconnect immediately stops playback/test, clears retry and pending connection requests, revokes peer authorization, and pauses automatic reconnect persistently (including wake/reboot). Auto reconnect setting itself remains intact; after successful explicit A2DP connection, normal auto reconnect behavior resumes if enabled.
- Discover devices or Connect to another saved device while connected requests teardown first, then proceeds after the matching A2DP disconnected event and a short settle interval. No old preferred address is retried during the switch. If teardown cannot be confirmed within 5 s, do not start another peer; retry Disconnect or restart. This deliberately favors one-link safety over guessing that the SDK is idle.
- Forget device when active/connecting prompts to confirm the target, disconnects it, then removes that peer's bond only. When idle, select the intended entry from Saved devices. Forgetting another saved peer leaves the active audio connection alone. Wait for native GAP bond-removal completion (or confirm the bond was absent); report failure rather than silently deleting all bonds.
- Authentication success for an explicitly selected peer is recorded so a partially paired peer can be managed even without A2DP success. Authentication failure stops the selected attempt; user can explicitly retry or forget. Existing native bonds without a catalog name are imported by MAC address in normal firmware, never automatically selected as preferred.
- Keep legacy NVS peer/peername keys as last successful target and migrate into bounded peers1 catalog; new btpause flag is separate from the 43 settings. Program Flash preserves NVS. Rolling back to v0.2.6 retains the legacy last-peer behavior (does not understand the new list or pause flag). No automatic full-bond reset except the existing explicit factory-reset path.

## Reference review
- ESP32-A2DP BluetoothA2DPCommon.cpp (Apache-2.0): https://github.com/pschatzmann/ESP32-A2DP/blob/main/src/BluetoothA2DPCommon.cpp — disconnect cancels automatic reconnect before requesting teardown.
- BlueZ adapter and management APIs: https://bluez.readthedocs.io/en/latest/mgmt-api/ and https://github.com/bluez/bluez/blob/master/doc/org.bluez.Adapter.rst — separate bond removal and connection state, explicit addressed unpair, completion result.
- ESP-IDF 4.4 GAP API: https://docs.espressif.com/projects/esp-idf/en/v4.4/esp32/api-reference/bluetooth/esp_gap_bt.html — native bond list, targeted removal and remove completion event. https://raw.githubusercontent.com/espressif/esp-idf/v4.4.7/components/bt/host/bluedroid/api/include/api/esp_bt_defs.h — auth failure 0x09 and HCI status offset 0x100.
No upstream code or dependencies imported.

## Physical acceptance (not yet executed)
Use existing GitHub Actions then Windows flasher v1.2 Program Flash. Keep mic disabled until installed. Low volume, off-ear test.
1. Confirm firmware version, old saved peer migration, startup and streaming/test melody with a known working headset.
2. Disconnect; wait at least 30 s; verify no new attempt to old peer. Restart/wake; verify pause survives. Connect last explicitly; verify stream.
3. Discover while connected, select a second peer in pairing mode, confirm A2DP CONNECTED and audio STARTED. Both devices remain listed. Switch back from Saved devices without re-pairing. Check no old peer retries during switching.
4. Forget the active peer without a separate disconnect; verify bond removal success and other peer remains. Reconnect the other peer. Forget an inactive peer and verify playback continues.
5. Try RB Meta with phone Bluetooth temporarily off, glasses in pairing mode. If auth fails capture logs from discovery through A2DP terminal event; retry or explicitly forget that peer and retry pairing. A2DP compatibility/root cause not established. If timeout, retry disconnect or restart (no erase required).
6. Confirm unexpected loss still retries last successful target with auto reconnect enabled. Check retry limit, mute, AVRCP volume and wake/sleep. Inspect target heap/stack and dropped events. No patient testing.

## Verification
Host test.sh passed including 20 C++ suites, schema, package fixture, recording and synthetic WAV replay. New host tests cover the portable catalog and retry/terminal event predicates, not the ESP-IDF callback integration or physical devices. PlatformIO target and Windows builds were not executed here; the unchanged Actions build gates must pass. Flasher, DSP, display rendering except Bluetooth menus/status, settings schema, radio constraints and partition layout unchanged. See TEST-RESULTS.txt.
