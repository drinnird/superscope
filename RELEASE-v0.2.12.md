# Superscope v0.2.12 - targeted Bluetooth identity experiment

Meta glasses advertise A2DP Sink but repeatedly disconnect after successful authentication; two other headsets stream. Windows connected on a second attempt without explicit numeric confirmation. This is not evidence that numeric confirmation is mandatory.

New local-only Compatibility option: Portable audio CoD, OFF by default. Disconnect first, select to toggle, and allow restart. When enabled, request Audio/Video major class 4, Portable Audio minor class 7 after A2DP initialization. Preserve existing service bits; do not advertise HFP or other new services. Read back major/minor before normal A2DP connection and abort the attempt if the request was not accepted or readback differs. The SDP probe remains independent. Disable the option to restore the SDK default at restart. Menu Back and pairing confirmation order preserved.

Reference: ESP-IDF 4.4.7 GAP API esp_bt_gap_set_cod (after profile initialization), BTstack a2dp_source_demo explicit CoD, Bluetooth SIG Assigned Numbers Audio/Video minor class. The BTstack example uses a different minor class; this experiment uses Portable Audio to describe this device without claiming hands-free capabilities.

Boot reports available SDK AVDT/L2CAP/BTM compile-time trace thresholds. These are configuration indicators, not packet traces. The Arduino framework uses precompiled Bluetooth libraries, so full HCI/security/AVDTP diagnostics cannot be promised by changing app log flags. No raw keys or pairing codes added to serial. No framework or workflow logic change. Shutdown crash remains unresolved separately; no speculative teardown fix in this release.

Test with AVRCP On, SSP comparison Off, SDP Off. Verify a known-good headset first, then disconnect, enable Portable audio CoD, reboot, attempt Meta connection outside the case with phone and PC Bluetooth off. Record boot and connection serial output, including the CoD readback line. Restore Portable audio CoD Off and recheck earbuds. No extra software or flash erase. Host tests do not prove target compilation or hardware behavior.

Host regression script passed; source package verified. Target compilation and hardware tests remain pending. SDK CoD readback is local state, not an over-the-air capture.
