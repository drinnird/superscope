# Superscope v0.2.3 — Acoustic phase templates, PCM quality and live graphics

## Scope and release

Standard `tdisplay` firmware now includes live waveform and spectrum visualization and the shared acoustic analysis engine. Upload source (including `.github`) to `main`; the existing automated release workflow builds and publishes the firmware and Windows flasher as before. No new setting keys or NVS format changes. Mic remains OFF by default. Existing listening gain/volume/filter behavior and flash layout unchanged. No Android app. All measurements remain research-only, not for clinical use.

## Phase segmentation

- Cardiac: reuse the existing 50 Hz energy feature history, normalized periodicity estimate and recurring two-peak template. Require at least four complete cycles and >=75% paired-peak recurrence. A conservative timing prior (short center gap 140–400 ms; long gap at least 60 ms longer) provisionally orders S1?/S2?. Estimate sound widths using half-peak thresholds and intervening acoustic gaps. Reject overlapping, overly wide or ambiguous peaks. This is original lightweight duration-constrained logic informed by Springer et al., not a trained HSMM or verified S1/S2 classification. Timing is an averaged acoustic template, not mechanically measured systole/diastole, not synchronized to the current raw waveform.
- Pulmonary: use existing 10 Hz energy history and folded cycle. Detect one active/quiet region or two distinct acoustic lobes separated by quiet intervals. Require contrast and >=75% support among >=3 complete cycles; reject short/ambiguous regions. Direction unknown: no claimed inspiratory/expiratory identity, no I:E ratio. Need airflow/phase reference annotations to establish those labels. The respiratory rate itself can have harmonic errors.
- Phase resolution: cardiac 20 ms energy frames, respiratory 100 ms aggregated features. No subframe timing accuracy claim. Quality/phase results are cleared on capture faults, stale input or mode changes.

## Signal quality

One-second ring of 20 ms PCM feature classifications for all five modes: collecting, PCM OK, low level, interference, clipping, constant input, gap, stale. `PCM OK` means only the input passes provisional integrity heuristics; not confirmed physiological validity or chestpiece contact. Weak signal: analysis RMS <3 PCM units in >=80% of recent frames. Input clipping threshold +/-32000; constant/near-constant span <2 counts. Strong DC offset (>8000 PCM mean) or strong narrow-mode out-of-band power (raw AC RMS >300 counts, analysis band <1.44% of raw AC power) rejected. Wideband checks DC offset, variation, clipping and weak input, without the narrow-band ratio check. Capture gaps/invalid frames reset estimates; a 500 ms stale timeout clears estimates. Coverage is the fraction of recent observed quality records classified usable or weak (including a gap marker), not exact sample delivery coverage or diagnostic confidence. Quiet bowel recordings must not be interpreted as absent bowel function. Listening/gain/volume unaffected by quality decisions.

## Visualization

- Cardiac, bowel and wideband: raw peak history, 180 samples per display column (~0.98 s at 44.1 kHz), bounded 240 columns. Power-of-two display-only vertical autoscale; not calibrated SPL. New history is right aligned and not filled with invented samples. Main-loop snapshot protected by existing short critical section, one publish per capture block.
- Pulmonary/vascular: 1024-point Hann FFT, 12 bands over 0–4 kHz or 0–1.5 kHz, 56 columns. At most one transform per 150 ms. These are sampled spectral snapshots, not a continuous time-calibrated spectrogram. Raw PCM, pre-gain, dBFS colors. `FFT WAIT / INVALID` shown when no valid data. If FFT workspace allocation fails, waveform fallback.
- Colored strip below the waveform/spectrum represents the average phase template, not time-aligned event markers. Cardiac colors in order: S1? teal, short inter-sound gap blue, S2? amber, long gap dark blue. Respiratory: active A teal, quiet blue, active B amber (if present), quiet dark blue. `AVG` and `DIR?` labels identify estimated acoustic timing and unknown breathing direction. See serial/replay for all segment durations, support and quality reason codes.
- Visualization is suspended in menus, demo, audio test, volume popup and shutdown; changing views increments a generation token. Stale or old-generation frames are not displayed. Demo remains explicitly labeled. Existing footer volume, settings and gesture behavior retained.
- No new external dependencies. The FFT scratch (8192 bytes measured on host) is allocated once on demand and released when mic capture stops. Static visualization state 3256 bytes (host; includes waveform, FFT mailbox, waterfall). Analysis state: 4952 bytes (716 extractor +1544 queue +2692 engine, host). Actual ESP32 stack/heap, display cost and latency pending. FFT and periodicity run outside capture callback, rate limited; `[ANALYSIS] eval_us` and `[FFT] cpu` report computation time and heap for bench validation.

## Verification

`sh test.sh` runs 19 host C++ suites including mocked native SPP, plus recording interoperability, schema, synthetic packaging and WAV replay. Additional C++11 build for phase and visualization. Synthetic results in `TEST-RESULTS.txt`: cardiac 60/160/60/520 ms four-part template, center gaps 220/580 ms, 100% recurrence on the controlled input; breath active/quiet 1800/2200 ms; two-lobe envelope 1000/800/700/1500 ms. Ambiguous equal cardiac peaks withhold phase; no respiratory airflow-direction labels. Quality tests exercise weak, usable, clipping, constant, DC interference, capture gap, stale, and recovery. Visual tests verify peak reduction, scale, wrap, generation and stale rejection, immutable FFT frame transfer. Existing listening regression still bit-exact.

No target compilation performed locally (PlatformIO unavailable); no physical display test, dataset validation or patient-level accuracy claimed. Tests remain in main tree until all planned pre-MEMS DSP implementation is complete, then archive them separately and remove synthetic CI gates as owner requested. Keep runtime checks.

## Hardware acceptance when MEMS arrives

1. GitHub standard build + flasher Program Flash; keep prior known-working version as rollback. Verify startup and earbud test melody at low volume, off-ear initially.
2. Wire 3V3/GND, GPIO26 CLK, GPIO25 DATA, SEL GND. Enable mic via local confirmation; turn demo/test off. Check `[MIC]`/`[ANALYSIS]` logs and audio continuity. Check physical mic sleep clock hold after shutdown.
3. Controlled tones, silence/constant input, signal changes and safe bounded recordings: verify quality reasons and stale clearing; test waveform, popup off, mode switches, menu transitions and FFT fallback. Compare FFT peak frequency with known source. Measure minimum free heap, largest block, task stack high-water, audio underruns, CPU timings and UI responsiveness during A2DP.
4. Replay annotated cardiac and respiratory WAVs through host tool, then capture reference signals through actual chestpiece. Compare phase boundaries, rate coverage and error, artifact false positives/negatives. Do not infer clinical readiness. Respiratory direction and validated S1/S2 labels require independent annotated reference data.

## Remaining work

Relative pulmonary intensity comparison, stronger artifact discrimination and validated phase/event identification, wireless PCM integration, optional AGC (OFF by default), noise reduction, final on-device efficiency audit, archive development fixtures after pre-MEMS DSP completion. Physical MEMS and Bluetooth validation still required. Android deferred.
