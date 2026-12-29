# Superscope — ESP32 acoustic stethoscope prototype

## Build without installing development software

Upload the **contents** of this source archive into the root of `https://github.com/drinnird/superscope` on branch `main`, including `.github/workflows/superscope-release.yml` and `.github/scripts/package_firmware.py`. GitHub's web upload may not include hidden folders; create those two files using Add file > Create new file if necessary. Commit all files. In Actions, select **Superscope build and release**. Every push to main builds and tests firmware on Linux and the portable Windows flasher on Windows; manual Run workflow is also supported. Pull requests build without publishing. A release is published only if both builds succeed. No personal access token needed; workflow grants release job `contents: write`. Enable Actions and allow the repository's workflow token to publish releases if organization settings restrict it.

Open https://github.com/drinnird/superscope/releases/latest after success. Download **SuperscopeFlasher-Windows-x64.zip**, extract it completely and open `SuperscopeFlasher.exe`. The app automatically discovers and downloads the latest compatible firmware. Optional manual firmware ZIP: **Superscope-Firmware-ESP32.zip**. SHA-256 sidecars are also published. Do not flash the source ZIP or flasher ZIP.

Connect original LilyGO T-Display ESP32 (not S3), select the COM port, click Flash ESP32 and confirm. No mic is needed. Wi-Fi off, Bluetooth Classic on, initial discovery automatic, mic disabled by default, labeled demo UI. Hold both buttons to open settings; tap up/down to cycle modes, hold up/down for gain. Flashing requires a USB data cable; Windows may require a USB-UART driver. The initial update does not erase existing NVS unless you explicitly use Erase entire flash. Preserve setting requires a compatible existing layout.

## Source layout

- `src`, `include`, `platformio.ini`, `tests`: previous firmware menu-test implementation and host tests.
- `windows-flasher`: adapted Windows flasher and tests (see its README).
- `.github`: build, package, test, publish pipeline.
- `FIRMWARE.md`: earlier firmware developer documentation (local build instructions are optional, superseded by this CI workflow).

## Limitations

Source integration only; actual ESP32 and .NET Windows builds must run in Actions. No board or clinical testing has been performed. All simulated readings are demo data. With the microphone disabled, Bluetooth receives silence. Wi-Fi provisioning code remains in the Windows app, inactive until compatible firmware exists. Releases are build artifacts, not medically validated firmware. Do not use for patient care.
