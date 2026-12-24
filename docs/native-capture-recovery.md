# Native Mac capture recovery

The fixed-channel monitor capture disassociates en0. An awdl0 IP capture does not; these are different capture contracts. Keep the existing bounded c20-capture binary and its actual capture window evidence.

Use native-capture-rejoin.py as the canonical entry. It validates bounded stdin JSON and dispatches to native-gui-capture-rejoin.py. Deploy both beside AWDL Capture Recovery.app and c20-capture under the native console user's awdl-diagnostics directory. The app is built from tools/native-rejoin-app.m with AppKit, CoreLocation, CoreWLAN and Security, then signed. Keep the validated app binary fixed across driver candidates.

Initialize once using --configure with a fresh --output path. The application requests Location Services for the CoreWLAN network identity and reads the current System-keychain Wi-Fi credential with system consent. It creates its own encrypted generic-password item: service org.unopco.awdl.capture-recovery, account equal to the SSID. The creating app receives keychain access. There is no expiry timer, plaintext credential file, temporary credential daemon or Terminal-based credential relay. Reconfigure when the network credential changes. The application must remain signed and unchanged; rebuilding it may require macOS consent again.

Stdin remains a JSON object with ssid, gateway and the non-secret password marker "application-keychain" for compatibility. The password marker is never used to associate. The app retrieves the actual credential internally; the root capture supervisor never reads the saved Wi-Fi password.

Before any capture, the GUI app must resolve the current SSID and BSSID and retain that exact network object. Do not select the strongest same-name BSS: the reference network advertises both channel 6 and channel 36. An unavailable original identity or app-keychain item aborts before capture. The supervisor passes metadata through a mode-0600 FIFO and waits for app readiness. On capture completion or capture timeout, it signals the app to reassociate to the retained AP, then independently verifies DHCP and a gateway probe bound to en0 and its source address. All stages remain bounded and produce non-secret JSON.

run-paired-control-trial.py waits for the recovery app's actual ready state before acknowledging launch and starting the remote clock witness. That acknowledgement still does not assert tcpdump READY; independently check capture window coverage after retrieval. Supply --identity-file and --known-hosts-file when running under sudo so a fresh SSH connection can authenticate after monitor mode kills the old master. Never equate an expired SSH master or authentication failure with a disconnected Wi-Fi interface.

The elevated SSH PTY disables canonical input before receiving the launcher: macOS otherwise truncates launcher lines exceeding 1024 bytes. A missing launch acknowledgement still prevents driver submission until the actual remote state has been inspected.

The user-facing completion condition is a successful capture, verified association to the original AP, an en0/source-bound gateway probe, a new authenticated SSH connection and verified retrieval of the capture. A recover-only test or successful power command alone does not satisfy it.
