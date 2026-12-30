# Superscope v0.1.3 / Windows flasher v1.2 — ESP32 acoustic stethoscope prototype

## Build without installing development software

Upload the **contents** of this source archive into the root of `https://github.com/drinnird/superscope` on branch `main`, including `.github/workflows/superscope-release.yml` and `.github/scripts/package_firmware.py`. GitHub's web upload may not include hidden folders; create those two files using Add file > Create new file if necessary. Commit all files. In Actions, select **Superscope build and release**. Every push to main builds and tests firmware on Linux and the portable Windows flasher on Windows; manual Run workflow is also supported. Pull requests build without publishing. A release is published only if both builds succeed. No personal access token needed; workflow grants release job `contents: write`. Enable Actions and allow the repository's workflow token to publish releases if organization settings restrict it.

Open https://github.com/drinnird/superscope/releases/latest after success. Download **SuperscopeFlasher-Windows-x64.zip**, extract it completely and open `SuperscopeFlasher.exe`. The app automatically discovers and downloads the latest compatible firmware. Optional manual firmware ZIP: **Superscope-Firmware-ESP32.zip**. SHA-256 sidecars are also published. Do not flash the source ZIP or flasher ZIP.

Connect original LilyGO T-Display ESP32 (not S3), select the COM port, click Program Flash for a compatible installed system (Full Flash for initial installation) and confirm. No mic is needed. Wi-Fi driver initialized and radio stopped, Bluetooth Classic on, initial discovery automatic, mic disabled by default, labeled demo UI. Hold both buttons to open settings; tap up/down to cycle modes, hold up/down for gain. Flashing requires a USB data cable; Windows may require a USB-UART driver. The initial update does not erase existing NVS unless you explicitly use Erase entire flash or Erase & Flash. Preserve setting requires a compatible existing layout.

## Changes in this release

- Correct Classic Bluetooth controller mode and log individual startup errors. First-boot inquiry and confirmed pairing remain enabled. Fresh settings default to All devices to avoid missing earbuds with unusual class codes. Existing settings are retained.
- Four-note low-level PCM test chime after A2DP starts; separate first-connect and reconnect switches, plus manual playback.
- Reuse one LCD sprite for buffered regions; cache header, footer and menu content. White gain text and a volume overlay that lasts through a hold and one second after release.
- Initialize Wi-Fi driver without starting it, set NULL mode, explicitly stop and report result.
- Flasher closes its own monitor, waits on the same COM port, rechecks identity, verifies all 4 MB readback after a single erase, and offers Erase & Flash. Do not unplug during verification; it can take several minutes.
- See [ROADMAP.md](ROADMAP.md) for milestones and acceptance tests.

## Source layout

- `src`, `include`, `platformio.ini`, `tests`: updated firmware menu-test implementation and host tests.
- `windows-flasher`: adapted Windows flasher and tests (see its README).
- `.github`: build, package, test, publish pipeline.
- `FIRMWARE.md`: firmware developer documentation (local build instructions are optional, superseded by this CI workflow).

## Limitations

Source integration only; actual ESP32 and .NET Windows builds must run in Actions. No board or clinical testing has been performed. All simulated readings are demo data. With the microphone disabled, Bluetooth receives silence except the quiet connection chime or explicitly enabled test audio. Wi-Fi provisioning code remains in the Windows app, inactive until compatible firmware exists. Releases are build artifacts, not medically validated firmware. Do not use for patient care.

## v0.1.2 update

Includes the Bluetooth HAL startup hotfix and flasher v1.2. Existing layout retained. Program Flash writes only the application after checking the installed bootloader and partition table; Full Flash writes all four images. Default 2,000,000 baud with descending retries on esptool exit errors after confirming the same device. Explicit erase remains separate. No local build tools required; both builds must pass CI before publishing.

## v0.1.3 - Continuous audio test

- Pair earbuds and wait for BT AUDIO. Hold both buttons, select Audio (or Bluetooth), select Audio test loop, and hold UP to toggle On. Hold both buttons to return home.
- The original four-note melody repeats with a short rest, independently of menu navigation, with identical left/right PCM. The current mode's normal gain controls apply. Tap UP/DOWN to cycle modes; hold UP/DOWN to adjust gain, with the existing white volume overlay. Each mode retains its own gain, so switching modes can change loudness.
- The test bypasses mode filters and microphone input so gain alone can be compared. It honors mute, and stops when switched off, streaming stops, or the device restarts. It is not persisted, nor automatically resumed on reconnect. One-shot connection chimes remain independent of gain.
- TEST ON/BT TEST identifies the active loop; TEST MUTE indicates muting. Microphone remains disabled by default; Wi-Fi and Bluetooth startup are unchanged from the working v0.1.2.
- Start with the lowest earbud volume and gain; check loudness off-ear first. The existing digital ceiling is not an acoustic safety guarantee. Test audio is not physiological data.
- Windows flasher v1.2 and the existing release workflow are retained (release title updated). Program Flash can install the firmware without erasing pairings or preferences if compatibility checks pass.
