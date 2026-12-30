# Superscope v0.2.6 - prominent mute indicator

UI-only update from v0.2.5. While user mute is active, the normal home footer volume percentage is replaced by a steady white MUTED label on a red 70 x 18 pixel badge. It is shared across all five modes, remains visible when the volume popup is disabled or a temporary footer notice is active, and is used by both sprite and direct LCD rendering. Left-hand footer text is fitted to its available width. No blinking timer or additional graph processing is introduced. The existing footer cache detects mute transitions. Unmuting restores the stored volume percentage. The existing two-button tap gesture, startup unmuted default, audio gating, backend schema, DSP, automatic release workflow, and Windows flasher are unchanged (only release metadata updated).

## Physical acceptance

1. At a low listening level, tap both buttons; confirm audio mutes and the red MUTED badge appears immediately in the bottom right. Tap both again; verify the previous volume percentage and audio return.
2. Repeat with volume popup OFF, during audio test playback and on each of the five home modes. Confirm transient notices do not obscure the mute badge.
3. Restart while muted; verify the existing default unmuted state. Check label fit, readability at a distance and footer notice truncation on the actual 240 x 135 LCD.

This release is a research prototype; actual target compilation, LCD readability and device tests remain pending. See MEMS-BENCH.md for hardware verification and TEST-RESULTS.txt for host regression results.
