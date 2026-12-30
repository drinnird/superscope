# Checkpoint H — listening controls and volume transition hotfix

## Owner feedback and scope
The tested firmware produces much louder audio, but changes made while holding a volume button produce audible cutoffs. Owner requests short clicks for volume and slightly longer presses for modes. Based on Checkpoint G source; preserves all six experimental build variants and Windows flasher. System > Firmware displays 0.1.7-H. No release publishing, Android app, microphone wiring or schema changes.

## Controls
| Gesture | Home | Menus |
|---|---|---|
| UP tap (<500 ms) | Volume +5 percentage points | Move up |
| DOWN tap (<500 ms) | Volume -5 percentage points | Move down |
| UP hold (500 ms) | Next mode once, wraps | Select once |
| DOWN hold (500 ms) | Previous mode once, wraps | Back once |
| Both tap | Mute/unmute | Back |
| Both hold (1.5 s) | Settings | Home |

A single-button hold is one-shot, regardless of duration; release does not generate a second action. No auto-repeat. Existing 30 ms debounce, 120 ms chord window, wake guard, orientation and inactivity rules retained. Volume popup expires one second after each tap. No settings migration.

## Audio changes
Old native `Session::target()` returned -1 for a pending downward change, causing `basePCM()` to emit all-zero buffers, drain microphone PCM, and reset the listening ramp. This could be perceived as clipping or dropout rather than amplitude saturation. In an established native session, target now stays positive for every nonzero requested volume: when the request is below confirmed or potentially in-flight volume, use a temporary attenuation ratio (integer requested/maximum possible wire level) and smooth sample-by-sample. Return to unity after ACK unless a newer decrease is pending. The ratio is only an engineering guard, not a calibrated receiver response; the remote level may change before ACK. Retain initial silent negotiation, timeout fallback, one in-flight AVRCP command, no boost above unity, explicit mute and -12 dBFS digital peak limit. No AGC or reduction in steady maximum listening volume.

Move listening and notification attenuation into the final playback pass: test melody phase is continuous through volume adjustments; microphone PCM is consumed rather than flushed for normal changes. At zero, local ramps decay to exact digital silence (roughly 0.2 s worst case from unity); a native earbud may mute immediately on its own. Nonzero software-mode volume does not scale notifications; the native receiver level affects all audio. The source cannot guarantee that the receiver's internal volume transitions are click-free. Raw PCM recording and analysis bypass these changes. Mute and disconnect remain immediate safety gates. No changes to microphone filters, gain or power policy.

## Build and verify
1. Replace Checkpoint G files with this archive on the existing `superscope-dev` branch or test repo. Keep `.github/workflows/companion-lab.yml`; do not enable the historical production release workflow. Run **Superscope companion bench build (no release)**. All six matrix jobs should compile. No local compilation needed.
2. Download the same environment artifact you tested previously (normally `superscope-tdisplay-not-release`), extract its outer artifact archive, load the inner `Superscope-tdisplay-EXPERIMENTAL.zip` into the Windows flasher. Use Program Flash only if compatibility checks pass; no erase. Do not flash this source archive.
3. Verify System > Firmware 0.1.7-H. With earbuds off-ear and at a low level, enable Audio test loop. Tap UP/DOWN repeatedly in both directions; verify one 5% step per tap, no mode changes, and no audible cutout at nonzero levels. Compare Auto/native and Software in Settings > Audio; reconnect to retry native. Verify zero/mute, no bursts, chime and warning levels, gain unchanged, and saved volume after restart. A prolonged hold should change mode once with no volume change on release. Verify both-button and menu actions, shutdown/wake/reconnect.
4. If artifacts remain, capture serial log at 115200 baud (record lab 2000000), especially `[AVRCP]` request/response/active method and Diagnostics audio underruns/overruns. Note whether the symptom occurs only on native volume or also software volume, and on UP or DOWN taps. This distinguishes receiver-side transients from source buffering. Do not test loud settings in-ear.

## Verification scope
`sh test.sh` passes all 15 host C++ suites plus Python recording interoperability, schema and synthetic package tests. Added tests for nonzero downward targets, pending upward command followed by a decrease, unity restoration, zero, smooth ramp, and one-shot holds including release threshold. Windows flasher tree unchanged. No ESP32 toolchain here; actual target compile and acoustic listening tests remain required. No patient use.
