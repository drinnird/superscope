# Superscope v0.1.9 — efficiency and architecture audit

Current instructions: [RELEASE-v0.1.9.md](RELEASE-v0.1.9.md). See [CODE-AUDIT.md](CODE-AUDIT.md) for the changes, verification, and remaining risks. Automatic normal releases on main and existing Windows flasher v1.2 compatibility are mandatory; release organization is the repository owner's responsibility. The 42 settings, existing controls, default unmuted startup, volume popup, native AVRCP and optional future AGC remain unchanged. No Android app. Research prototype, not clinically validated.

## Historical documentation

> **Current checkpoint I:** See [CHECKPOINT-I.md](CHECKPOINT-I.md). Optional persistent volume popup, explicit unmuted startup, boot button release guard and coalesced native volume commands. Schema 4 (42 settings). Earlier checkpoint/release instructions below are historical; use the bench workflow only.

> **Checkpoint F (current development):** See [CHECKPOINT-F.md](CHECKPOINT-F.md) for the raw PCM recording bench. New `tdisplay_record_lab` target only; no Android app or live SPP recording. Existing release and earlier checkpoint descriptions are historical. Target and hardware verification pending.

# Superscope reference-first engineering plan

## Scope and standing requirements
Use Eko as a commercial usability and clinical workflow benchmark; use established, documented open-source implementations for engineering. Do not assume Eko's proprietary algorithms are publicly available or reproduce unsupported performance claims. Superscope is an unvalidated research prototype. No ECG, optional AGC disabled by default (future), no required smartphone for normal listening, Wi-Fi initialized with radio off, BLE disabled, recordings stored only on the future Android phone. Android app development remains deferred. Preserve the original ESP32 T-Display, existing power management and Windows flasher. Keep all settings behind one validated device-authoritative API.

## Reference register and planned adoption
| Feature | Reference | Adopt / evaluate | Constraint and test gate |
|---|---|---|---|
| Product workflow | Eko CORE 500 [1,2] | Fast mode changes, clear status, simple volume controls, recording workflow, quiet handling, robust sleep | Eko routes wireless playback via phone; retain our direct A2DP. No ECG or proprietary AI assumptions. |
| Native volume | BlueALSA, ESP32-A2DP, ESP-IDF AVRCP [3,4,5] | Native sink volume with software fallback, confirmation and notifications | v0.1.6 baseline; verify off-ear playback and reconnection before changing digital ceiling. |
| Remote management | Zephyr MCUmgr [6] | Transport-independent request handlers, bounded messages, explicit error codes, capability discovery | Use existing SS framing/JSON, not Zephyr OS or its shell/file commands; do not expose arbitrary NVS writes. |
| Phone link | ESP-IDF 4.4.7 SPP, Android RFCOMM [7,8] | Native SPP server, asynchronous callbacks, flow control, secure socket | Single explicitly approved bonded phone, authentication and encryption verified, no universal auto-accept; separate from earbud peer; link coexistence benchmark. |
| Audio capture | ESP-IDF I2S, ESP-ADF [9,10] | DMA acquisition, modular stages, bounded buffers and explicit overrun handling | Preserve exact SDK, I2S0 PDM, verify actual clock/sample rate, anti-aliasing, no blocking A2DP callback. Do not import full ADF without measured benefit. |
| Recording | GStreamer appsink [11] | Independent stream consumers, bounded queue, explicit end-of-stream, frame/sample counters | Recording cannot block playback or silently drop samples; test synthetic known audio first. 24 kHz PCM16 mono target, 384 kb/s payload. No file writes on ESP32. |
| DSP | ESP-DSP [12] | Biquads, FFT, optimized operations and benchmark methods | Pin compatible release only after license, API and flash/RAM review; verify frequency response, clipping, latency and CPU budget. |
| Acoustics/contact | Existing disposable hospital chestpiece; GCY [14] for signal tests | Dual O-ring captured stem socket in split housing; short sealed path to top-port microphone. Compare sealed/unsealed coupling on bench. | OMES [13] rejected as a mechanical architecture: unnecessarily complex for the replaceable chestpiece. Single mic cannot prove contact; report signal quality only. |
| Cardiac | Springer HSMM; CirCor [15,16] | Compare baseline envelope/cycle estimator to published segmentation; subject-separated evaluation | Offline reference first, no clinical HR or murmur claims until validated. Dataset access/redistribution terms apply. |
| Pulmonary | ICBHI 2017 [17] | Annotated breathing-cycle, wheeze/crackle evaluation | Dataset domain shift; report missed cycles, uncertain estimates; no clinical diagnosis. |
| Bowel/vascular | Dedicated literature review required | Event timelines and relative signal levels first | No validated algorithm selected; do not infer disease from sound counts. |
| Noise reduction | SpeexDSP and RNNoise [18,19] | Evaluate noise estimation/resampling methods and optional suppression | Speech-oriented models can suppress genuine body sounds; optional AGC default OFF, default bypass, preserve raw recordings; not blind adoption. |
| Power | ESP-IDF deep sleep (existing implementation) [20] | RTC wake, bounded shutdown, measured current | Test both buttons, GPIO0 strap, no unexpected pairing loss; phone link must close before sleep. |

## Before every major feature
1. Identify at least one commercial workflow reference when relevant and one established engineering project or primary SDK example. For clinical metrics also identify research evidence/datasets. If no mature match exists, explicitly state that.
2. Record versions, license and source location, the exact behavior to adopt, what not to copy, compatibility with ESP-IDF 4.4.7 and original ESP32, RAM/flash/CPU budget, privacy and failure modes. Prefer pinned upstream dependencies when justified; avoid wholesale framework changes or license-incompatible code. No external source code imported in this checkpoint.
3. Design interface and acceptance tests before changing firmware. Verify behavior in portable tests, exact-target CI build, then real hardware. Maintain rollback baseline and preserve known-good flasher, earbud link, power and settings. Never label simulated data as measured physiology.
4. Document measured results and blockers in release notes, including actual source versus proposed future functionality. A feature cannot be advertised as supported before implementation; do not mark tests passed without running them.

## Mechanical decision (owner-approved concept)
Use the unmodified disposable chestpiece after removing its earpiece tubing. Two O-rings are captured in grooves in the separated housing halves and retain/seal the metal male stem. No custom diaphragm, PCB, external tubing or OMES mechanism. Seal the acoustic path, not the entire electronics enclosure. The mic-port interface and split seam must also be sealed. Dimensions, O-ring squeeze, stem stop and retention must be measured/tested; see the handoff mechanical plan.

## v0.1.7 staged implementation
A. Portable protocol: bounded parser, transport-independent dispatcher, typed state and schema pages, session/revision checks, explicit unsupported actions. Tested in this checkpoint. No SPP initialization or hardware changes. B. Portable framed session pump is implemented in checkpoint B (single outstanding write, congestion, generation gate, bounded RX, state updates). Integrate authenticated/encrypted SPP using SDK callbacks and queues; local opt-in/phone approval, revocation, separate phone/earbud identities, no automatic bonding deletion. Handle disconnect, stale handles and congestion; prioritize A2DP. Confirm actual security capabilities with SDK and peer; fail closed if not established. C. Connect dispatcher to main-task applyCompanionSettings adapter; authorization from transport is mandatory, boot token is not authentication. Add live state notifications and read-only diagnostics, action catalog with confirmation gates, tests for every supported setting. D. Hardware tests of both links, power cycle, sleep, pairing persistence and recovery, low memory, malformed/flooded commands, and user controls. Release only after target CI; do not ship this checkpoint as v0.1.7 firmware.

## Sources (reviewed Dec 29, 2026)
1. https://www.ekohealth.com/products/core-500-digital-stethoscope
2. https://support.ekohealth.com/hc/en-us/articles/16698084427547-CORE-500-FAQ
3. https://github.com/arkq/bluez-alsa (prior volume review)
4. https://github.com/pschatzmann/ESP32-A2DP (prior volume review)
5. https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/bluetooth/esp_avrc.html (prior volume review)
6. https://docs.zephyrproject.org/latest/services/device_mgmt/mcumgr.html
7. https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/bluetooth/esp_spp.html
8. https://developer.android.com/develop/connectivity/bluetooth/connect-bluetooth-devices
9. https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/peripherals/i2s.html
10. https://github.com/espressif/esp-adf
11. https://gstreamer.freedesktop.org/documentation/app/appsink.html
12. https://docs.espressif.com/projects/esp-dsp/en/latest/esp32/index.html
13. Schatz et al., OMES, Applied Sciences (2025), https://doi.org/10.3390/app152111569
14. https://github.com/GCY/Digital-Stethoscope-for-Heart-and-Lung-sounds
15. Springer, PhysioNet HSMM, https://physionet.org/content/hss/1.0/
16. Oliveira et al., CirCor, https://physionet.org/content/circor-heart-sound/1.0.3/
17. https://bhichallenge.med.auth.gr/
18. https://www.speex.org/docs/manual/speex-manual/node7.html
19. https://github.com/xiph/rnnoise
20. https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/system/sleep_modes.html (prior power review)

### AGC research gate
Evaluate WebRTC Audio Processing and SpeexDSP as engineering references, not clinical algorithms. Require raw/processed comparisons, stability during quiet/contact loss, fixed pre-gain analysis and no automatic gain in default configuration.

### Checkpoint D: native SPP bench integration

- ESP-IDF v4.4.7 SPP API: https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/bluetooth/esp_spp.html — asynchronous init/start/open/deinit and write completion/congestion. Explicitly verify combined service security flags on target; no independent encryption claim.
- ESP-IDF v4.4.7 official acceptor: https://github.com/espressif/esp-idf/blob/v4.4.7/examples/bluetooth/bluedroid/classic_bt/bt_spp_acceptor/main/main.c — server lifecycle and display/yes-no IO capability; do not copy unconditional numeric approval or example PIN behavior.
- GAP API: https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/bluetooth/esp_gap_bt.html — explicit confirmation, authentication events, scan policy and bond checks.

Adopted lifecycle and queue separation; original bench authorization policy is one-shot by design. Future work must validate actual security and concurrent links before shipping.

## Checkpoint E acquisition reference decision

Use the pinned [ESP-IDF 4.4.7 I2S reference](https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/peripherals/i2s.html) for hardware PDM conversion and DMA loss event diagnostics; [Soldered hardware pinout](https://docs.soldered.com/SPK0641HT-microphone/hardware/) for SEL LOW/right; [ESP-ADF audio pipeline](https://documentation.espressif.com/projects/esp-adf/en/latest/api-reference/framework/audio_pipeline.html) for modular stages and bounded buffers. Avoid a full framework migration; new processing code is original and uses existing Biquad/limiter. Synthetic bench tests are not clinical validation. See CHECKPOINT-E.md.

### Checkpoint F references and decision

- [GStreamer tee](https://gstreamer.freedesktop.org/documentation/coreelements/tee.html) / [queue](https://gstreamer.freedesktop.org/documentation/coreelements/queue.html): isolated branches; drop-newest recorder queue when full; preserve sample indices and report loss.
- [Pinned Arduino UART HAL](https://github.com/espressif/arduino-esp32/blob/2.0.17/cores/esp32/esp32-hal-uart.c), [HardwareSerial](https://github.com/espressif/arduino-esp32/blob/2.0.17/cores/esp32/HardwareSerial.cpp) and [ESP-IDF 4.4.7 UART](https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/peripherals/uart.html): use buffered UART in the independent PC bench; capacity query is only a hint, actual timing must be measured. Do not reuse UART assumptions for SPP.
- Implementation is original, no new embedded library dependencies; compare queue losses, playback stability and sample integrity before integrating recording into the live SPP service.


## Checkpoint G references

See [CHECKPOINT-G.md](CHECKPOINT-G.md) for Syntiant datasheet, Soldered pinout, ESP-IDF RTC pad hold and ESP-DSP FFT example. Adopt clock-stop sleep (no power wire change); reference-inspired original fixed-size FFT, benchmark before adopting optimized dependencies. No upstream code copied.

## Checkpoint H — AVRCP transition review

Reviewed ESP-IDF 4.4.7 AVRCP API (https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/bluetooth/esp_avrc.html) and BlueALSA native/soft volume architecture (https://github.com/arkq/bluez-alsa/blob/master/doc/bluealsad.8.rst). Keep serialized absolute-volume commands and capability/ACK gates; steady native mode uses unity PCM scaling. Temporary ramped attenuation during nonzero downward changes is Superscope-specific engineering policy, not a borrowed algorithm or calibrated receiver volume model. A peer may itself generate transients or mute during changes; test hardware before declaring resolution.

## Checkpoint I — coalescing

Retain the pinned [Espressif AVRCP API](https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/bluetooth/esp_avrc.html), one outstanding command, and the separate requested/confirmed state. The 120/350/180 ms scheduling constants are original engineering choices, not Bluetooth requirements or a clinically validated setting. No external source imported. Sink-side transients require hardware comparison.


## v0.2.0 acoustic analysis
See RELEASE-v0.2.0.md for reviewed sources, original DSP design choices, limitations and validation gates. No GPL code copied; no dataset claims from synthetic tests.


## v0.2.1 — portable annotation replay

CirCor heart sound dataset: https://physionet.org/content/circor-heart-sound/1.0.3/ ; ICBHI cycle annotations: https://bhichallenge.med.auth.gr/ . The host-only replay uses the exact firmware extractor and engine, with explicit mono WAV conversion and annotation-based coverage/error scoring. Only synthetic annotation interoperability is verified. Actual dataset downloads unavailable; no clinical performance claim. Archive replay utilities separately after DSP source completion per owner instruction.

### v0.2.2 respiratory acoustic candidates
- Reichert et al., *Analysis of Respiratory Sounds: State of the Art* (2008), https://pmc.ncbi.nlm.nih.gov/articles/PMC2990233/ : continuous periodic sounds and brief discontinuous sounds; use temporal persistence and spectral/periodicity features together, not energy alone.
- Pramono et al., *Automatic adventitious respiratory sound analysis: A systematic review* (2017), https://doi.org/10.1371/journal.pone.0177926 : diverse feature extraction and classification methods, variable definitions and validation requirements.
- Implementation is a compact original heuristic, not a reproduction of a validated classifier. No external dependency. Tone correlation uses decimated band-limited samples; transient detection uses within-frame energy concentration. Neither identifies pathology, and the fixed thresholds must be validated using ICBHI and actual device recordings.

### v0.2.3 phase and visualization references
- Springer DB, Tarassenko L, Clifford GD. Logistic Regression-HSMM-based Heart Sound Segmentation. IEEE TBME 2016; PhysioNet software reference https://physionet.org/content/hss/1.0/ . Duration constraints and four ordered states informed original conservative folded-template implementation; GPL MATLAB code not incorporated. Not a trained HSMM, not a validated classifier.
- Espressif ESP-DSP FFT example https://github.com/espressif/esp-dsp/blob/master/examples/fft/README.md : windowing, bounded transforms and measuring execution time. Retain existing portable Hann FFT rather than add a dependency; target measurement pending.
- ICBHI 2017 respiratory dataset https://bhichallenge.med.auth.gr/ICBHI_2017_Challenge : respiratory cycle annotations support future rate/event validation; airflow direction requires additional independent phase labels. Do not derive inspiratory/expiratory identity solely from amplitude.
