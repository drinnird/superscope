> **Current source v0.2.15:** [Release notes](RELEASE-v0.2.15.md) and [physical MEMS bench checklist](MEMS-BENCH.md). Startup reconnect and media readiness are event-driven; connection/reconnect chimes wait for 850 ms of settled playback readiness. Session-only reconnect pause retained. Windows flasher v1.3 unchanged.

# Superscope v0.2.1 — acoustic analysis expansion

Current instructions: [RELEASE-v0.2.1.md](RELEASE-v0.2.1.md). Adds vascular periodicity, unlabeled cardiac peak spacings, rolling bowel candidate counts and offline annotated WAV replay. Automatic GitHub releases and Windows flasher retained. Synthetic tests and their CI steps stay until pre-MEMS DSP implementation is complete, then archive them outside the lean firmware tree; retain runtime safety and integrity checks. Physical MEMS and real dataset validation pending. Earlier release/checkpoint instructions below are historical.

# Superscope v0.2.0 — initial live acoustic analysis

Current instructions: [RELEASE-v0.2.0.md](RELEASE-v0.2.0.md). Standard firmware now includes cardiac/respiratory periodicity estimates and bowel candidate counts from raw microphone PCM, with fixed analysis bands and bounded features. Synthetic testing only; no clinical validation. Automatic main-branch releases and the existing flasher remain unchanged. The mic remains OFF by default.

# Superscope v0.1.9 — efficiency and architecture audit

Current instructions: [RELEASE-v0.2.15.md](RELEASE-v0.2.15.md). See [CODE-AUDIT.md](CODE-AUDIT.md) for the changes, verification, and remaining risks. Automatic normal releases on main and Windows flasher v1.2 package compatibility are mandatory (v1.3 recommended); release organization is the repository owner's responsibility. The 42 settings, existing controls, default unmuted startup, volume popup, native AVRCP and optional future AGC remain unchanged. No Android app. Research prototype, not clinically validated.

## Historical documentation

> **Current checkpoint I:** See [CHECKPOINT-I.md](CHECKPOINT-I.md). Optional persistent volume popup, explicit unmuted startup, boot button release guard and coalesced native volume commands. Schema 4 (42 settings). Earlier checkpoint/release instructions below are historical; use the bench workflow only.

> **Current checkpoint H:** See [CHECKPOINT-H.md](CHECKPOINT-H.md) for revised controls and smooth AVRCP transitions. Earlier instructions are historical where they conflict. Build using the experimental GitHub Actions workflow, not the historical release workflow.

> **Checkpoint F (current development):** See [CHECKPOINT-F.md](CHECKPOINT-F.md) for the raw PCM recording bench. New `tdisplay_record_lab` target only; no Android app or live SPP recording. Existing release and earlier checkpoint descriptions are historical. Target and hardware verification pending.

> **Checkpoint D status:** [CHECKPOINT-D.md](CHECKPOINT-D.md) is the current development guide. Historical release and Checkpoint C descriptions below are retained for context. Experimental live SPP source is now wired in the separate `tdisplay_spp_lab` environment; not compiled or hardware verified. No Android app.

> Development checkpoint C: see [CHECKPOINT-C.md](CHECKPOINT-C.md) for current status. The release documentation below describes v0.1.6 unless otherwise noted. Optional AGC is now planned (OFF by default), not implemented.

# ESP-Stethoscope v0.1.1 — T-Display bench/menu test

**Target:** original LilyGO TTGO T-Display ESP32 (ESP32-D0WDQ6, ST7789 135 x 240, 4 MB flash, no PSRAM). NOT T-Display-S3, T-QT, ESP32-C3 or ESP32-S3. Bluetooth Classic A2DP source is required.

**Status:** source project, not a precompiled binary. Host-side gesture/DSP smoke tests pass. The full ESP32 toolchain and library downloads were unavailable in the authoring environment, so this project has NOT been compiled, flashed, or tested on hardware. It is a bench prototype, not a validated medical device. Do not use for patient assessment or clinical decisions.

## Quick start (VS Code + PlatformIO)

1. Extract the ZIP. Install [VS Code](https://code.visualstudio.com/) and its **PlatformIO IDE** extension. Open the extracted `ESP-Stethoscope` folder (the folder containing `platformio.ini`).
2. Connect the original T-Display over USB-C using a data cable. No microphone or battery is required for this first test.
3. In PlatformIO choose **Build** (check mark). It downloads the pinned dependencies on first build. The environment is `tdisplay`. No manual TFT_eSPI `User_Setup.h` changes are needed.
4. Choose **Upload** (right arrow). If no port is detected, check the board's USB-serial driver and cable. If upload fails at 460800 baud, change `upload_speed = 115200` in `platformio.ini` and retry. If automatic bootloader entry fails, hold GPIO0 only while initiating bootloader/reset, then release. Do not hold it during normal power-up.
5. Open Serial Monitor at 115200 baud for boot status and troubleshooting. After upload, reset normally if necessary.

Command line equivalent, from the project folder (PlatformIO installed):

```sh
pio run -e tdisplay
pio run -e tdisplay -t upload
pio device monitor -b 115200
```

This project uses PlatformIO espressif32 6.9.0 (Arduino ESP32 2.0.17 / ESP-IDF 4.4.7), TFT_eSPI 2.5.43 and the framework's native Classic Bluetooth, Preferences/NVS, FreeRTOS and I2S/PDM drivers. No separate A2DP or PDM Arduino library needed. The huge_app partition is selected for Bluetooth application size; it does not offer dual-slot OTA. USB only, Wi-Fi initialized in NULL mode and stopped (never started). Do not substitute an ESP32-S3 board or Arduino core 3.x without porting the legacy APIs. An internet connection is needed on the **computer** for the first dependency download, not on the stethoscope.

## First boot and controls

- Default: Bluetooth ON, BLE disabled, Wi-Fi initialized in NULL mode and stopped (never started), mic OFF, demo screen ON, cardiac mode, +20 dB manual gain, 20% listening volume, 70% brightness. First unpaired startup automatically starts a Classic Bluetooth inquiry.
- Put earbuds into pairing mode (disconnect them from a phone if necessary). Open Settings > Bluetooth > Pair new device, then select Start discovery. First-boot automatic discovery still opens the scan list. The list initially shows `Stop discovery`; discovered devices are appended. Select Back or hold DOWN to return. Use DOWN taps to move to your earbuds, hold UP to select, then move to `Connect selected` and hold UP to confirm. No automatic selection of unknown devices. The connection screen distinguishes switching, stopping discovery, connecting, failure, A2DP connected and audio streaming. Select Done - listen when connected. A successful connection is saved; later boots attempt reconnection. When mic is OFF, A2DP sends **silence except for the original low-level connection/test chime or explicitly enabled audio test loop**; demo data is screen-only. Earbud pairing/security compatibility varies; BLE Audio-only earbuds are not supported.
- If your device does not appear, in Bluetooth > Bluetooth settings change `Device filter` to `All`, then scan again. Class-of-device is a discovery hint, not a guarantee of A2DP support. Duplicate names can occur; device addresses are used internally. Superscope remembers up to ten named devices and imports existing Classic bonds by address when a name is unavailable. Last successful A2DP connection remains the normal automatic reconnect target. Disconnect pauses reconnect for this operating session until an explicit successful connection or restart/wake. Connect to existing opens the saved list directly without scanning. Forget device opens a separate selection and confirmation. Starting discovery or connecting to another saved device disconnects the active peer first; merely opening the preparation/list page does not.
- Hold both buttons for 1.5 seconds to leave pairing/settings and return to the listening screen. If you want to test without earbuds, use this immediately. Holding both at the listening screen opens settings. In settings, hold DOWN to go back.
- With the intended screen facing you, USB-C at the right, UP is provisionally GPIO35 and DOWN GPIO0. The actual rotation and mapping must be verified on your board. Settings > Display & controls > Rotate 180 deg flips screen and button direction together; Reverse buttons swaps controls independently. If you cannot navigate because the assumed orientation is reversed, use the physical GPIO35 button as UP until you change settings.

| Gesture | Listening screen | Menus |
|---|---|---|
| Tap UP | +5% listening volume | Move up |
| Tap DOWN | -5% listening volume | Move down |
| Hold UP | Next mode (wrap), once | Select/confirm once |
| Hold DOWN | Previous mode (wrap), once | Back once |
| Tap both | Mute/unmute | Back |
| Hold both 1.5 s | Settings | Exit to listening |

Hold threshold 500 ms; debounce 30 ms; chord window 120 ms. A long press changes mode once and does not also change volume. Volume popup stays for one second after each short click; volume text is white. Manual gain is configured per mode in Audio settings and retained across startup/reconnection; the output ramps from zero. The 24 dB default gain ceiling and -12 dBFS fixed peak limit are engineering test settings, **not** a calibrated acoustic exposure limit.

## Menu coverage

- Bluetooth: Pair new device (prepare, scan, select, confirm, connection status); Connect to existing (select saved device, connection status); Disconnect; Forget device (select, confirm); Bluetooth settings (radio power with restart, auto reconnect, first-boot scan, scan duration, device filter, retry limit, connection/reconnect chime, test melody, audio test loop). Explicit cancel/back stops pending wizard work; completed links are retained. Unexpected loss uses the existing adaptive retry delays. Unknown-device pairing requires explicit selection and confirmation.
- Audio: mic toggle (confirmed restart; default OFF), mode filter/wideband override, gain profile, manual gain up/down, gain ceiling, listening volume, independent notification level, mute, fixed output limit. Noise reduction intentionally OFF and not implemented.
- Mode filters: select mode, change high/low cutoffs, restore defaults. Changes affect real audio path when mic is enabled. Default Hz bands: cardiac 20–800, pulmonary 50–4000, bowel 20–2000, vascular 20–1500, wideband 20–8000.
- Display & controls: brightness, 180 degree rotation, reverse buttons, demo screen toggle.
- Diagnostics: actual BT status and stage errors, Wi-Fi init and radio status, mic driver status/error, configured PCM sample rate (not measured negotiated rate), input level, raw clip count, audio underruns/overruns, event drops, free heap, uptime.
- System: firmware version, Wi-Fi init/off status and BLE off, restart, confirmed factory reset (settings and bonds). Settings persist in NVS; changes saved after 1.5 s inactivity. No patient audio is recorded.

## What's real vs demo?

| Feature | V0.1 status |
|---|---|
| Display and gestures | Implemented; board test pending |
| Classic BT discovery, selected pairing, A2DP source, reconnect | Implemented using native API; actual earbud compatibility pending |
| PDM I2S0 driver, PCM capture, mode filtering, gain ramp, limiter, stereo output | Implemented, disabled by default; hardware/audio testing pending |
| Demo PCG, pulmonary/vascular spectrogram, bowel waveform, wideband waveform | Synthetic screen illustrations, clearly labeled DEMO DATA, never sent to earbuds |
| Live waveform | Pre-gain PCM peak trace when mic enabled; no clinical measurement |
| Real heart/respiratory rate, S1/S2, event counts, bruits, crackles, murmurs, bilateral comparison, live FFT | **Not implemented**; placeholders show `--` outside demo |
| Battery gauge, power/sleep settings, audio-delay compensation, multi-device saved list | Not implemented in this first menu-test version |

## After the SPK0641HT4H-1 breakout arrives

With power disconnected, solder short wires:

| Soldered breakout | Original T-Display |
|---|---|
| 3V3 | 3.3 V |
| GND | GND |
| CLK | GPIO26 |
| DATA | GPIO25 |
| SEL | GND |

Soldered's pinout describes SEL low as right channel, which is selected in the driver. If the installed board revision/datasheet differs or samples are absent, verify clock/slot/channel selection before changing the wiring. The ESP32 legacy I2S PDM input uses the WS pin for PDM clock, I2S0, 44.1 kHz PCM, 64x PDM decimation (~2.8224 MHz clock). This is a proposed interface requiring oscilloscope/audio verification. Do not enable the driver on a floating DATA pin.

With the microphone connected, Settings > Audio > Microphone > Enable & reboot. This turns demo display off and starts acquisition on reboot. You can also change `MIC_ENABLED_DEFAULT=0` to `1` in platformio.ini for a fresh NVS configuration, but existing saved preferences override that default. No extra mic library is necessary. The code limits digital peaks but actual earbud output SPL depends on the earbuds; start at the lowest earbud volume on a test fixture, not a patient. Do not use a USB-powered prototype on a person. Check input level and wave trace before attempting listening. Do not infer disease or absence of disease from any prototype reading.

## First test checklist

- [ ] Original board boots and shows discovery list with Wi-Fi off.
- [ ] UP/DOWN directions match physical enclosure orientation; adjust rotation/reverse if needed.
- [ ] Hold both to exit discovery; hold each button to cycle through all five modes in both directions.
- [ ] Tap each button: listening volume changes by 5%; hold changes mode once without a volume change on release.
- [ ] Hold both: settings; navigate, select, back, and exit.
- [ ] Change brightness/filter, wait 2 seconds, restart; confirm settings persisted.
- [ ] Put earbuds into pairing mode; scan, confirm selected device, check BT AUDIO status (quiet test chime, then silence).
- [ ] Disconnect/reconnect, forget and rescan, and verify pairing on next restart.
- [ ] Check diagnostics: mic disabled, no input data, no unexpected resets.
- [ ] Turn BT off in settings and verify after restart; turn it back on.
- [ ] If any screen or build issues occur, capture the complete PlatformIO error/serial log and the physical board orientation.

## Host smoke test

```sh
g++ -std=c++11 -Wall -Wextra -pedantic -Iinclude tests/logic_test.cpp -o logic_test
./logic_test
```

This checks gesture sequencing, repeat timing, debounce, wraparound, biquad sanity, digital output clipping, overlay timing and chime sample bounds only. It is not an ESP32 compile or a hardware test.

## Reference documentation

- LilyGO board/pin mapping: https://github.com/Xinyuan-LilyGO/TTGO-T-Display and https://wiki.lilygo.cc/products/t-display-series/t-display/
- TFT_eSPI setup 25: https://github.com/Bodmer/TFT_eSPI/blob/master/User_Setups/Setup25_TTGO_T_Display.h
- ESP-IDF v4.4 A2DP: https://docs.espressif.com/projects/esp-idf/en/release-v4.4/esp32/api-reference/bluetooth/esp_a2dp.html
- ESP-IDF v4.4 I2S: https://docs.espressif.com/projects/esp-idf/en/v4.4.3/esp32/api-reference/peripherals/i2s.html
- Soldered pinout: https://docs.soldered.com/SPK0641HT-microphone/hardware/

## v0.1.3 continuous audio test

The Audio test loop toggle appears in both Audio and Bluetooth settings and requires a running unmuted A2DP stream. It is session-only and not persisted. The A2DP callback generates the existing original four-note melody on a 900 ms loop at 44.1 kHz; its source peak is 256 PCM before gain. Both channels receive identical samples. The gain target follows cfgGain (current mode), with sample-by-sample smoothing, and limitedPCM enforces the existing digital peak ceiling. Mode filters are bypassed intentionally. Live microphone audio is discarded while testing and stale buffered samples are drained. Disconnect, loss of active streaming, or restart stops the loop. Mute pauses sound; unmute resumes the loop. The connection chime remains one-shot and fixed gain. The display indicates BT TEST / TEST ON / TEST MUTE. Host tests cover loop wrapping, gain ratio, maximum sample magnitude and startup smoothing. Hardware playback, stereo audibility and Bluetooth continuity still require testing.

## v0.1.4 power and reconnect

See README v0.1.4 for behavior and test procedure. IdlePower and warningNote/mixWarning in include/logic.h are independently host tested. The A2DP callback wraps the previous PCM source with a warning overlay. The loop owns state, persistence and shutdown; stack callbacks enqueue events. Wake GPIO35 EXT0 + GPIO0 single-pin EXT1 ALL_LOW requires board verification. The Wi-Fi driver remains initialized in NULL mode while awake; deep sleep powers down the radios. No clinical measurement implementation added.

## v0.1.5 audio and control backend

See README current release section for revised test loop and controls (supersedes v0.1.3 gain-test behavior). `AudioTestLoop` uses fixed +30 dB reference gain only; microphone manual gain is a distinct path. `ListeningLevel` smooths digital attenuation in the A2DP callback, identical L/R. Connection chime and warning beeps use independent notification scale; mute suppresses both. Raw analysis remains pre-gain. Limiting occurs before volume in the mic path and after notification mixing. No calibrated acoustic SPL protection. `LIM` indicates limiting in the last second, not diagnosis. Local live settings use the same validated main-task apply adapter intended for SPP. All 39 schema descriptors checked in CI; action/confirmation-only handlers remain local. See BACKEND-CONTRACT.md for future wire protocol; not a live Android API.


## v0.1.6 AVRCP control

`native_volume.h` provides the portable session policy and the linear/dB fallback curves. The native IDF 4.4.7 AVRCP controller is initialized before A2DP; errors fall back without blocking A2DP. AVRCP callbacks post fixed-size events to the existing loop queue. The main task owns peer checks, commands, notification registration, confirmation, fallback, and settings revision. The A2DP callback reads atomic playback target/curve, ramps from zero after the initial silent gate, and retains final PCM limiting. No user-volume digital attenuation in native mode (the limiter still applies). Pending lower-volume commands are gated. Native capability requires the volume-change notification capability; an acceptance response is required before unity output. IDF 4.4.7 does not expose a transaction label in the volume response, so serialize commands and abandon native mode for the session on timeout. Ignore stale responses when not pending. A new earbud is capped to 20%; only the saved peer is remembered. Physical wake/idle, microphone disabled default and Wi-Fi OFF remain unchanged. Shutdown deinitializes AVRCP before A2DP. Hardware tests required.

The peer can round requested values; the setting is the requested percentage and diagnostics show the confirmed value. An independent changed notification updates the setting unless a command is pending. Native mode has no separate acoustic notification volume: earbud hardware level affects all PCM. At zero listening volume, all audio is silent. Fixed digital ceiling is not an acoustic safety limit. No AGC, no SPP transport, no Android app. See AVRCP-TEST.md.

## Checkpoint E microphone lab

The independent `tdisplay_mic_lab` variant enables a modular block processor and aggregate capture diagnostics, not a production release. No live SPP, recording or optional AGC in this variant. Pinned legacy I2S0 PDM path at requested 44.1 kHz; microphone enabled only through existing local settings and reboot (retained setting may start it automatically). See CHECKPOINT-E.md for wiring and test procedure.


## Checkpoint G

All builds now release GPIO26 RTC hold on boot, establish clock low while disabled, and hold clock low during deep sleep. DATA remains GPIO25 input, VDD regulated 3.3 V. Warm-up discards at least 100 ms before live PCM; USB recording requires readiness. Actual current unmeasured. See [CHECKPOINT-G.md](CHECKPOINT-G.md) for isolated FFT lab and validation gates.

### v0.2.2 acoustic event candidates
Pulmonary live analysis adds cumulative T (sustained tonal candidates) and X (brief transient candidates) counters; EST means unvalidated estimates. These are independent of volume/gain and not identified as confirmed wheezes or crackles. The serial `[ANALYSIS]` line and offline replay CSV now expose `tonal`, `transient`, and rejected artifact frame counts. A discontinuity or invalid capture still resets the analysis; rejected strong out-of-band frames break pending events and periodicity windows without counting as valid observation time. See RELEASE-v0.2.2.md for thresholds and limitations.

## v0.2.3 live DSP update
Standard release now uses live waveform/FFT (not only spectrum bench). See RELEASE-v0.2.3.md for quality reason codes, provisional averaged cardiac and respiratory phase templates, memory costs, stale-data behavior and physical acceptance. Mic OFF by default; no new persistent settings. Prior checkpoint/bench descriptions are historical.

## v0.2.4 pulmonary display
Pulmonary: fixed-scale FFT colors and 11-second rolling acoustic RMS envelope (100-2500 Hz, -90 to 0 dBFS). See RELEASE-v0.2.4.md. No ACT/Q, A/B duration, or direction display. Other waveform modes unchanged. No cross-site comparison.
