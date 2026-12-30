> **Current checkpoint I:** See [CHECKPOINT-I.md](CHECKPOINT-I.md). Optional persistent volume popup, explicit unmuted startup, boot button release guard and coalesced native volume commands. Schema 4 (42 settings). Earlier checkpoint/release instructions below are historical; use the bench workflow only.

> **Current checkpoint H:** See [CHECKPOINT-H.md](CHECKPOINT-H.md) for revised controls and smooth AVRCP transitions. Earlier instructions are historical where they conflict. Build using the experimental GitHub Actions workflow, not the historical release workflow.

> **Checkpoint D status:** [CHECKPOINT-D.md](CHECKPOINT-D.md) is the current development guide. Historical release and Checkpoint C descriptions below are retained for context. Experimental live SPP source is now wired in the separate `tdisplay_spp_lab` environment; not compiled or hardware verified. No Android app.

# Superscope v0.1.6 - Bluetooth volume acceptance checklist

This release is source only. Use GitHub Actions; flash with Program Flash only if layout matches. Retain pairing. Start with earbuds off-ear, mic disabled, gain unchanged, low listening volume. Never test maximum volume in-ear; -12 dBFS is a digital limit, not a calibrated acoustic limit.

1. Capture complete 115200-baud boot log, including `[AVRCP] controller init`, link, features, capabilities, volume request, response, and active method or fallback. Verify A2DP connection and chime; Wi-Fi remains initialized/OFF. Note free heap and queue drops.
2. Settings > Audio > Volume method should default Auto on upgrade. Check Volume active, and Diagnostics > AVRCP capability/status/Earbud volume/Volume pending. On compatible earbuds expect `active=native requested=... confirmed=...`; otherwise `software fallback: ...`. Native mode does not apply user digital attenuation on top of the hardware level.
3. Enable continuous test loop; listen off-ear at 5%, 10%, 20%, and modest higher settings. Compare requested with actual confirmed percentages (earbuds may quantize). Check zero/mute, rapid changes, both earbuds, mode and menu transitions, and no sudden bursts. Use earbud controls to test changed notifications and LCD synchronization. Avoid assuming the percentage is dB SPL.
4. Switch to Software, check linear and dB curve (dB is quieter at midrange); restore Auto and disconnect/reconnect to retry native. Software does not set the earbud volume and may inherit its last internal level. Test an unsupported device if available; ensure the capability/response wait is bounded and A2DP still streams.
5. Verify manual gain remains independent of test volume and persists. Check manual power-down, warning overlay, consumed cancellation press, wake both buttons, reconnection, and volume restoration. Alerts are silent at zero or mute; native receiver level affects all audio. Confirm a different newly selected peer begins at no more than 20%.
6. Check serial log for timeout, unexpected response, capability rejection, missed events, heap or resets. Return full log if something fails; no need to erase. Roll back to v0.1.5 if needed.

## Technical references

- Espressif IDF 4.4.7 AVRCP API: https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/bluetooth/esp_avrc.html
- Pinned header: https://github.com/espressif/esp-idf/blob/v4.4.7/components/bt/host/bluedroid/api/include/api/esp_avrc_api.h
- Native/software architectural reference: https://github.com/arkq/bluez-alsa

No external project source copied. The host tests cover policy/mapping/ramp, not Bluetooth interoperability or acoustics. Future Android SPP integration remains deferred to its firmware milestone; no Android app source.

## Checkpoint I regression

Disable Settings > Display > Volume popup, return home, verify waveform remains visible and footer updates by 5%. Restart/wake and verify popup preference persists; enable it again and verify the one-second overlay. Deliberately mute, restart and verify Mute is Off (zero saved volume remains zero). Test rapid single taps at a modest level off-ear; collect `[AVRCP]` command/response counts and underruns. Native sends after 120 ms of quiet or a 350 ms burst, at least 180 ms apart except initial negotiation or zero. Outstanding replies can extend the delay. Compare Software mode if any pop remains; restore Auto and reconnect afterward.
