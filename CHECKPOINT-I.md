# Superscope v0.1.7 — Checkpoint I

Experimental source based on Checkpoint H. Owner reports that volume-change pops are quieter and less frequent, but still present. This revision addresses that feedback without adding any gain reduction at steady state or changing the button mapping.

## User controls

- Settings > Display > Volume popup: On by default to preserve H behavior; Off leaves the waveform/spectrum visible. Bottom-right requested volume remains visible, including ordinary footer notices. The popup preference persists through restart/deep sleep and is controllable through the 42-field settings backend (schema version 4, protocol 1).
- User mute is explicitly false after every boot, including wake. It is not saved or restored. Saved zero volume remains zero; unmuted is not synonymous with audible. Connection negotiation and startup safety silence remain intact. All boots consume held buttons until released and debounced, preventing an unintended startup chord from toggling mute. H already initialized user mute false; the source does not establish what caused the owner's observed behavior.
- Short UP/DOWN: +/-5%; 500 ms hold: next/previous mode once; both tap: mute toggle; both hold: settings. No change to menu gestures.

## Remaining pops

H removed intentional hard cuts during downward volume negotiation. I retains its continuous PCM and temporary attenuation, but sends fewer sink volume changes. LCD/requested state updates immediately. A native request is eligible after 120 ms of no changes, or 350 ms of queued edits during a sustained burst, subject to at least 180 ms since the previous request and no outstanding response. Initial negotiation and zero bypass the batching interval, not the single-in-flight rule. Local zero continues to fade immediately. Existing timeout/fallback and conservative new-peer cap are retained. Stale peer volume notifications cannot overwrite a queued local setting. Actual peer quantization and internal volume-change noise remain hardware-dependent.

No AGC, Android app, mic, recording or other roadmap feature changes. Windows flasher and bench build workflow preserved. These timing constants are provisional; they intentionally trade a small native control delay for fewer sink updates. Software mode remains available for comparison, but may be quieter depending on earbud internal volume.

## Build and test

Upload the source to the same development branch/test repository used for H. Run **Superscope companion bench build (no release)** in Actions. Download the matching `tdisplay` artifact (or the same bench environment used for H), extract the outer artifact, and open the included experimental firmware ZIP with the existing Windows flasher. Program Flash only if compatibility checks pass. Do not flash this source ZIP. Verify Settings > System reports `0.1.7-I`.

1. With earbuds off-ear initially, start at a low nonzero volume, enable the audio test loop, and compare rapid upward/downward taps with H. Check single taps, zero, mute, and steady-state maximum behavior without testing max in-ear.
2. Set Volume popup Off, verify percentage updates without hiding visualization, restart/wake and confirm persistence. Reenable and verify one-second popup.
3. Mute deliberately, restart and check that Mute is Off. Confirm no accidental mute after waking with a button held. A saved 0% remains silent.
4. If residual pops remain, compare Native and Software modes with the same earbuds at a modest level and return the serial log (AVRCP commands, replies, notifications, underruns and any timeout). Auto/Native may require reconnecting after switching from Software.

## Verification boundary

Host C++ suites and Python interoperability/schema/package tests run in this environment; see TEST-RESULTS.txt. No target compile, flashing, actual LCD or audible verification here. No claim that remaining pops are eliminated. This is a nonclinical experimental checkpoint, not a final release.


## CI trigger correction
Automatic builds now run on pushes to `main` and `superscope-dev`. Manual dispatch remains available. This is a workflow-only correction; all firmware and flasher source is unchanged. Builds produce Actions artifacts only; no release publication. Disable any older active publishing workflow before uploading experimental source to main.
