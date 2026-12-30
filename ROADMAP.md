# Superscope development roadmap

Version numbers are proposed milestones, not delivery dates. Advance only after each gate passes on the actual original LilyGO T-Display ESP32 and earbuds. This is a bench/research prototype; none of the readings or classifiers is validated for clinical care. No ECG is planned. Wi-Fi remains initialized but stopped, with no provisioning until explicitly implemented and enabled in a future release.

| Milestone | Scope | Acceptance gate |
|---|---|---|
| 0.1.1 - UI and connectivity repair | Classic-only controller configuration, stage-specific errors, first-boot discovery, confirmed pairing, reconnect, original low-level connection/test chime, white gain display and one-second overlay, buffered LCD regions, Wi-Fi initialized in NULL mode and stopped, verified erase and erase & flash in Windows flasher 1.1 | GitHub Actions builds both jobs, verified erase completes once, device boots, discovers intended earbuds, streams chime, reconnects, no visible header flicker, both buttons work, diagnostics show Wi-Fi stopped and microphone disabled |
| 0.2.0 - microphone and acoustics | SPK0641HT4H-1 PDM bring-up, validate channel, capture rate, noise and clipping, stable mono-to-stereo A2DP, filter and gain response, latency and buffering tests, live waveform, mechanical chamber and seal tests | Known electrical/acoustic inputs captured correctly at 20 Hz to 8 kHz where hardware permits, no unexplained gaps or clipping, test fixture and earbuds characterized, acoustic output levels measured |
| 0.3.0 - real visualization | FFT waterfall, calibrated relative dBFS, pre-gain signal-quality flags, real waveform and configurable display windows, distinguish demo from live | FFT peaks and transient behavior verified against known signals and respiratory recordings; measurements suppressed on invalid input; acceptable memory/CPU headroom while streaming |
| 0.4.0 - cardiac analysis | Acoustic rate estimate, interval trend, PCG envelope, experimental S1/S2 segmentation and systole/diastole markers | Rate errors, missed/double beats and uncertainty evaluated against annotated recordings and simulator; no displayed rate when signal unreliable |
| 0.5.0 - pulmonary analysis | Breath cycle envelope, experimental respiratory rate, relative intensity comparison between matched sites, tonal/transient visualization for wheezes and crackles; preserve stridor, grunting and low-frequency content | Annotated recordings and matched-site bench tests; no automated diagnosis of diminished/absent sounds or airway obstruction; no noise suppression that erases important transients |
| 0.6.0 - bowel and vascular analysis | Observation timer, candidate acoustic event count, quadrant labels, activity timeline; vascular envelope, pulsatile acoustic rate and spectral display | Evaluate event counting vs noise and movement; no labels of bowel motility, stenosis or blood flow velocity |
| 0.7.0 - portable device reliability | Battery voltage and calibrated battery estimate, low-battery behavior, display dimming, safe sleep/wake, reconnect stress tests, memory/CPU/latency optimization; mechanical integration and cleaning considerations | Extended streaming tests, predictable restart behavior, electrical/acoustic bench safety checks |
| 0.8.0+ - optional research features | Local export/recording with consent and clear indication, optional conservative noise reduction, candidate murmur/wheeze/crackle recognition with independent held-out datasets; optional Wi-Fi provisioning only on explicit opt-in | Quantify false positives/negatives, compare raw vs processed sound, test privacy and security; no patient use or diagnostic claims without appropriate validation |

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

Continuous session-only stereo test loop through all mode screens and menus. Validate audible gain changes, mute/unmute, uninterrupted audio across menu navigation, per-mode gain memory, and automatic stop on disconnect. Keep microphone disabled and Wi-Fi initialized but off. Next milestone remains v0.2.0 live microphone audio. Flasher remains v1.2.

### v0.1.4 power and reconnect milestone

Source includes configurable idle timer, ten-second mixed warning, consumed cancel/wake gesture, graceful shutdown, deep sleep and expanded Bluetooth diagnostics/retry. Acceptance: capture clean cold boot and reconnection logs; confirm no accidental pairing, repeat reconnect over power cycles and sleep; test 1- and 10-minute timeout, cancellation in every menu and held buttons, six warning beeps over test melody, wake using each physical button, and battery standby draw. No claims of actual reconnection speed or standby current until measured. Next gate remains v0.2.0 live microphone acquisition.
