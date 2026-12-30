# Superscope v0.1.9 / Flasher v1.2

## Install and flash as usual

Upload the extracted source contents (including `.github`) to the root of `drinnird/superscope` on `main`, as one commit. The existing Superscope build and release workflow automatically tests, compiles, packages and publishes the normal firmware and flasher after success. The existing workflow, build targets, tag format, manifest, partition layout and Windows flasher source are preserved; only release title/notes were updated. Open the existing Windows flasher, refresh the release list, and select the new build. Use Program Flash when the flasher's compatibility checks pass. No erase or local compilation is required for a compatible update. The source ZIP itself is not flashable.

## Regression checks

1. Off-ear, at low volume, reconnect the saved earbuds and enable the continuous audio test. Verify native/auto and software volume, quick taps, longer mode holds, mute and volume popup on/off.
2. Change volume, display popup and one gain/filter setting, wait two seconds, restart and check that the changes persisted. Restart after muting: user mute should be OFF. Verify existing pairing survives.
3. Open and scroll every menu, especially Diagnostics and device discovery. Verify that the visible rows and selection actions are unchanged. Check Free heap and audio underruns/overruns against v0.1.8 under the same conditions; compare only after Bluetooth reaches the same state.
4. Verify shutdown warning, either-button cancellation, deep sleep, wake and reconnection. When microphone hardware is connected, test live capture and faults; verify that stale PCM is not played after input errors.
5. Compare PlatformIO Flash/RAM output for the same `tdisplay` target and toolchain. The host audit cannot establish actual ESP32 flash size or timing. Keep v0.1.8 available for rollback.

All existing optional lab targets are retained; no Android app or new physiological feature. See CODE-AUDIT.md and TEST-RESULTS.txt. Target compilation and hardware validation are still required.
