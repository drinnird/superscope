# Superscope v0.2.11 — pairing confirmation order

Owner-requested UI-only change from v0.2.10. After selecting a discovered device, the confirmation screen opens with the first row highlighted:

1. Connect selected (or Probe selected (SDP) when the one-shot diagnostic is armed)
2. Cancel
3. Back

Hold UP selects the highlighted action; hold DOWN returns to discovery. Cancel and Back do not initiate a connection. The same selected-device bounds checks and connection/SDP handling are preserved. Security confirmation, forgetting devices, connection policy, diagnostic options, DSP, settings, flasher v1.2 and release workflow logic are unchanged.

Host regression script passed. Row rendering and activation mapping inspected against the existing cursor reset. ESP32 target compilation and physical menu checks are pending. This does not address the Meta A2DP failure or previously observed shutdown crash. Retain v0.2.10 as the diagnostic baseline; no immediate reflash is required for continued compatibility testing.
