# Native command evidence for shared MAC resources (C3)

C2 required a four-byte success status for every authoritative MAC fact. That
was too strict: Linux v5.4 `iwl_mvm_mac_ctxt_send_cmd` sends MAC_CONTEXT_CMD through
the ordinary synchronous command path, without requesting a status payload.
Local IWM `iwm_notif_intr` calls `iwm_cmd_done` on a handled direct firmware reply;
`iwm_send_cmd` waits on that physical command slot. The old observer retained the
native return but not the reply-header evidence needed to qualify that return.

Sources: Linux v5.4
[mac-ctxt.c](https://github.com/torvalds/linux/blob/v5.4/drivers/net/wireless/intel/iwlwifi/mvm/mac-ctxt.c),
[pcie/tx.c](https://github.com/torvalds/linux/blob/v5.4/drivers/net/wireless/intel/iwlwifi/pcie/tx.c),
and this tree's `hal_iwm/{phy,rx}.cpp`.

## Verified firmware ACK

C3 passively records direct replies immediately before the existing
`iwm_cmd_done`. It correlates MAC/PHY command ID, physical command queue/slot,
resource receipt, driver generation and DMA epoch. The native slot must still
be pending. Only a correctly sized empty legacy reply, with zero flags and no
CMD_FAILED flag, can qualify as `Completion::FirmwareAck`; the synchronous
native call must also return without error. Missing, duplicate within the
observation window, mismatched, async or stale evidence cannot qualify.

This is distinct from a bare native return and from an explicit status payload.
Binding continues to require its valid zero-status response; an empty ACK cannot
make a Binding authoritative. The shared MAC reservation/retirement core accepts
a verified MAC ACK as authoritative command completion, without inventing a
four-byte response requirement. It still refuses unknown resources.

The recorder has 256 entries because the physical IWM command ring has 256 slots,
checked at compile time. This imposes no frame, experiment or boot-attempt budget.
It relies on the native firmware command-ring response contract; it cannot
identify a byte-identical spurious firmware response after a full slot reuse if
the protocol supplies no additional sequence identifier.

## Startup witness

Read-only hooks observe the existing INIT stop and regular runtime ALIVE path.
The stop stamp requires bus mastering off; the ready stamp requires bus mastering
on, valid regular-image ALIVE state, unchanged driver/DMA/observation epochs, and
no intervening resource command or malformed resource decode. The stamp is revoked
on invalidation. Capturing it uses the driver's existing command gate.

`ImageStartupWitnessed` records only that initialization observation. It does not
enumerate firmware contexts, initialize absent/free facts, bypass reservations
or prove RF concurrency. An unused MAC remains unknown until an actual absence
evidence policy is implemented and justified for the native firmware lifecycle.

## Diagnostic fields and compatibility

The existing numeric `CoexistenceResources` dictionary gains `FirmwareAckCount`,
`NativeOnlyCount`, last reply command/bytes/flags, MAC/PHY authoritative masks and
`ImageStartupWitnessed`. No payload, address, pointer or account data is exposed.
The collector supports the appended numeric fields without changing its version.

No native command payload, flags, return value, wakeup, DMA ownership or release
path is changed. Source comparison covers all five touched native files after
removing exactly the observation hooks. The normal/exclusive permits remain in
place. There is no shared-resource reservation or RF activation entry point yet;
this candidate supplies evidence for that subsequent integration.

## Offline validation and limits

`scripts/test-coexistence-observation.py` runs four ASan/UBSan groups and the
compile-only kernel contract. The actual observer and image adapters are included
with extracted native IWM ABI declarations. Tests cover error/async/truncated or
nonempty replies, command/slot mismatch, duplicate and stale replies, native-only
return refusal, verified-ACK MAC retirement, Binding status separation and
stop/ALIVE epoch/health checks. Startup witness tests confirm no free resources
are manufactured. Full Release kext build and the existing Beta regression checks
are recorded separately in the private C3 archive.

Live reply shape and startup coverage still need verification after loading C3.
Even if both pass, this does not establish STA+IBSS coexistence, queue ownership,
hardware ACK behavior for AWDL data or successful shared AirDrop transfer.
