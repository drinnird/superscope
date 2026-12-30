> **Current release v0.2.5:** [Release notes](RELEASE-v0.2.5.md) and [physical MEMS bench checklist](MEMS-BENCH.md). Persistent Low/Medium/High visualization resolution, schema 5 (43 settings), fixed-scale approximately time-aligned pulmonary graphs and standard capture/performance diagnostics. Automatic GitHub releases and Windows flasher retained. Earlier instructions are historical if conflicting.

# Superscope v0.1.9 — efficiency and architecture audit

Current instructions: [RELEASE-v0.1.9.md](RELEASE-v0.1.9.md). See [CODE-AUDIT.md](CODE-AUDIT.md) for the changes, verification, and remaining risks. Automatic normal releases on main and existing Windows flasher v1.2 compatibility are mandatory; release organization is the repository owner's responsibility. The 42 settings, existing controls, default unmuted startup, volume popup, native AVRCP and optional future AGC remain unchanged. No Android app. Research prototype, not clinically validated.

## Historical documentation

> **Current checkpoint I:** See [CHECKPOINT-I.md](CHECKPOINT-I.md). Optional persistent volume popup, explicit unmuted startup, boot button release guard and coalesced native volume commands. Schema 4 (42 settings). Earlier checkpoint/release instructions below are historical; use the bench workflow only.

> **Current checkpoint H:** See [CHECKPOINT-H.md](CHECKPOINT-H.md) for revised controls and smooth AVRCP transitions. Earlier instructions are historical where they conflict. Build using the experimental GitHub Actions workflow, not the historical release workflow.

> **Checkpoint F (current development):** See [CHECKPOINT-F.md](CHECKPOINT-F.md) for the raw PCM recording bench. New `tdisplay_record_lab` target only; no Android app or live SPP recording. Existing release and earlier checkpoint descriptions are historical. Target and hardware verification pending.

> **Checkpoint D status:** [CHECKPOINT-D.md](CHECKPOINT-D.md) is the current development guide. Historical release and Checkpoint C descriptions below are retained for context. Experimental live SPP source is now wired in the separate `tdisplay_spp_lab` environment; not compiled or hardware verified. No Android app.

> Development checkpoint C: see [CHECKPOINT-C.md](CHECKPOINT-C.md) for current status. The release documentation below describes v0.1.6 unless otherwise noted. Optional AGC is now planned (OFF by default), not implemented.

# Superscope device API v1 — integration contract

## Single authority and synchronization
Device settings remain the ESP32's source of truth. The phone is a client, not a second authoritative settings database. v0.1.6 routes live physical/menu edits through the validated main-task apply adapter that a future remote dispatcher will call. Confirmation-only and action-only controls still use existing local handlers; their mutations are observed. No SPP endpoint exists yet. Manual gain persists across startup/reconnect (no AGC); listening output ramps from zero on stream start. Global requested listening volume, notification scale, volume method and software curve are persisted separately. AVRCP can synchronize native earbud volume; confirmed volume is read-only telemetry.

`settings-schema.json` enumerates 43 scalar values including five each for gain, HP and LP. JSON booleans must be real booleans, integers must be exact integers within range; reject duplicates, unknown keys and nonfinite/fractional values. Menu choices describe current menu increments; the typed backend currently accepts any integer in the indicated range. Gain cannot exceed ceiling; lowering ceiling clamps untouched gains and rejects contradictory explicit edits. Session mute and test are not persisted. BT/mic changes require local confirmation and reboot; enabling mic must preserve the existing disable-demo behavior. Test loop changes must use an action with stream/mute checks. Fixed settings and diagnostics are read-only. Status telemetry is not part of the settings revision; send as a separate state stream. Future schema descriptors must be advertised only when actually supported, and the UI should disable unavailable controls.

Schema version 2 adds `volume_pct` (0–100, default 20) and `notification_volume_pct` (0–50, default 30); gain fields allow 0–60 dB subject to the user ceiling (default 24). Firmware stores these in NVS `volpct` and `notifpct`, preserving existing gain and bond keys. No automatic gain control. Notification level 30 reproduces the original peak; 0 suppresses audible notifications. Listening volume 100 is unity digital scaling, not an earbud absolute-volume command. The test loop uses a fixed reference gain, independent of the mode gain.

## Wire protocol
Classic SPP/RFCOMM, authenticated and explicitly approved phone, separate from A2DP earbuds. Keep Wi-Fi radio off and BLE disabled. Use existing SS v1 10-byte little-endian frame header and max 2048-byte payload; see previous handoff for framing and audio data. No remote interface until secure pairing and authorization work. Main task owns settings; Bluetooth callback only enqueues bounded requests. SPP writer must wait for completion and congestion clearance, with bounded queues and A2DP prioritized. Reference: https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/bluetooth/esp_spp.html

Proposed JSON messages (not a live endpoint):
```
{"op":"hello","protocol":1}
{"op":"get_schema","page":0}
{"op":"get_state"}
{"op":"set","boot_session":"<current token>","if_rev":12,"values":{"mode":1,"gain_db.1":20,"idle_minutes":7,"volume_pct":35}}
{"op":"action","name":"reconnect_earbuds"}
{"op":"record_start","source":"raw_mono","rate":24000}
{"op":"record_stop","session":37}
```
Use stable dotted scalar keys above; this replaces the earlier gain-array SET example (array convenience may be added in a future compatible version). Mode IDs: 0 cardiac, 1 pulmonary, 2 bowel, 3 vascular, 4 wideband. HELLO supplies protocol and schema versions, per-boot random session token, firmware version, supported capabilities, schema page count and recording formats. GET_SCHEMA returns paged descriptors under frame limit; clients cache by version but verify firmware capability changes. GET_STATE returns current values and revision; split status and settings into bounded frames if needed. SET checks current boot token and revision before validation; every accepted change updates state and returns actual applied values (or instructs immediate GET_STATE). No-op does not increment revision. Local settings changes push unsolicited state events; refresh after reconnect; revisions scoped to boot/session, not durable across reboot. Control reply echoes frame request ID. Use `STALE_REV`, `STALE_SESSION`, `UNKNOWN_FIELD`, `DUPLICATE_FIELD`, `INVALID_VALUE`, `CONFIRM_REQUIRED`, `USE_ACTION`, `BUSY`, `UNSUPPORTED`, `UNAUTHORIZED` errors. Reject entire invalid transaction. No raw NVS, memory, file or shell operations.

## Action and safety gates
Action catalog in schema is design coverage, not an implemented dispatcher. Map actions to existing firmware operations: start/stop discovery; select only a current discovery result with local approval; reconnect/disconnect; forget saved earbud only after disconnect and local approval; chime and loop honor mute and stream state; restore selected mode filter; power off uses normal 10-second warning; reboot and factory reset require local confirmation. No automatic bond deletion. Keep app identity independent from earbud allowlist; phone pairing is local and time-limited. Do not let app disable its own transport or activate mic without an on-device confirmation. Physical press remains sole inactivity cancellation/reset policy; no remote edits during warning/sleep/wake guard. A phone cannot wake deep sleep. Do not let recording keep awake without a separate approved policy. Return diagnostics but never send sensitive pairing keys, audio or patient metadata to logs.

## Recording API
Only an explicit app request starts recording. Source options raw microphone pre-filter/pre-gain; filtered pre-output; processed optional later. 24 kHz mono PCM16 LE proposed, 384 kbps payload, 20 ms chunks (960 bytes plus metadata). Use anti-alias resampling from actual acquisition rate. Session ID and sample indices, explicit format, drop counters and end reason; preserve and flag missing ranges. No notification beeps/test audio in real recording; synthetic test explicitly labeled. RAM queue only; phone owns WAV, storage, playback, sharing and export. Stop on sleep/disconnect; no automatic restart. A2DP remains independent and higher priority. If SPP throughput fails, evaluate negotiated lower sample rate with narrower bandwidth or lossless compression; don't silently downgrade. No phone app or live recording implementation in this package.

## Acceptance gates
1. Host tests for schema and all live edits, then build candidate on exact SDK with existing flasher untouched. Verify local UI, NVS, sleep/wake, gain safety and reconnect regressions.
2. Live local setters now use the common control layer; implement authenticated action confirmation tokens, session IDs, dispatcher and status events. Add tests for every field/action, JSON malformed input, pagination/frame bounds, stale sessions and revisions, remote/local conflicts, flash write batching and denied access.
3. Authenticated SPP service on shared Bluetooth controller; independently approve phone, reject unknown clients; verify two remote devices, heap/stack, throughput, latency, power and reconnection, including deep sleep. Add logging of SPP status, auth, congestion, queue drops and counters without sensitive content.
4. Synthetic recording stream and known sample verification, then microphone capture and A2DP concurrent stress tests. Verify settings changes reflected in device, client and recording metadata. Build Android app only when authorized.


### v0.1.6 volume method extension (schema version 3)

- `volume_method`: 0 Auto, 1 Native, 2 Software. Auto/Native require a capability and accepted command; otherwise fallback. Native retry from software requires a new A2DP connection.
- `software_volume_curve`: 0 linear, 1 dB (-40 dB range). Has no effect when native is active.
- `volume_pct`: requested 0–100. The peer may quantize, so confirmed volume is separate. Independent peer change notifications update the local setting/revision without triggering a command echo.
- Read-only diagnostics: `active_volume_method` (Offline/Checking/AVRCP/Software), `avrcp_volume_capability` (unknown/yes/no), `avrcp_status`, `confirmed_earbud_volume_pct` (unknown if not confirmed), `volume_command_pending`. These are local firmware state, not yet serialized onto SPP.
- No change to recording taps; future PCM recording must bypass listening volume and notification audio. Zero listening volume gates all playback; warning popup remains available. Native volume applies to all audio at the sink; independent notification scaling cannot override sink volume.

## Checkpoint E compatibility

No wire protocol or 41-field schema changes. Microphone lab reads the same mode, wideband, manual gain and filter settings as the existing firmware; local confirmation still required for mic enable. Diagnostics are USB serial only for now, not new remote fields. Recording and AGC remain unsupported.

## Checkpoint F recording wire extension (USB bench only)

See [CHECKPOINT-F.md](CHECKPOINT-F.md) for binary Audio/End payloads, session indices, fault semantics and USB-only Base64/CRC wrapper. No SPP endpoint change: `record_start`/`record_stop` remain unsupported and HELLO still advertises `recording:false`. Future SPP must negotiate sample rate/source and use the bounded queue with authorized sessions and control-priority transmission.


## Checkpoint G

No schema or wire changes. Mic startup readiness and RTC clock-stop are internal lifecycle changes. Spectrum lab is local and experimental; do not advertise it as a remote feature. Android application remains deferred.

## Checkpoint H playback compatibility

No schema or protocol changes. Remote volume edits use the same revised transition policy as local taps. Native output returns to unity after accepted response; transient nonzero attenuation is based on requested versus confirmed/possibly in-flight wire values, not a calibrated earbud gain curve. Initial negotiation and explicit mute remain silent; zero volume ramps local playback/notifications to silence. Recording and analysis are unchanged.

## Checkpoint I — schema version 4

`volume_popup` is a live persistent boolean, default true if the NVS key `volpopup` is absent. It controls the local home overlay only; volume footer and audio are independent. App clients discover it via schema page 6 (zero-based), and may read/write via the existing authenticated endpoint in the SPP lab. Mute is session-only, default false on every boot, with no NVS restore. Protocol version remains 1. Requested volume remains authoritative while a local edit is queued or pending; the confirmed peer value may temporarily differ. No AGC or Android app implemented.

### Schema 5 addition
`visual_resolution`: persistent integer 0=Low, 1=Medium (default), 2=High. Live settings policy; rendering only, no listening or detection algorithm change. Previous indices unchanged.
