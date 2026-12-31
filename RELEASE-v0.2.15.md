# Superscope v0.2.15 / Windows Flasher v1.3

## Faster Bluetooth reconnect and settled connection chime

- Startup reconnect is eligible immediately after the A2DP profile-ready event, rather than waiting another 500 ms. The existing policy, authorization and teardown gates still apply.
- The initial media-ready query becomes eligible immediately on A2DP connected (formerly 200 ms). Media start still requires a successful readiness ACK; the 1500 ms readiness retry interval remains unchanged. No readiness query or start is issued during a pending disconnect.
- Retry delay for failure counts 0/1 is 500 ms (formerly 1000), count 2 is 1000 ms (formerly 2000), counts 3-5 remain 5000 ms and count 6+ remains 10000 ms. Existing teardown settling, attempt limits and manual-stop behavior remain unchanged.
- Connection/reconnection chimes used to be scheduled 350 ms after stream start, waiting only if playback was still negotiating at expiry. Now an enabled automatic chime waits 850 ms of continuous active stream and application playback readiness (including initial native-volume negotiation or software fallback), a 500 ms longer nominal settling period. If readiness is lost, settling restarts; stream stop, disconnect, teardown timeout or sleep cancels a pending notification. Chime remains one-shot; mute, zero volume and active test-loop suppress it at expiry. Manual test melody, chime waveform/level, audio stream and volume safety policy are unchanged. The timer is nonblocking and does not delay media startup. A2DP has no direct indication of the earbuds' internal speaker readiness in this build; 850 ms is a conservative bench-test value, not a guarantee of audibility.
- Serial adds `[BT] stream timing: uptime=... ms attempt-to-stream=... ms` on stream start. Uptime is ESP32 millis, not time from the physical button press; attempt timing refers to the current connection attempt, not earlier failed attempts.

Reference-first review: pinned ESP-IDF 4.4.7 A2DP initialization, audio-state and media readiness/ACK APIs (https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/bluetooth/esp_a2dp.html); ESP32-A2DP source separates connected, audio-started and media ACK events (https://github.com/pschatzmann/ESP32-A2DP/blob/main/src/BluetoothA2DPSource.cpp). No new dependencies.

## Verification and physical bench

Full host regression script passes, including retry schedule, chime continuous readiness, one-shot, cancellation and clock rollover tests. ESP32 target build and physical timing/chime audibility remain pending; Windows flasher v1.3 source unchanged. No changes to Bluetooth menus, bonds, settings schema, DSP, microphone or workflow logic (only release metadata). The earlier shutdown crash remains unresolved. Meta glasses interoperability is deferred.

After GitHub CI passes, Program Flash without erase. Compare cold boot and wake on both known-working earbuds against v0.2.14 (same saved headset, nearby, other sources disconnected). Record the stream timing and whether the full four-note chime is heard. Check manual disconnect while awake, delayed-chime cancellation, muted/zero-volume behavior, and switching to another saved device. Do not interpret a serial chime request as proof of audible playback. Research prototype, not for clinical use.
