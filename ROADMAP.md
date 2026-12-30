> **Current checkpoint I:** See [CHECKPOINT-I.md](CHECKPOINT-I.md). Optional persistent volume popup, explicit unmuted startup, boot button release guard and coalesced native volume commands. Schema 4 (42 settings). Earlier checkpoint/release instructions below are historical; use the bench workflow only.

> **Current checkpoint H:** See [CHECKPOINT-H.md](CHECKPOINT-H.md) for revised controls and smooth AVRCP transitions. Earlier instructions are historical where they conflict. Build using the experimental GitHub Actions workflow, not the historical release workflow.

> **Checkpoint F (current development):** See [CHECKPOINT-F.md](CHECKPOINT-F.md) for the raw PCM recording bench. New `tdisplay_record_lab` target only; no Android app or live SPP recording. Existing release and earlier checkpoint descriptions are historical. Target and hardware verification pending.

# Superscope development roadmap

Version numbers are proposed milestones, not delivery dates. Advance only after each gate passes on the actual original LilyGO T-Display ESP32 and earbuds. This is a bench/research prototype; none of the readings or classifiers is validated for clinical care. No ECG is planned. Wi-Fi remains initialized but stopped, with no provisioning until explicitly implemented and enabled in a future release.

| Milestone | Scope | Acceptance gate |
|---|---|---|
| 0.1.1 - UI and connectivity repair | Classic-only controller configuration, stage-specific errors, first-boot discovery, confirmed pairing, reconnect, original low-level connection/test chime, white gain display and one-second overlay, buffered LCD regions, Wi-Fi initialized in NULL mode and stopped, verified erase and erase & flash in Windows flasher 1.1 | GitHub Actions builds both jobs, verified erase completes once, device boots, discovers intended earbuds, streams chime, reconnects, no visible header flicker, both buttons work, diagnostics show Wi-Fi stopped and microphone disabled |
| 0.1.5 - independent audio and shared backend | Global digital volume, per-mode manual gain, independent notification level, limiter indicator, 39-field schema, validated local setters | CI, off-ear gain/volume/persistence tests, sleep and reconnect regression |
| 0.1.6 - AVRCP volume | Native controller, fallback, curves, synchronized peer changes, 41-field backend | CI; off-ear response, unsupported peer fallback, volume persistence and sleep regression |
| 0.1.7 - companion transport | Authenticated Classic SPP, remote command dispatcher, capability/schema discovery, state synchronization, local confirmation and telemetry | Concurrent A2DP + phone tests; authorization, malformed inputs, revision conflicts, congestion and wake tests; no app yet |
| 0.2.0 - microphone and acoustics | SPK0641HT4H-1 PDM bring-up, validate channel, capture rate, noise and clipping, stable mono-to-stereo A2DP, filter and gain response, latency and buffering tests, live waveform, dual O-ring disposable chestpiece socket, acoustic path and seal tests | Known electrical/acoustic inputs captured correctly at 20 Hz to 8 kHz where hardware permits, no unexplained gaps or clipping, test fixture and earbuds characterized, acoustic output levels measured |
| 0.2.x - recording stream | Raw/filtered PCM taps, 24 kHz mono proposal, negotiated format, bounded RAM queue, sample indices and gap reporting | Known waveform and drop detection; simultaneous A2DP/SPP stress; no permanent ESP32 audio files |
| 0.3.0 - real visualization | FFT waterfall, calibrated relative dBFS, pre-gain signal-quality flags and advisory acoustic contact estimation, real waveform and configurable display windows, distinguish demo from live | FFT peaks and transient behavior verified against known signals and respiratory recordings; measurements suppressed on invalid input; acceptable memory/CPU headroom while streaming |
| 0.4.0 - cardiac analysis | Acoustic rate estimate, interval trend, PCG envelope, experimental S1/S2 segmentation and systole/diastole markers | Rate errors, missed/double beats and uncertainty evaluated against annotated recordings and simulator; no displayed rate when signal unreliable |
| 0.5.0 - pulmonary analysis | Breath cycle envelope, experimental respiratory rate, relative intensity comparison between matched sites, tonal/transient visualization for wheezes and crackles; preserve stridor, grunting and low-frequency content | Annotated recordings and matched-site bench tests; no automated diagnosis of diminished/absent sounds or airway obstruction; no noise suppression that erases important transients |
| 0.6.0 - bowel and vascular analysis | Observation timer, candidate acoustic event count, quadrant labels, activity timeline; vascular envelope, pulsatile acoustic rate and spectral display | Evaluate event counting vs noise and movement; no labels of bowel motility, stenosis or blood flow velocity |
| 0.7.0 - portable device reliability | Battery voltage and calibrated battery estimate, low-battery behavior, display dimming, safe sleep/wake, reconnect stress tests, memory/CPU/latency optimization; mechanical integration and cleaning considerations | Extended streaming tests, predictable restart behavior, electrical/acoustic bench safety checks |
| 0.8.0+ - optional research features | Optional conservative noise reduction, candidate murmur/wheeze/crackle recognition with independent held-out datasets; optional AGC (OFF by default, independent per mode); no Wi-Fi activation | Quantify false positives/negatives, compare raw vs processed sound, test privacy and security; no patient use or diagnostic claims without appropriate validation |

## Test order for 0.1.1

1. Run CI and download the matching flasher 1.1 from the new release. Test only a USB-connected board on the bench.
2. If a clean start is desired, choose Erase & Flash and wait for all 4 MB of erased readback to pass; otherwise normal Flash ESP32 is sufficient. Do not automatically erase again on a failure.
3. Reset, open serial at 115200, check the exact [WIFI] and [BT] stage messages. A2DP ready is asynchronous. First-boot discovery should open if no saved peer. Existing preferences persist on normal update.
4. Put earbuds into pairing mode. Select and confirm the desired device. The first connection or reconnection should play a soft four-note chime after audio starts. Keep earbuds off your ears or at low volume for initial testing. Audio is otherwise silent with mic disabled. Use Bluetooth > Play test melody to repeat it.
5. Hold both to return to home, test tap mode cycling and hold gain, one-second overlay after release, white gain text, and absence of header blinking.
6. Test disconnect/reconnect, settings persistence, scan with All devices if audio filter misses earbuds, and repeat across resets. Do not enable the microphone until wired.

## Data and safety constraints

- Listening gain is distinct from pre-gain analysis. A2DP latency and earbud DSP are not under complete device control.
- Fixed digital limiter and quiet chime do not establish actual ear-canal sound pressure. Verify on a test fixture before any listening; no patient-contact testing or diagnosis with this prototype.
- Acoustic pulse/heart rate is not ECG or a peripheral pulse measurement. A spectrogram is not a diagnostic classifier. No sound detected is not evidence that a physiological sound is absent.
- No cloud dependency or automatic patient recording. No ECG hardware. Preserve Wi-Fi provisioning source in Windows app but do not transmit Wi-Fi credentials until a compatible opt-in protocol exists.

### v0.1.3 audio test milestone

Continuous session-only stereo test loop through all mode screens and menus. Validate audible gain changes, mute/unmute, uninterrupted audio across menu navigation, per-mode gain memory, and automatic stop on disconnect. Keep microphone disabled and Wi-Fi initialized but off. Historical milestone; superseded by 0.1.5 volume test. Flasher remains v1.2.

### v0.1.4 power and reconnect milestone

Source includes configurable idle timer, ten-second mixed warning, consumed cancel/wake gesture, graceful shutdown, deep sleep and expanded Bluetooth diagnostics/retry. Acceptance: capture clean cold boot and reconnection logs; confirm no accidental pairing, repeat reconnect over power cycles and sleep; test 1- and 10-minute timeout, cancellation in every menu and held buttons, six warning beeps over test melody, wake using each physical button, and battery standby draw. No claims of actual reconnection speed or standby current until measured. User reports manual shutdown and reconnect work; retain and regression-test in v0.1.5.

## Future Android companion (deferred)

No Android app or APK until explicitly authorized. All recording files, saving, playback, export/sharing and consent workflows reside on Android, not ESP32. Future app queries firmware capabilities and the standardized schema, changes all supported settings, and receives live state/diagnostic events. Raw/filtered recording excludes listening volume, notifications and test audio. Physical button presses alone reset inactivity; recording must end cleanly on sleep unless a separately approved policy is added. AGC may be included later, OFF by default; contact estimate advisory only, no automatic contact-driven gain/mute/record changes. No ECG. Keep Wi-Fi OFF, BLE disabled and direct earbud listening independent of phone.

## Previous checkpoint C

Portable link lifecycle, timeouts and USB-only live-settings bench integration added. The native SPP event-copy boundary is compiled in the lab environment but not registered. Phone pairing, encryption evidence, event generation assignment and actual SPP service remain gates. No new release or Android app.

## Optional AGC (owner decision, supersedes earlier exclusion)

Manual gain remains default. Add optional per-mode AGC after real microphone bring-up and validation; default OFF, bypass entirely when off, never enable after migration. Bound automatic gain within manual ceiling; use slow release, noise floor protection and conservative attack; preserve pre-gain physiology and raw recordings. Exclude test tones and notifications from detector. Compare against annotated acoustic samples, noise and contact loss; measure CPU, RAM, latency, and available flash. Expose enable, effective gain and supported parameters through the shared backend once implemented. Do not advertise unsupported fields yet. Evaluate WebRTC APM and SpeexDSP before selecting an algorithm.

## Current checkpoint D

Experimental one-shot native SPP service and USB-confirmed numeric pairing now integrated into a dedicated bench environment, with existing 41-field endpoint. Host policy and mock adapter tests passed. GitHub manual workflow generates separately labeled manifest-checked firmware artifacts for local flasher loading. Actual target compile, negotiated security, phone/earbud concurrency, disconnect/sleep regression, stable reconnect, local phone approval UX and production transport remain gates before v0.1.7 release. Do not use with patient audio. No Android app.

## Checkpoint E update

- v0.1.7 companion: D live SPP source remains experimental; target build, authenticated Bluetooth session and concurrency validation are outstanding.
- v0.2.0 microphone: begin in parallel using independent `tdisplay_mic_lab` (E). Portable block stage and host synthetic-tone tests complete; actual I2S and audio hardware validation pending.
- v0.2.x: recording fan-out, sample indexing and rate negotiation/resampling after acquisition and SPP validation. No Android app until authorized.
- v0.8.0+: optional AGC OFF by default; no automatic gain in current implementation. Dual O-ring housing unchanged.

### Checkpoint F — recording infrastructure (parallel to unvalidated D/E)

- Implemented raw PCM bounded capture fan-out and USB bench framing; PC-side WAV + integrity report. 44.1 kHz capture retained, 24 kHz phone format remains a proposal.
- Do not promote normal firmware until target build and off-ear hardware gates pass. SPP authentication and two-device concurrency remain prerequisites for wireless recording. No Android app development. Optional AGC remains OFF by default.

## Checkpoint G — microphone sleep and spectral visualization

- Clock-stop sleep adopted as default hardware approach; no GPIO VDD change. RTC clock hold and 100 ms PCM startup discard implemented in all build variants; actual standby draw and wake timing pending. GPIO25 DATA retained.
- v0.3.0 advanced independently: raw Hann FFT waterfall in `tdisplay_spectrum_lab`, portable tests pass; target performance and hardware validity pending. Signal-quality/contact classification and physiological algorithms not implemented.
- v0.1.7 and v0.2.x remain gated on independent target and hardware verification before concurrent SPP recording. Android app deferred. Optional AGC OFF by default when later implemented.
- [Current build and acceptance guide](CHECKPOINT-G.md). No production release.

## Checkpoint H — owner feedback on listening controls

Owner reports substantially louder volume and audible cutoff artifacts during held volume adjustments. Source review identified the hard PCM gate during downward AVRCP requests. Replace with temporary ramped attenuation during confirmed native sessions, retaining initial silent negotiation, zero/mute and output ceiling. Tap volume +/-5%; hold 500 ms changes mode once; unchanged two-button/menu behavior. Host tests pass; target compile and off-ear A/B listening validation still needed. No other roadmap features advanced.

## Checkpoint I — owner feedback

Owner reports louder playback and reduced, quieter but occasional pops after H. I adds popup preference, explicit startup mute reset and all-boot release guard, and AVRCP edit batching. Retest off-ear at modest volume with the same earbuds and compare Native versus Software. Pending target compilation and acoustic validation; the remaining roadmap is unchanged.
