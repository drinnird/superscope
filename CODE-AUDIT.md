# Superscope v0.1.9 — source audit and efficiency refactor

Baseline: Superscope-GitHub-Source-v0.1.8.zip. Scope: firmware source, shared headers, host tests, build/release compatibility and documentation. No new feature is introduced. Preserve existing settings, NVS keys/types, protocol, GPIO assignments, listening ceiling, manual gain, AVRCP policy, release automation and Windows flasher.

## Findings addressed

| Priority | Finding | Remediation / measurable effect |
|---|---|---|
| High | Standard and microphone-lab capture tasks duplicated DSP, waveform extraction and queue handling. Separate low/high/gain atomics could expose inconsistent settings during changes. | One capture task and one portable DSP implementation; publish all three profile values in one 32-bit atomic. Standard path retains its original filter/gain response and omits detailed statistics/fade used by the lab. |
| High | Standard capture could leave micReady true on failed reads; stale PCM could be played. | Both paths mark invalid input, request buffer flush and reset input dBFS; callback refuses stale mic PCM. Record/spectrum fault handling shares the read-validation boundary. |
| High | 4096-byte stereo stream buffer was allocated even with mic disabled. | Allocate before BT starts only when microphone is enabled. With microphone off, avoid 4096 bytes of payload buffer plus allocator/FreeRTOS overhead. Test and chimes do not depend on this allocation. |
| High | Every settings save issued 28 Preferences writes regardless of change. | Track successful values; write only changed keys and retry unsuccessful writes during awake operation. A volume-only edit calls one write; no-op save calls zero. Existing keys and types preserved. Defaults no longer unnecessarily written. Separate peer/bond persistence unchanged. |
| Medium | Atomic clipping/limiter updates occurred inside per-sample loops; chime read notification setting for every stereo frame. | Aggregate counters per PCM block/callback, read chime setting once per callback. |
| Medium | Four duplicate hard-coded drain loops and excessive reads of empty queues. | Shared consumer-only drain using initial queued byte count, 256-byte scratch buffer and bounded work. No cross-task stream reset. |
| Medium | Menu navigation built a vector of every row; Diagnostics generated 31 rows even though only five were visible. | Count and indexed row lookup without allocating a vector. Format at most five visible rows per redraw; no row strings built for count-only calls. Preserve order and actions. |
| Medium | Static home plots repainted periodically; dirty events could cause redraws faster than intended. | Cache plot kind/mode/popup state, skip static repaint, cap normal animation cadence at 150 ms while allowing immediate header/footer and popup changes. |
| Medium | FFT computed sqrt/log for every in-range bin, and repeatedly cleared invalid history. | Rank squared magnitudes and convert only 12 band maxima; use bounded 32-bit bin arithmetic and avoid repeated invalid clears. At 4 kHz, 92 bin conversions become 12; at 8 kHz, 185 become 12. |
| Medium | Unbounded BT event-drain loop and redundant full settings snapshots every main-loop pass. | Process at most 16 events per pass; observe revisions at settings/test/peer mutation points and before transactions. Preserve event ordering and existing security checks. |
| Low | Unused cfgVolume, duplicate include, unused cached Device.audio field, redundant micRunning assignment, redundant syncAudio on home button handling, duplicate GPIO reads, obsolete checkpoint labels. | Remove dead state/redundancy; reuse the single firmware version definition for device labels. Keep event audio hint (used for discovery filtering). |
| Low | Demo graphics used repeated powf for squares/fourth powers and repeatedly sampled time inside a frame. | Use multiplies and one waveform phase per draw. Demo remains explicitly labeled. |

## What is not claimed

This is a source-level and portable-test audit, not a complete linked ESP32 call graph or measured performance profile. Inline helpers used only by tests and disabled roadmap modules are not necessarily linked into the standard build; do not delete them merely because they are absent from the normal target. Source size is not firmware flash size. Lazy menu dispatch, storage error handling and new regression tests add source; net source bytes may increase even as runtime work falls. No new library added. The ESP32/Windows toolchains are not available in this environment; all target builds and actual CPU/heap/flash changes must be confirmed via GitHub/board tests. The expected RAM saving applies when microphone is off, not when enabled.

## Remaining engineering work, ranked

1. Compare actual linked flash/RAM and map symbols for each target; use same toolchain/build flags. Measure free/minimum heap, callback execution time, capture stack high-water mark, UART/log contention, display frame time, queue high-water marks and underrun/overflow rates under a repeatable workload.
2. Review cross-task audio state and flush/restart races on hardware. The producer and consumer remain separate; no untested lock-free buffer replacement or task affinity change. Investigate microphone driver errors, long-running buffer alignment, and A2DP callback deadlines.
3. Validate saved peer/NVS write failures and boot/shutdown persistence on actual hardware. Failed settings writes retry while awake; an immediate shutdown/restart can still lose a failed write. Settings storage keeps existing key format, not a new incompatible blob.
4. Continue isolating hardware adapters from main UI/BT policy. Avoid broad rewrites of proven pairing/AVRCP behavior before measurements. Replace remaining dynamic string formatting only when profiler or heap fragmentation data justifies it. Evaluate bounded logging, fixed-size discovery storage and command parser/schema descriptors after target metrics.
5. Bench-only FFT, SPP and PCM recording need integrated target/hardware validation before expanding normal features. Preserve optional AGC OFF by default and raw signal independence. Do not add Android app until requested.

## Release invariants

Normal workflow automatically builds and publishes on main exactly as v0.1.8. Only release metadata changed. Build flags, package script, schema JSON and Windows flasher files are identical. Preserve earlier releases; the owner manages repo release organization. No workflow trigger or asset changes.
