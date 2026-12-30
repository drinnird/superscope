# Superscope v0.1.8 / Flasher v1.2

## Install source and build

Commit the extracted source contents (including hidden `.github`) to the root of `drinnird/superscope` on `main`, preferably as one commit. Ensure `.github/workflows/superscope-release.yml` and the updated `.github/workflows/companion-lab.yml` replace the old copies. Disable duplicate obsolete release workflows if present. The normal workflow runs on every push to main, on pull requests to main (build only), and via manual dispatch (publish only on main). It runs `sh test.sh`, compiles `tdisplay` using pinned PlatformIO, packages the flash images, and builds/tests the portable Windows flasher. The release job checks SHA-256 and manifest identity, uploads to a draft, then publishes it as a normal release marked latest. GitHub's workflow token needs contents: write for the release job; no personal token is required when repository policies allow this. Previous releases remain available.

## Flash

After Actions shows success, open the existing Windows flasher and refresh its release list if needed. Select the newest compatible release. The tag retains the `superscope-build-<run>-<attempt>` format required by the existing flasher; the release title and device System screen identify firmware 0.1.8. Use Program Flash only if its existing bootloader and partition compatibility checks pass; it preserves NVS and pairing. Full Flash is available when required; do not erase unnecessarily. Source ZIPs cannot be flashed. The release also includes `SuperscopeFlasher-Windows-x64.zip`, `Superscope-Firmware-ESP32.zip`, SHA256 sidecars and `size-report.json`.

## Development build separation

Only the normal `tdisplay` firmware goes to Releases. The companion bench workflow remains manually dispatchable and builds all six targets as Actions artifacts, never Releases. Companion SPP, USB recording and experimental microphone/spectrum diagnostics remain isolated in lab configurations as in Checkpoint I. No functionality or build flags are changed except the version string. Actual ESP32/Windows compilation and publish verification must occur on GitHub; this source package is not a compiled release. Hardware regressions remain possible. Test volume at low level off-ear first; no clinical use.
