# Superscope v0.1.7 checkpoint C — bench build source

This is a complete development tree based on v0.1.6, not a production release. No new release is published. No Android app or APK. Keep the existing v0.1.6 installation until the lab build is compiled and tested. The normal `tdisplay` environment has no USB command interface or SPP service; the `tdisplay_companion_lab` environment enables a USB-only protocol harness. The prior release workflow is preserved as `RELEASE-WORKFLOW-BASELINE.yml` (not active in this tree). Flasher files are unchanged.

## New work
- Common 41-field backend and Checkpoint B JSON endpoint now wired to the actual main-task settings apply callback through a lab-only USB interface. Not hardware tested. Physical input still owns inactivity timer. Actions and confirmation-only settings remain blocked remotely.
- Portable link ownership (`companion_link.h`) validates explicit authorization + encryption evidence, rejects other/stale generations, requests disconnect on faults and quarantines timed-out close. Incomplete frames and congestion are bounded to five seconds.
- Native IDF callback event-copy boundary (`companion_spp_inbox.h`) uses a bounded queue, copies transient DATA_IND and tracks overflow out of band. Compiled only by lab environment; not registered, no live server. Remaining work: explicit phone approval, security evidence, SDK lifecycle/state handling and generation mapping at callback ingress, safe shutdown, resource budget. See SPP-INTEGRATION.md.
- No AGC implemented yet; future optional feature OFF by default. See ROADMAP.md and MECHANICAL-PLAN.md.

## Bench compile without local tools
Use a separate GitHub test branch or repository, not your release main branch. Upload this tree including hidden `.github` folder. The manual `Superscope companion bench build (no release)` workflow can be dispatched once the workflow exists on that test repository's default branch. It runs host tests and builds the experimental environment, uploading raw build artifacts only. No GitHub release is published. Do not use existing auto-download flasher to install these raw artifacts. A verified experimental flashing package is still required before hardware installation. Normal source release stays v0.1.6.

## USB protocol test (after verified lab firmware installation)
115200 baud, LF or CRLF line endings; use a serial terminal with send capability. Close flasher monitor first. Run on bench, off-ear, no patient data. Replies begin `SS `, followed by JSON. Ordinary logs can interleave; discard any malformed reply and request state again. USB output is synchronous and may affect timing; this is not a performance test or wireless interface.

```
SS ENABLE
SS {"op":"hello","protocol":1}
SS {"op":"get_schema","page":0}
SS {"op":"get_state"}
```
Copy `boot_session` and `rev` from the state response, then replace placeholders:
```
SS {"op":"set","boot_session":"<token>","if_rev":12,"values":{"brightness_pct":50}}
SS {"op":"get_state"}
SS DISABLE
```
Use actual revision rather than example 12. Verify LCD and new value, edit locally, then test stale revision rejection. Verify out-of-range and confirmation-only writes are rejected. Warning/sleep/wake revokes USB enable; re-enable explicitly. USB cable physical access is the lab trust boundary, not a substitute for phone authentication.

## Verification status
`sh test.sh` runs nine C++ suites and schema check. Target toolchain unavailable locally; no ESP32 or Android hardware tests, no Bluetooth security claim, no live SPP. Portable link timeouts tested with simulated transport; native callback queue is not tested on hardware. Raw audio and recording remain later milestones.

## References
ESP-IDF 4.4.7 SPP API: https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/bluetooth/esp_spp.html
Pinned SDK header: https://github.com/espressif/esp-idf/blob/v4.4.7/components/bt/host/bluedroid/api/include/api/esp_spp_api.h
The SDK header documents combined AUTHENTICATE | ENCRYPT. Do not infer verified per-peer encryption or authorization merely from a successful open.
