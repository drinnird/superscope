# Superscope v0.2.9 - Bluetooth navigation cleanup

Based on v0.2.8. Remove selectable Back rows from Bluetooth, Bluetooth settings, pairing preparation, discovery, saved/forget peer lists and connection progress. Hold DOWN (logical bottom button, respecting existing orientation settings) to return using the existing back handler. Explicit Cancel actions on confirmation screens and Cancel connection remain. Discovery index offsets are updated; empty forget list displays a non-selectable message and does not highlight an empty row. Other settings menus are unchanged.

No change to Bluetooth security, SSP, profile negotiation, reconnect policy, saved bonds, DSP, mic, display controls or Windows flasher v1.2. Release workflow changes are metadata only. The Meta glasses logs show authentication success followed by remote termination before A2DP connection; this release does not attempt to fix that interoperability issue.

Verification: full existing host test script passed; source diff and archive integrity checked. Host tests do not exercise the LCD menu renderer or physical Bluetooth stack. ESP32 compilation via existing GitHub Actions and physical navigation/pairing checks remain pending. Rollback: retain v0.2.8 archive.
