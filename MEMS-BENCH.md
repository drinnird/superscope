# Physical MEMS bench verification

Use the original ESP32 LilyGO T-Display and SPK0641HT4H-1 breakout. Bench testing only, not on patients. No clinical diagnosis or safety claim. Initially keep earbuds off-ear or at a low listening level. Do not rely on the digital output ceiling as an acoustic SPL limit.

## Before enabling the microphone

1. Upload v0.2.5 contents including .github to main. Confirm both GitHub jobs and the published release succeed. Flash through the existing Windows flasher (Program Flash only if compatible). Keep the known working prior release for rollback. Verify test melody, native volume, buttons, mute default, popup setting and reconnection before adding the mic.
2. Power down and unplug the board before wiring. Existing pin assignment: VCC/3V3 -> 3.3 V, GND -> GND, CLK -> GPIO26, DATA -> GPIO25, SEL -> GND if present (right channel per breakout documentation; verify actual module markings). Do not substitute GPIO27 for DATA. No GPIO-powered supply or extra power switching. Inspect connections and verify supply voltage. Keep the chestpiece unmounted until initial capture works.
3. On the device, enable microphone under its local settings and confirm reboot. Turn demo display OFF and stop the test melody. Open serial monitor at 115200. Capture complete startup logs, including [MIC-POWER], [MIC] and [BT]. If initialization fails, report exact error; do not repeatedly erase settings.

## Capture and audio baseline

- Observe a quiet input and a controlled speaker tone with the board on the bench. Check that PCM varies and responds to sound; no assumption that PCM arrival proves a microphone is present. [MIC] reports actual sample delivery per wall-clock second; expect near the requested 44,100 samples/s after startup (small window variation possible). Investigate repeated read errors, empty reads, DMA/queue overflows, sustained clipping, constant PCM or discontinuities. If silence/constant input persists, check DATA/CLK, supply and channel selection before adjusting gain. An oscilloscope or logic analyzer can verify PDM clock if available.
- Test a few known tones within the bandwidth at modest acoustic level. Verify filters and gain, identical L/R audio, smooth volume changes, silence when muted, no recurrent audio dropouts, and that test/notification signals do not influence physiological estimates. Record overrun and underrun counter deltas after streaming settles, rather than expecting zero since boot.
- Assemble the disposable chestpiece with dual O-rings, short acoustic path and insertion stop after initial electrical tests. Verify mechanical retention, repeatability, ambient leakage and handling noise. Compare response with known tones, including low-frequency test signals. The actual sensor/chestpiece frequency response is not calibrated by firmware.

## Visualization and analysis

- Settings > Display & controls > Resolution: Low, Medium, High. Confirm persistence after reboot. Verify all five modes have usable plot detail, no zero-sized cells, legible text and unchanged graph duration within each mode. Medium is the default for ordinary testing.
- Pulmonary: fixed -90 to 0 dBFS envelope and fixed colors, both on 11-second rolling time grid. Apply repeatable weak and stronger sounds; verify quiet and loud differences remain visible and that gain/volume changes do not rescale them. Missing intervals should not be represented as measured silence. At High, verify temporal detail and approximate alignment of two graphs. At lower resolution maxima summarize groups; exact sample alignment is not claimed. Check tonal input and short transients as candidates, not diagnoses.
- Cardiac: use a known-rate heart sound simulator or a labeled recording played through a controlled acoustic fixture. Verify no stable displayed rate with constant, clipped, irregular/noisy input; compare estimates and candidate phase timing against reference. Respiratory rate likewise compare against a known reference; no inspiration/expiration labels. Bowel and vascular use known event/rate examples, not conclusions about motility or blood flow. Dataset validation and patient validation remain separate.
- Test mode switches, menus, volume popup enabled/disabled, microphone faults and restart. Old graphs and estimates must not appear as new measurements. A quiet signal does not prove absent sounds or lifted chestpiece.

## Performance and power

For each mode and resolution run at least 1 minute of bench streaming (extend once stable). Capture [MIC], [PERF], [FFT], [ANALYSIS] and [POWER] lines. The nominal 256-sample capture block budget is ~5.8 ms. Review max/average capture work elapsed times, stack high-water mark, free/minimum heap, FFT and evaluation times, audio queue deltas and visible responsiveness. Repeated budget overruns, low stack margin or increasing drop counters require investigation before adding processing. Check low/medium/high visually from intended viewing distance. No target performance thresholds are claimed as passed yet.

Verify manual shutdown and both wake buttons, reconnect, and CLK static LOW while mic disabled and during deep sleep. If measuring current, compare complete-device sleep current before/after enabling mic. Keep GPIO26 RTC hold and verify wake clock resumes. The 100 ms capture discard is intentional. Send logs and observed behavior, including whether the mic is mounted, so DSP thresholds can be refined.
