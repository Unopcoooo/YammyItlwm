# C5 initial inventory qualification (offline, not installed)

Qualified reset-to-regular-image startup on PCI8086:a370/family9000/firmware46.7e3e4b69.0 initializes managed MAC0..3 and Binding0..2 as absent using a separately labelled host initialization contract. This is not firmware enumeration or synthetic REMOVE acknowledgement. PHY/station/queue state is excluded; AUX MAC4 is outside the managed table. Any untracked resource mutation invalidates the baseline.

The kernel-only reservation API requires an established authorized STA, known resource facts and no conflicting lease/scan/teardown. A CPU-only reserve/cancel preflight sends no firmware command and never releases the gate. Unused cancellation is allowed only if no CommandScope was ever entered; scoped resources retain authoritative retirement/reset requirements. Real requests may repeat; the memoized preflight is a diagnostic, not a trial limit.

Five ASan/UBSan groups, kernel-mode compile, twelve Beta regression groups and full Release build passed on 2026-11-12 before development was paused. This candidate has not been installed or live-qualified. C3 DCDF remains the installed observer. See the private C5 build/test artifacts.
