# Superscope v0.2.5 — visualization and MEMS bench readiness

## User-facing changes

Settings > Display & controls > Resolution cycles Low / Medium / High. Medium is the default on upgrade, and the preference persists through restarts. Schema 5 appends `visual_resolution` (0/1/2); all 42 previous fields retain their indices and storage keys. Existing microphone, listening gain, native earbud volume, filters, button gestures and pairing remain unchanged. No Android app.

| Rendering | Low | Medium | High |
|---|---:|---:|---:|
| Cardiac, bowel, wideband waveform points | 60 | 120 | 240 |
| Pulmonary spectral bands | 12 | 24 | 24 |
| Vascular spectral bands | 12 | 24 | 32 |
| Spectrogram and pulmonary envelope time groups | 28 | 55 | 110 |

The 58-pixel plot has 24 pixels for the pulmonary spectrogram and 48 for the vascular spectrogram. A 1024-point FFT at 44.1 kHz has about 43 Hz bin spacing. The 1.5 kHz vascular range has only 34 non-DC FFT bins; 32 is a sensible high-resolution cap. High pulmonary resolution increases temporal detail without making frequency cells smaller than a pixel. The same 11-second rolling time extent is used for spectra and the pulmonary envelope, with a 100 ms time-bucket grid based on capture timestamps. These are approximately aligned snapshots, not sample-synchronized continuous spectrograms: spectral frames are ~23 ms and the envelope buckets average five 20 ms RMS frames. Missing spectral snapshots remain blank at High; coarser groups use the strongest available color. Coarse intensity groups show maximum of complete RMS buckets and break at missing buckets. Color and intensity scales stay fixed. Other modes retain their existing waveform autoscale; waveform reduction preserves the strongest signed peak of each group. No ACT/Q, direction or cross-site intensity comparison. Demo mode is explicitly labeled and supports all resolution settings. No demo data is a physiological measurement.

## Resource and capture changes

Packed fixed palette stores two spectral cells per byte rather than adding full-resolution float histories. Adjacent identical frequency cells use one sprite fill. A single 1024-point FFT is reused with only the selected number of bands; snapshots are limited to roughly one per 100 ms bucket. Capture task never waits for a visualization consumer. Epoch and stale-data checks remain in place. The volume popup no longer resets live graph history; menu transitions still suspend spectral acquisition. Standard capture emits one aggregate [MIC] and [PERF] pair per second while capture runs (no per-sample logging). [PERF] reports elapsed processing work excluding the blocking I2S read, max, block count, stack high-water mark and minimum free heap. [FFT] and [ANALYSIS] provide stage timings. These elapsed times are not exact CPU utilization. Inspect actual target performance, especially high-resolution pulmonary/vascular rendering, before deciding whether to increase refresh rates. Host measured visual structures 4,524 B plus the existing on-demand 8,192 B FFT workspace, not total firmware RAM. Actual stack, heap and binary size must be measured on target.

## Validation status

Portable C++ regression suites, recording/package/schema checks and synthetic WAV replay completed successfully (replay was run separately after the overall command timed out). Changed portable modules also passed C++11 tests. No ESP32 cross compiler/PlatformIO is installed here; no target build, physical microphone, clinical or real annotated recording validation was performed. See TEST-RESULTS.txt. Automatic main-branch GitHub build/publish and the existing Windows flasher remain unchanged except the release title/notes. Use GitHub Actions and existing flasher to build and install. The microphone remains disabled by default on a clean install. Existing persisted microphone settings are honored.

## Next milestone

Use MEMS-BENCH.md. Initial capture, listening, analysis and visual testing are now exposed in the normal firmware. Optional AGC (off by default), noise reduction and further artifact/detector threshold refinement remain deferred until a real signal and baseline performance are characterized; wireless recording and companion pairing are separate pending roadmap items. Keep synthetic fixtures and CI checks until DSP development is finished; then archive them separately as requested. Preserve runtime integrity checks, automatic releases and flasher. Research prototype, not for clinical use.
