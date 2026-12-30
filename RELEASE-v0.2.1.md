# Superscope v0.2.1 — acoustic analysis expansion

Normal release: commit the complete source (including `.github`) to main, wait for GitHub Actions to publish, refresh the existing Windows flasher and use Program Flash if compatible. No local firmware compiler is needed. Retain v0.2.0 for rollback. Release publishing, flasher source, packaging and 42-setting schema are unchanged. No Android application. Microphone remains disabled by default.

## New DSP functionality

- Cardiac: after a 12-second contiguous observation, estimate cycle rate and fold the 20 ms energy envelope by that period. When two distinct recurring peaks and sufficiently deep intervening troughs are present, report short/long peak spacing in `[ANALYSIS]` diagnostics. These are **unlabeled acoustic intervals**, not identified S1/S2, systole/diastole or ECG intervals. Omit ambiguous spacings. The LCD continues to display the estimated rate, not phase labels.
- Vascular: independent 40–800 Hz analysis band, 12-second history, shared periodicity estimator. LCD labels pulsatile acoustic rate as an unvalidated estimate; not blood flow velocity or stenosis.
- Bowel: cumulative candidate count, mean duration of accepted above-threshold frames, and rolling candidate count with 60 one-second completion bins (approximately a minute once filled). Initial two-second baseline is excluded from rolling time. Duration excludes quiet gaps within a grouped event. No clinical interpretation of candidate counts. Diagnostics expose rolling count, rolling seconds and duration; home screen shows count and rolling statistic when filled. Capture gaps reset the observation.
- All analysis continues to use raw PCM, independent of manual gain, output volume, test melody, notifications and listening filters. Runtime capture integrity checks, queue bounds and stale-data suppression remain enabled. Only the selected analysis mode runs; wideband remains listening-only. No new dependencies in firmware.
- Measured host state: feature extractor 84 B, queue 1,288 B, engine 2,564 B; total 3,936 B (88 B increase from v0.2.0), excluding stack and hardware state. Target flash, stack and processing time are unmeasured.

## Offline dataset verification (development-only)

`tools/analysis_replay.cpp` builds the identical extractor/engine as firmware, reads little-endian signed 16-bit mono PCM at 44.1 kHz, and emits CSV once per second. `tools/analysis_benchmark.py` accepts 16-bit mono WAV, resamples using SciPy polyphase filtering only if necessary (no gain normalization), and optionally scores complete, contiguous annotated cardiac or respiratory windows. Reports accepted-window coverage, mean absolute rate error and bias. Do not mistake overlapping windows for independent subjects. Subject-level split and aggregate evaluation are still required. No dataset files included; actual annotated recording downloads were unavailable in this session. A generated WAV/annotation test verifies the replay and scoring path, not physiological accuracy.

Example development commands (not required for flashing):

```sh
g++ -std=c++11 -O2 -Iinclude tools/analysis_replay.cpp -o /tmp/analysis_replay
python3 tools/analysis_benchmark.py cardiac recording.wav --runner /tmp/analysis_replay --annotations recording.tsv --csv report.csv
python3 tools/analysis_benchmark.py pulmonary recording.wav --runner /tmp/analysis_replay --annotations recording.txt --csv report.csv
```

Use CirCor cardiac state TSV (0 unknown, 1 S1, 2 systole, 3 S2, 4 diastole) or ICBHI cycle TXT (start, end, crackle, wheeze). The tool scores rates, not state labels or pathological sounds. Install NumPy/SciPy only on the offline development system when converting other sample rates. No Python or local compiler required for end-user firmware flashing.

## Owner-directed cleanup policy

Keep synthetic tests, replay fixtures and their current CI steps while DSP implementation is ongoing. After the planned pre-MEMS DSP source implementation is complete and its development tests have been run, perform a dedicated lean-source cleanup: archive synthetic tests, fake SDKs, development-only replay utilities and results externally; remove development-only synthetic test gates from the normal release workflow and remove obsolete files from the main tree. Do not delete the only copy of validation assets. Retain the automatic main-branch release system, flash manifest and integrity checks, compiler checks, and the Windows flasher workflow. Retain lightweight runtime guards for invalid PCM, stale results, capture gaps, clipping, memory bounds, safe audio and shutdown. Those checks protect the device; they are not synthetic test code. Any diagnostic/demo code linked into the standard binary should be reviewed individually at cleanup, keeping user-facing functionality where intended. Host-side files do not themselves consume device flash or RAM. Confirm source and binary sizes separately. **Cleanup is deferred; DSP work is not complete.**

## References and outstanding work

Springer heart sound segmentation (https://physionet.org/content/hss/1.0/) guides periodicity and duration-aware segmentation; CirCor (https://physionet.org/content/circor-heart-sound/1.0.3/) provides state annotations. ICBHI respiratory database (https://bhichallenge.med.auth.gr/) provides annotated respiratory cycles and adventitious sounds. The implementation uses its own compact algorithms, not copied reference source. No actual reference dataset accuracy is claimed.

Remaining pre-MEMS work: robust cardiac state candidates and ambiguity tests; respiratory cycle/phase and tonal/transient candidate features; bowel artifact rejection and activity timing; consolidate live spectrum and analysis resources; dataset-based replay where available. Physical requirements: confirm correct PDM channel, capture rate, acoustic response of microphone/chestpiece, audio output continuity and latency, interference/artifacts, actual heap/stack/CPU and power. Do not use for patient assessment or clinical decisions. Optional AGC remains planned OFF by default, evaluated after real input is available; wireless recording and secure SPP require target/concurrency verification. No Android app until approved.
