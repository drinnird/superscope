# Superscope Windows flasher

Portable Windows x64 application adapted from the supplied Gaggia v1.1.1 compact console. Extract the entire release ZIP and run `SuperscopeFlasher.exe`. .NET 10 Desktop Runtime and Espressif esptool 4.9.0 are bundled by CI; no local compiler, Python, Arduino or .NET installation is required. A USB-UART driver may still be necessary if Windows does not recognize the board.

At launch, it checks public `drinnird/superscope` releases, selects and downloads the newest compatible firmware package. Check firmware releases refreshes the list; Download loads the selected release. Flash ESP32 always requires explicit confirmation. Local firmware ZIPs are accepted after structural and per-image hash checks, but their origin is not authenticated. Online packages additionally require the GitHub SHA-256 digest and matching build identity. Source archives, Gaggia packages, Windows flasher ZIPs, drafts and prereleases are not accepted.

Connect only the original ESP32 T-Display with 4 MB flash using USB-C. Select COM port and Flash ESP32. Preserve user data is off by default for initial installation; it requires exact bootloader/partition-table match when selected. Normal flash writes four regions and is not a full-chip erase. Erase entire flash is separate and destructive; useful for clearing old settings/bonds if needed. The app checks ESP32 family and flash capacity, not the physical board model. Never flash a connected patient device. Monitor uses 115200 baud. If automatic reset fails, use the board's boot/reset procedure.

Wi-Fi provisioning UI and original serial provisioning implementation are retained; the button is intentionally disabled for this release. Superscope firmware has no provisioning protocol and does not initialize Wi-Fi. Future firmware must implement an appropriate protocol and review the original Gaggia-specific enrollment record/hostname before re-enabling it. No Wi-Fi credentials are sent in this version.

The CI uses `build-windows.ps1 -Portable`; optional legacy compact mode remains in source but is not used or distributed by the supplied workflow.
