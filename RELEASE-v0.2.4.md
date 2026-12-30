# Superscope v0.2.4 - Fixed-scale pulmonary visualization

Owner requirement: retain visual breath intensity and remove ACT/Q, direction indicators and cross-site pulmonary intensity comparison. Preserve existing automatic releases and flasher.

## Implementation

- Pulmonary graph uses existing pre-gain 100-2500 Hz analysis features, 20 ms RMS frames, combined by mean-square over five frames. No peak normalization or AGC affects the display. Convert to digital RMS dBFS relative to signed 16-bit full scale, then map the fixed -90 to 0 dBFS range. Values below -90 are at the floor. There are 110 columns of 100 ms (11 seconds). Missing/invalid/artifact-containing columns break the line; discontinuities reset history. Stale history clears after 500 ms. The FFT retains its fixed -90 to 0 dBFS color mapping, displays snapshots, and is not time-aligned with the 11-second envelope. The envelope remains available if FFT allocation fails.
- The prior averaged respiratory phase strip and its ACT/Q, A/B and DIR? labels are removed from the LCD. Internal respiratory phase estimation remains in place for validation. No assertion of inspiration or expiration. Other modes' waveform autoscaling is unchanged; this change addresses the pulmonary intensity display.
- This is measured digital signal level, not calibrated sound pressure or tidal volume. Chestpiece coupling, site and microphone response affect the level. No cross-site comparison feature is planned.
- New fixed-size main-loop history uses existing analysis frames; no new capture pass, dependency or heap allocation. One logarithm per valid 100 ms bucket. The compact 19-pixel vertical range is intentionally coarse; exact intensity differences may not resolve at small changes. Verify physical LCD legibility and adjust fixed limits if needed after MEMS measurement.

## Acceptance

Run the standard GitHub release workflow. Flash using existing flasher. Enable microphone only after correct wiring. Disable demo and test melody. Check that the same-amplitude acoustic input displays the same height after louder or quieter input, and after adjusting manual gain or earbud volume. Confirm weak and stronger sounds visibly differ, invalid intervals break the line, mode changes reset history, no stale intensity is shown, and respiratory rate and candidate counters remain visible. Verify the compact spectrum and envelope fit the display; the axes should not move as intensity changes. Test actual microphone, target compile and CPU timing before relying on results. Research prototype, not for clinical use.

## Development

Synthetic tests remain until pre-MEMS DSP implementation is finished, per owner instruction. No change to settings schema, flasher source, partitioning or release triggers.
