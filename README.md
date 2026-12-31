> **Current source v0.2.15:** [Release notes](RELEASE-v0.2.15.md) and [physical MEMS bench checklist](MEMS-BENCH.md). Startup reconnect and media readiness are event-driven; connection/reconnect chimes wait for 850 ms of settled playback readiness. Session-only reconnect pause retained. Windows flasher v1.3 unchanged.

# Superscope v0.2.4 - fixed-scale pulmonary visualization

Current instructions: [RELEASE-v0.2.4.md](RELEASE-v0.2.4.md). Adds a fixed-scale live pulmonary intensity envelope alongside the fixed-color spectrum. Removes pulmonary ACT/Q, A/B duration and direction display; retains internal cycle processing. Automatic releases and Windows flasher retained. Keep synthetic tests until pre-MEMS DSP implementation is complete, then archive separately. Hardware and annotated dataset validation pending.

# Superscope v0.2.0 — initial live acoustic analysis

Current instructions: [RELEASE-v0.2.0.md](RELEASE-v0.2.0.md). Standard firmware now includes cardiac/respiratory periodicity estimates and bowel candidate counts from raw microphone PCM, with fixed analysis bands and bounded features. Synthetic testing only; no clinical validation. Automatic main-branch releases and the existing flasher remain unchanged. The mic remains OFF by default.

# Superscope v0.1.9 — efficiency and architecture audit

Current instructions: [RELEASE-v0.2.15.md](RELEASE-v0.2.15.md). See [CODE-AUDIT.md](CODE-AUDIT.md) for the changes, verification, and remaining risks. Automatic normal releases on main and Windows flasher v1.2 package compatibility are mandatory (v1.3 recommended); release organization is the repository owner's responsibility. The 42 settings, existing controls, default unmuted startup, volume popup, native AVRCP and optional future AGC remain unchanged. No Android app. Research prototype, not clinically validated.

## Historical documentation

> **Checkpoint I CI fix:** Automatic bench builds run on pushes to `main` and `superscope-dev`, or manually through Actions. Six firmware artifacts are produced on successful builds; no release is published. If using an existing repository, ensure the old publishing workflow `.github/workflows/superscope-release.yml` is disabled or removed before committing experimental source. The workflow and packaging script must be in the repository root under `.github/`. Earlier branch restrictions and release instructions below are historical.

> **Current checkpoint I:** See [CHECKPOINT-I.md](CHECKPOINT-I.md). Optional persistent volume popup, explicit unmuted startup, boot button release guard and coalesced native volume commands. Schema 4 (42 settings). Earlier checkpoint/release instructions below are historical; use the bench workflow only.

> **Current checkpoint H:** See [CHECKPOINT-H.md](CHECKPOINT-H.md) for revised controls and smooth AVRCP transitions. Earlier instructions are historical where they conflict. Build using the experimental GitHub Actions workflow, not the historical release workflow.

> **Checkpoint G (current development):** Read [CHECKPOINT-G.md](CHECKPOINT-G.md) first. Clock-stop sleep and raw spectrum lab added; experimental source only. Do not use the historical production upload instructions below for this archive. Use a separate test repo or `superscope-dev` branch, with no active release workflow in the test repo. Six bench targets; no Android app or patient use.

> **Checkpoint F (current development):** See [CHECKPOINT-F.md](CHECKPOINT-F.md) for the raw PCM recording bench. New `tdisplay_record_lab` target only; no Android app or live SPP recording. Existing release and earlier checkpoint descriptions are historical. Target and hardware verification pending.

> **Checkpoint D status:** [CHECKPOINT-D.md](CHECKPOINT-D.md) is the current development guide. Historical release and Checkpoint C descriptions below are retained for context. Experimental live SPP source is now wired in the separate `tdisplay_spp_lab` environment; not compiled or hardware verified. No Android app.

> Development checkpoint C: see [CHECKPOINT-C.md](CHECKPOINT-C.md) for current status. The release documentation below describes v0.1.6 unless otherwise noted. Optional AGC is now planned (OFF by default), not implemented.

# Superscope v0.1.6 / Windows flasher v1.2 — ESP32 acoustic stethoscope prototype

## Build without installing development software

Upload the **contents** of this source archive into the root of `https://github.com/drinnird/superscope` on branch `main`, including `.github/workflows/superscope-release.yml` and `.github/scripts/package_firmware.py`. GitHub's web upload may not include hidden folders; create those two files using Add file > Create new file if necessary. Commit all files. In Actions, select **Superscope build and release**. Every push to main builds and tests firmware on Linux and the portable Windows flasher on Windows; manual Run workflow is also supported. Pull requests build without publishing. A release is published only if both builds succeed. No personal access token needed; workflow grants release job `contents: write`. Enable Actions and allow the repository's workflow token to publish releases if organization settings restrict it.

Open https://github.com/drinnird/superscope/releases/latest after success. Download **SuperscopeFlasher-Windows-x64.zip**, extract it completely and open `SuperscopeFlasher.exe`. The app automatically discovers and downloads the latest compatible firmware. Optional manual firmware ZIP: **Superscope-Firmware-ESP32.zip**. SHA-256 sidecars are also published. Do not flash the source ZIP or flasher ZIP.

Connect original LilyGO T-Display ESP32 (not S3), select the COM port, click Program Flash for a compatible installed system (Full Flash for initial installation) and confirm. No mic is needed. Wi-Fi driver initialized and radio stopped, Bluetooth Classic on, initial discovery automatic, mic disabled by default, labeled demo UI. Hold both buttons to open settings; in Checkpoint H tap up/down for listening volume and hold up/down to cycle modes once. Flashing requires a USB data cable; Windows may require a USB-UART driver. The initial update does not erase existing NVS unless you explicitly use Erase entire flash or Erase & Flash. Preserve setting requires a compatible existing layout.

## v0.1.6 — AVRCP volume control (current source candidate)

- Settings > Audio > Volume method: Auto (default), Native, Software. Auto/Native attempt AVRCP volume after the selected A2DP peer advertises volume-change notification support. Software mode never sends absolute-volume commands. Native preference falls back on unsupported devices rather than disabling listening.
- A2DP startup stays silent while checking native capability and awaiting the first accepted volume response. A 3-second capability wait / 1.5-second command timeout falls back to software; late responses are ignored until a fresh connection. On native success, user-volume PCM attenuation is removed; the fixed -12 dBFS limiter remains. Downward pending native changes gate audio until confirmed. Software fallback may retain the earbuds’ previous internal level. Selecting Software takes effect immediately; to retry native from Software/fallback, reconnect the earbuds.
- Volume buttons still adjust 0–100% in 5% steps. Native maps to 0–127; requested and confirmed values remain separate to allow coarse earbud steps. Earbud-originated changed notifications update the setting without an echo command. Native notifications depend on peer compatibility. Same saved peer restores its volume; a new peer starts at no more than 20%. The last successful peer remains the preferred reconnect target; the saved-device catalog retains up to ten devices.
- Software curve: Linear (default, existing behavior) or dB (-40 dB range). Both use a smooth digital ramp. Zero listening volume and master mute silence all output, including alerts; visual shutdown countdown still works. Native earbud hardware volume affects all audio, including notification loudness; the digital notification level remains separate.
- Diagnostics: preferred/active method, capability, status, confirmed earbud volume, pending command. Serial `[AVRCP]` logs show capabilities, commands, replies, changes and fallback. The home footer has BT/SW markers. No change to gain, filters, power timeout, Wi-Fi or Android deferral.
- Two persistent settings extend the shared backend to 41 fields. See AVRCP-TEST.md. No SPP or Android application has been implemented in this release.

## v0.1.5 — Historical audio and settings changes

- Hold UP/DOWN on the main screen: global digital listening volume 0–100%, 5% steps, smooth ramp and one-second popup. Earbud internal volume is separate; no AVRCP yet. Mute silences listening and notifications.
- Settings > Audio: Gain profile selects the mode without switching the live listening mode; Gain +2 dB / Gain -2 dB adjust that mode's manual gain. Ceiling cycles 12/18/24/30/40/50/60 dB. Default ceiling 24 dB; new installations default +20 dB. Existing manual gain values are retained within ceiling. No AGC; no startup/reconnect gain clamp. Start off-ear with low earbud and device volume; 60 dB is experimental and may cause strong limiting.
- Settings > Audio: Listening volume also cycles in 5% increments; Notification level 0–50%, default 30 reproduces prior beep/chime amplitude. Notification level is independent of listening volume; 0 disables audible warnings even when enabled, while mute suppresses all sound. Fixed -12 dBFS digital ceiling retained; `LIM` footer and diagnostic limiter sample count identify recent limiting, not acoustic SPL.
- Continuous test loop now uses fixed reference tone amplitude, so mode changes/gain edits do not change the test loudness. Test level follows global volume. It remains session-only and stops on disconnect/restart. The actual mic path uses manual gain followed by digital listening level. Notification beeps mix after listening volume and before final limit.
- Persistent `volpct` and `notifpct` keys added. Existing pairing, filters and power preferences untouched. Existing volume is not inferred from legacy gain. First upgrade defaults to 20% volume, 30% notification level. Saved manual gain is preserved instead of repeatedly clamped to 6 dB. Digital listening ramp starts at zero when stream is flushed; this is not a guarantee of safe earbud SPL.
- Standardized 39-field backend (now 41 in v0.1.6) (`include/settings_backend.h`, `settings-schema.json`, `BACKEND-CONTRACT.md`) integrated into live menu and button edits; revision and atomic validation; read-only diagnostics. Action/confirmation handlers remain local. The framed protocol codec is included and tested, but SPP service, JSON dispatch, remote settings and recording are NOT live. No Android app source or APK; no AGC.
- Program Flash from v0.1.4/v0.1.5 if layout compatible; no erase. Existing flasher v1.2 retained. Run GitHub Actions to build actual ESP32 and Windows binaries. Test off-ear: 0/20/50/100% reference loop, switch modes, set gain individually, restart and verify saved values, warning cancellation and power off/reconnect. Host tests are not hardware validation.

## Earlier release changes (historical)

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

## v0.1.4 - Power management and Bluetooth diagnostics

- **Settings > Power**: Auto power off defaults On, inactivity timeout defaults 5 minutes (1-10, one-minute steps; hold UP to cycle, wraps 10 to 1), fixed 10-second warning, warning beeps, reconnect on wake, and Power off now. Preferences are persistent. Power off now uses the same cancellable countdown, with the initiating press consumed.
- Every physical button press/hold in any page resets inactivity. On warning, either button cancels and consumes the entire gesture including release. Audio/streaming/test playback does not reset idle time. Wake presses are consumed. Disable auto power off for longer bench sessions.
- Six quiet 880 Hz beeps (3 + pause + 3) are added to the normal PCM or test melody after listening gain, before the final digital limit, identical on L/R. Mute is respected. No earbud connection means visual warning only. Already buffered Bluetooth audio may continue briefly after cancellation. The beeps are excluded from pre-gain analysis. Off-ear low-volume test recommended.
- After countdown: save preferences, stop microphone task, stop A2DP audio, disconnect, deinitialize the Bluetooth stack, sleep the LCD and hold backlight off, enter ESP32 deep sleep. Bounded waits for stream/disconnect/profile events may add a few seconds after the countdown. Wake via GPIO35 EXT0 or GPIO0 single-pin EXT1 (both active low), then normal boot and automatic reconnect if enabled. GPIO0 is a strapping pin; dual-button wake must be tested on the board. The breakout, regulator, and USB bridge may still draw current; no measured battery-life claim.
- Saved-peer reconnect starts after a 500 ms stabilization interval, with adaptive 1/2/5/10-second retry delays, continuous by default (new retryv2 NVS preference; earlier retry limit intentionally migrated to continuous). Bluetooth > Retry limit can restrict attempts. Connectable but non-discoverable during reconnect; only explicitly selected peer accepted for A2DP, no silent bond deletion. Manual Disconnect cancels retries for this session; selecting a saved device reconnects explicitly. Cold boot and enabled wake start a fresh session; Auto reconnect Off still prevents automatic reconnection. Missing bond is logged, not automatically erased. If auth fails, use Forget saved then Discover devices and pair again only after capturing logs.
- Serial at 115200: timestamped `[BT]` stage calls with free heap and largest block, saved peer address and bond count/list, ACL connection status/reason, authentication status, security request decisions, A2DP connection states and coarse disconnect reason, media state/ACK, retries, inquiry and queue drops. ACL and auth numbers are ESP-IDF status values, not necessarily raw HCI reason codes. MAC addresses are logged; no keys or Wi-Fi credentials. Power logs include timeout, cancellation, shutdown and wake cause. Diagnostics menu shows saved bond, last link event, attempt, connection time, idle seconds, wake cause. Header shows BT TRY/BT RETRY without blocking menus.
- Test with Program Flash, no erase. Capture complete serial startup and several failed attempts if needed. Turn off phone Bluetooth for a controlled test. For power tests use 1 minute or Power off now; check cancellation with both buttons independently, mixed beeps while audio test loops, deep sleep and both wake paths, then reconnect. Test with battery for actual standby current.
- Full ESP32 and Windows builds still require Actions; host tests cover timer boundaries/rollover, retry delay policy, six-beep timing and PCM limiter. The connection policy, wake GPIOs and audio mixing need real-device validation. Existing flasher v1.2 unchanged.

## Checkpoint E (development only)

See [CHECKPOINT-E.md](CHECKPOINT-E.md). New independent `tdisplay_mic_lab` target with portable PCM processing and I2S capture diagnostics; normal and SPP variants remain on D's audio path. Manual bench workflow now builds four variants. Do not upload to main or treat this as a release. No Android app.
