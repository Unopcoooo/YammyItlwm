# C6: IWM STA + LISTENER context-only trial

## Static dependency audit before activation

Reference: retropineaple/ForbiddenItlwm commit
`3e8d16c326018e1fad22afcddf10fc1d2949699a`,
`itlwm/hal_iwx/ItlIwx.cpp` (`awdlCoexListener` and `awdlCoexMacSend`).
This GPL-compatible workflow reference is attributed here and in the new code.
No IWX DMA, station or queue command implementation is copied into IWM.

| Dependency | Reference implementation | First IWM trial |
|---|---|---|
| Existing STA | Associated node, MAC/color, PHY and generation identity | Authorized RUN state, BSSID/node/PHY identity, real MAC0 and Binding facts |
| Extra MAC | LISTENER MAC1 / independent TSF B | Explicit role-2 lease; current qualified MAC1/TSF1 inventory |
| PHY | Shared STA PHY or separate PHY1 | Borrow current STA PHY; **no PHY command or retune** |
| Binding | Preserve STA roster or separate listener Binding | Add/remove only MAC1 using latest authoritative shared roster |
| Station and TX queue | Needed for sync/data; independently owned | **Not created**; no frame submission entry |
| RX/filter | Promiscuous/filter policy and STA isolation | No promiscuous/group/CRC flags; no AWDL delivery |
| Lifecycle | Recheck after each firmware wait; quarantine uncertainty | Existing scoped command guard, receipt ledger and physical-stop revocation |

The offline-parsed exact `iwm-9000-46` declares DYNAMIC_QUOTA bit44; this is
qualification evidence only, not proof of actual context concurrency. The
IWM ABI has LISTENER=2 and existing monitor-mode construction, but its normal
single-MAC helpers use global `ic_opmode`/MAC_ACTIVE and single-node quotas.
The trial **does not call those helpers or change those globals**.

## Only four commands in the successful transaction

1. MAC_CONTEXT_CMD ADD of the reserved LISTENER, independent local address/TSF.
2. BINDING_CONTEXT_CMD MODIFY of the current Binding, keeping STA/other members.
3. BINDING_CONTEXT_CMD MODIFY removing only the listener from the latest roster.
4. MAC_CONTEXT_CMD REMOVE, only after all known Bindings exclude the listener.

Each goes through the original `iwm_send_cmd` and existing real RX/return
observer. MAC needs a correlated empty firmware ACK; Binding needs its actual
zero status. A native return0 alone is insufficient. All command flags, response
allocation sizes and 24/28-byte Binding layouts use IWM definitions. There is no
station/queue allocation, TX/RX data-plane start, PHY modification, ordinary
Wi-Fi disconnect, global reset or AWDL synchronization activation in this entry.

The host initial-absence contract and real command evidence remain distinct.
Passing means acknowledged context/Binding lifecycle and sampled STA continuity;
it is not a firmware enumerate-all result, proof of radio scheduling, AWDL
frames on air, or functional AirDrop coexistence.

## Explicit administrator entry, lifetime and retries

`AWDLListenerContextTrial=1` under `IORegistryEntrySetCFProperties` requests one
transaction. Value2 requests cleanup of that transaction's still-owned lease;
no raw bytes, addresses, IDs, channel or duration are accepted from the caller.
Wrong shape/version, nonadministrator, IWX/non-IWM, inactive/detaching HAL,
exclusive search, scanning/ROC, unknown inventory and protected resources are
refused. HAL, controller, gate and loop are retained across command sleeps.
No startup, timer, Finder or background task calls this entry.

A successful return frees the lease, so repeated trials need no reboot. On
uncertain completion the lease remains quarantined; timeout is not absence.
Cleanup may be retried if facts are still authoritative (for example a proven
not-submitted remove). Ambiguous facts cannot be bypassed using cleanup. A real
physical stop/new firmware image can revoke old leases through the existing
C4 hook; this trial never initiates that reset. It also refuses reentry without
overwriting an in-flight trace. Four trace slots describe the four operations,
not a frame limit or an allowed-trial count. The collector saves old evidence
before a new run or cleanup overwrites the diagnostic trace.

## Evidence retained for success and failure

IORegistry `AWDLListenerContextTrial` stores complete outbound payloads, native
return codes, exact command-ring queue/slot correlation, RX response bytes,
start/end times, generation/DMA values, proof kind, full numeric MAC/TSF/PHY/
Binding ledger snapshots and per-command STA current/next state, interface and
driver flags, association ID and port-valid state. It is local diagnostic data
and contains a locally derived interface address; do not publish raw payloads
without reviewing them.

`tools/listener-context-trial/main.m` is the status/manual control client.
`scripts/run-listener-context-trial.py` requires the intended loaded UUID and
qualified inventory, saves the old state first, checks the gateway and records
continuous gateway probes during/after one transaction. Read-only `--status`
does not send a command. Actual trials are run only after reboot/load validation.

Failures must be described as transport error, firmware status refusal,
uncorrelated/ambiguous completion, stale firmware/DMA/association, or failed
retirement, with the raw evidence. None alone proves that AC9560 firmware cannot
support coexistence.

## Offline validation

Six ASan/UBSan resource groups plus kernel-mode compile, twelve frozen-Beta
regression groups, full Release build, native source/boundary checks and a
standalone control-client build. Tests include repeated reuse, malformed
address, unsupported role, all four ambiguous-command positions, missing
observation despite return0, reentry, STA/PHY changes, latest foreign Binding
members, both Binding ABIs and wrong generation/slot/DMA reply rejection.
The existing IBSS successful path is unchanged outside separately audited
observation/resource-admission hooks. No live result is claimed here.


The runner also requires `--interface en3` (use the actual Wi-Fi interface).
It resolves that interface's IPv4 address and DHCP router, binds both gateway
probes to the interface/source, and saves `network.json`. A wired default route
cannot substitute for Wi-Fi health. Missing interface/address/router aborts
before the trial command.

## Bounded shared control session (action 10)

`listener-context-trial --control-session` is a manual administrator-only
experiment after this generation's successful `--separate` qualification.
It selects channel 6 only, refreshes MCC permission and uses C12's complete
LISTENER power/station/queue lifecycle. A single ticket stays held for four
seconds and at most eight control submissions. Only validated, quarantined RX
attributed to the leased MAC/PHY indices on channel 6 enters its independent follower model.
The optional MAC context mask is diagnostic only; API46 may report it as zero.
A fresh MIF, version and election/sync source are required; absence or stale
metadata does not generate a synthetic master clock or transmit a frame.

The production follower builder emits PSF (243 bytes) and identity MIF (290
bytes), with no DNS/AirDrop service. `BoundedControlSchedule` permits one pending
frame and no catch-up burst. Exact TX replies must match the submitted length,
slot, frame control and epochs; DMA still requires the native mbuf identity.
The final GP2 check refuses full frames older than 2 ms before the doorbell.
Full control submissions skip optional scheduler SRAM snapshots/property copies
on that path; `ControlSession.Records` preserves each constructed frame and its
actual response, timestamps, slot and selected sync source.

The last full advertised horizon is a quiet tail: the session keeps resources
until its deadline instead of removing the PHY immediately after frame eight.
This is a logical channel/lifetime experiment, not proof of exclusive RF
residency or peer protocol acceptance. Those require external cadence evidence.
Existing exclusive session/`ownsRadio` checks are retained.

`ControlSession.Reason`: 1 = STA/permission/epoch withdrawn; 2 = schedule publish
failed; 3 = TX/retirement evidence failed; 4 = interrupted sleep; 5 = no complete
PSF/MIF pair (including no usable sync source). TX error 126 is stale GP2 or
failed final clock/ownership check. A passing session needs both kinds, every
submission completed, ordinary STA current and complete C12 teardown. Timeout
retains outstanding DMA and leases until authoritative completion/physical stop.
No automatic discovery, network registration or startup entry is added.

## Firmware residency for shared control (C14)

Action10 now requires a separate bounded `TIME_EVENT_CMD` lease on the owned
LISTENER MAC before full-frame submission. Up to eight nonfragmented16TU events
use management-TX priority, at most16TU scheduler delay and a4ms remaining-window
guard. A preliminary build only establishes eligibility; after successful START
the code rechecks association/resource ownership and resamples GP2 before building
the actual frame. The descriptor path repeats the residency and timestamp checks.
The original4second/eight-frame and quiet-tail bounds still apply. These events
do not prove residency for every future advertised data window; data is not enabled.

`Residency` retains complete command, native queue/slot response and notification
bytes plus UID/MAC/color and firmware/DMA correlation. `ControlSession.Records`
includes `TimeEventUid`. IWM's existing caller interprets response status0 as
success, while the public API header describes bit0 as success. Neither0nor1
alone grants TX: only the corresponding successful START is authority. Early
START/END, stale/duplicate notifications and failed START are handled explicitly.
Response acceptance or REMOVE acknowledgement alone cannot retire an event.

Reason6 indicates missing/expired residency or failed post-START revalidation.
An END while TX is outstanding closes the session and permits one exact native
queue2-only DROP flush, never a STA queue flush. The flush ACK is recorded but
never frees DMA. A real matching TX completion or the existing authoritative
physical-stop path must retire the descriptor. Event END and station/queue/DMA
retirement are all required before removing the auxiliary MAC/PHY or restoring PS.
Uncertain event ownership stays quarantined. The STA global time-event UID and
`IWM_FLAG_TE_ACTIVE` remain owned by the existing association path.

The collector rejects stale qualification before dispatch, using published
`QualifiedGeneration`/`QualifiedDma` (legacy C13 uses raw command epochs), and
requires a new matching action/attempt plus unchanged firmware/DMA epoch. RF
success, actual airtime accuracy and LISTENER compatibility with this event type
remain hardware acceptance gates, not conclusions from host tests.


## C15 explicit P2P_DEVICE comparison

`--p2p-control-session` selects admin action11. It preserves the original action10 LISTENER path and uses a separate role6 ticket, MAC1/PHY1/Binding1/TSF1, broadcast BSSID and station2 address, GENERAL_PURPOSE station, queue2/VO FIFO3/TID8 and bounded management/action RX filtering. P2P device union is zero (no extended discovery). The current-epoch action5 qualification is an inventory prerequisite; actual role6 MAC/Binding receipts and full station/queue/power ownership must pass inside action11 before any TX. A previous role2 qualification alone never authorizes TX.

The control model still requires actual owned RX/MIF/follower proof, at most8 frames/4s, and matched type9 START with fresh GP2. Completion also requires a conservative host receipt window bound; that bound is not an on-air timestamp. Failed END is recorded as a failure while remaining a terminal event receipt for retirement. On END with pending DMA action11 records one owned scheduler sample before queue2-only DROP; its raw registers do not authorize reclamation. Unknown flush retains the existing quarantine.

External verification now requires `--transaction` and `--window`. Window JSON contains timezone-aware `ready_utc`/`stop_utc`, `remote_minus_local_bounds_s` and `clock_bounds_cover_capture:true` backed by pre/post clock records. The last flag cannot be derived from retrieval-only time. A background SSH launch is not tcpdump readiness. No temporal coverage means invalid_capture_window before content matching.


## C16 receive bootstrap

Action11 now begins bounded receive-only DISCOVERABLE(type4) residency before requiring an initial MIF. Each receive event is fixed128TU, maximum2; eight original type9/16TU TX events remain separately budgeted (10 total event records). All additions use the same native slot/epoch/UID/START-END ownership checks. Type4 can never pass mayTransmit or completionInWindow, even with a successful START. The first valid follower build ends the receive event via the existing REMOVE+END retirement path before requesting a fresh TX event and rebuilding from fresh GP2. Missing/failed START, unavailable MIF, exhausted RX budget or unconfirmed END closes admission; cleanup keeps unknown ownership until END or the existing physical-stop proof. Role2 action10 does not bootstrap.

Per-event Type/DurationTu are published alongside the raw command; the global DurationTu remains the TX policy. Reason7 identifies receive-bootstrap/retirement failure. The runtime test now extracts the actual controlTrial method as well as acquire/wait/retire, runs real MIF construction/model input, and checks no-input, valid-input, failed/missing START, missing END and independent event budgets. Hardware reception and role6 filter semantics still require live validation.


## C17 receive scheduling correction

C16 hardware returned type4 START status0 (not scheduled), no END and no TX. The 128TU receive event had incorrectly inherited TX's nonfragmented/maxDelay16TU policy. C17 follows the Linux v5.4 normal P2P ROC shape for this receive duration: max_frags2, max_delay64TU, type4/128TU, host START/END notifications. Receive-only classification, two-event budget and all TX16TU/nonfragmented guards remain explicit. END wait has a finite bound accounting for the receive fragmentation/delay allowance; a timeout retains ownership. This host bound is not a promise of firmware scheduling.

A matching REMOVE receipt correlates native command slot, UID and MAC; its type field may be sentinel0xffffffff as observed on C16. It never substitutes for END. Failed START and absent END still require existing physical-stop proof before reuse; C17 does not guess-release C16's quarantine. If staging while C16 leases remain, installation is disk-only, records unchanged quarantined trial state, and requires manual reboot before activation.

## C18 integrated preboot review

C17 receive ROC policy (type4/128TU/fragments2/delay64TU) is retained. The
control loop consumes a valid final MIF before asking for another receive
budget; the second RX END and MIF may be delivered in the same gate wake.
Finite RX residency first waits for its real END before sending REMOVE. This
avoids requiring a cancellation-generated END for the normal RX-to-TX handoff;
REMOVE acknowledgment alone still never retires a lease or DMA. Missing END
remains bounded and quarantined. TX type9/16TU and final fresh-GP2 checks stay.
An early-notification buffer overflow remains Uncertain even when the ADD
response later arrives; replay must not erase missing evidence.

Production-method host tests exercise final-MIF/END coalescing, normal
handoff without REMOVE, eight simulated successful completions and cleanup,
and existing missing/failed START, missing END and epoch/ownership refusal.
Simulated completions do not establish firmware scheduling or on-air delivery.
The beta runner now hashes actual headers, test sources and fixtures instead
of an absent build/source directory.

C19: API46 normal fragmented ROC actually returned action0x11 (event START
plus fragment START) and0x22 (event END plus fragment END), both status1.
Parse the host event and host fragment bits as a bitmap. Fragment-only0x10/
0x20 never authorize transmission or retire an event. Unknown bits remain
rejected. Existing type9-only TX authority and END-based retirement stay.

C20: receive observation is a bounded series of up to eight normal RX events,
with new RX starts limited to the first 1.5s of the existing 4s control session.
A failed END remains a recorded failure but terminates its event. A new RX may
follow only a matching real START/END pair; failed/missing START, missing END,
unknown state and changed ownership still stop. Two-event bootstrapping was
not enough to observe MIF in C19. Duration/fragments/delay and TX policy stay.
The trace retains all eight RX plus eight TX events without record recycling.
This is a controlled observation strategy, not a firmware dwell guarantee.

C21 prepares the control object, mbuf and owned bounce mapping before asking
for TX residency. After the successful START, the actual fresh frame replaces
both mbuf and mapped payload at identical length without allocating/remapping;
the descriptor header and evidence use that same frame. The final GP2/role/STA
checks stay mandatory. Errors126/127/128/129/130 distinguish NIC acquisition,
prepared-buffer mismatch, stale timestamp, expired residency and lost owner.
Both finite RX and TX wait for natural END before any cancellation fallback.
Prepared objects retain a call reference across gate sleeps; abort frees only
unpublished buffers, while pending DMA keeps its existing completion/stop path.
Every full control frame now obtains a fresh TX event after memory preparation;
a previous TX event is retired first, so preallocation cannot consume a reused
window. Diagnostic errors126..130 do not relax any final-send gate.

C22 records Reason6 admission exits on the matching event: AdmissionStage
1=START wait,2=NIC access,3=residency gate,4=build gate,5=accepted. Each stores
host sample interval, GP2 and BuildFailure. BuildFailure1..8 identify session,
capacity, sample timing, lease tail, model view, schedule arm, not-due and frame
builder rejection. No values are inferred for old C21 transactions.
A successful START whose opportunity elapsed without any submission, or a
forward slow (>2ms) GP2 sample, may be retired by real END and retried with a
new event inside the existing four-second/eight-TX-event limits. No-DMA status,
current STA/owner and matching START/END are mandatory; unknown/failed START,
missing END, NIC failure, backward clocks and model rejection do not authorize
this recovery. All rejected events retain their raw notifications and stage.

Action 12 (`--p2p-probe`) sends at most one 40-byte diagnostic action frame with no synchronization TLVs. It uses action 11's role 6 resource setup, requires an accepted frame in the open NORMAL ROC fragment and checks residency again before the doorbell. The TX descriptor retains the management lifetime field value 2000. Host completion can arrive past 2 ms. Fragment revocation, event END or the 128 TU whole-event upper bound requests queue 2 DROP while the descriptor is pending. Only a matched response or physical stop can retire DMA. The client archives the submission bytes for independent matching. An action 12 success measures transport only.

## C31 control transport and receive timing evidence

Action 11 now uses the same original-fragment completion lifetime as action 12.
The host 2 ms completion cutoff is removed. The submission-time GP2 freshness
check remains. Revocation and the conservative 128 TU whole-event bound request
one queue 2 DROP while pending. Only a matching response or physical stop retires
DMA. Late success after fragment revocation is still a transport failure.

Each accepted ROC witness retains up to one complete 2304-byte frame, GP2,
receipt time, event UID and fragment. At submission, matching UID/fragment/GP2
freezes that witness into `ControlSession.ReceiveWitness` and the corresponding
control record. Missing or oversized witness bytes produce an empty record,
which cannot support an exact receiver correlation. Reset clears this storage
in place to avoid a large kernel-stack temporary.

`SyncTimingQualified=0` explicitly leaves synchronization timing unqualified.
A successful action 11 measures transport. Peer acceptance and emitted countdown
correctness require independent capture evidence. No fixed delay compensation
is applied by this candidate.

## C32 control submission across fragments

For each action 11 frame, the first fully eligible UID/fragment is recorded as
`DeferredUid`/`DeferredFragment`. The frame waits for a different witnessed
fragment or event. It is built again from current GP2 and the current follower
model before submission. Preparation that crosses another fragment boundary is
discarded and retried before publication. Action 12 keeps its direct probe path.
A new fragment can end early, so this policy is a phase comparison and does not
guarantee any minimum remaining dwell or emitted synchronization accuracy.

NORMAL ROC can use all 16 existing event records. New events stop when the
remaining session cannot accommodate 128 TU plus the builder's existing
self-control horizon. The session remains bounded to four seconds of admission,
eight submitted control frames and one pending descriptor. Missing witnesses,
failed notifications and unknown retirement retain their original refusal and
quarantine semantics. No fixed service delay compensation is introduced.

## C33 START authority for formal control frames

The Linux v5.4 P2P ROC implementation announces ready-on-channel on the matching
START notification (`mvm/time-event.c`, `iwl_mvm_te_handle_notif`). Formal action
11 uses that readiness contract while retaining C32's defer-to-next-fragment
selection. A fresh follower model learned from a real MIF/version is still required, and
the payload must pass the final GP2 freshness check. Waiting for a new RX in the
selected fragment is removed from formal submission and completion. The
receive-first requirement stays enabled for action 12.

`ManagementTx.ResidencyReceiveRequired` records the submitted descriptor's
policy, including during asynchronous revocation/completion. Each control record
also exports `ResidencyFragment` and `ResidencyReceiveRequired`. Matching UID,
fragment START, END/revocation, failures, notification overflow, ownership and
DMA epoch checks still apply. A GP2 preceding the current fragment START cannot
authorize submission, including in the START-authorized path.

`ReceiveWitness` is an actual archived receive reference. For formal frames it
may precede the submission fragment. UID/fragment zero identifies an accepted
home-channel MIF reference. Its recorded origin must be used when correlating
the receiver capture. An empty record is not independent receive evidence.
`SyncTimingQualified` remains zero pending OTA timing/peer acceptance checks.

Reference https://github.com/torvalds/linux/blob/v5.4/drivers/net/wireless/intel/iwlwifi/mvm/time-event.c

## C34 first queue service and bounded completion

Formal action 11 first completes one 40-byte probe on the same owned q2/FIFO3
queue after the follower model is available. The probe has no synchronization
TLVs. It uses the matched fragment START/END and descriptor retirement contract.
Only a successful matched completion and reclaimed DMA permit formal frames.
There is one attempt, with no warmup retry. Action 12 and the role 2 action 10
route keep their existing behavior.

After warmup, the old construction plan is cleared. Formal frames are rebuilt
from current GP2 and deferred to a fresh fragment. `WarmupProbe` preserves the
probe frame, response, UID/fragment, receive reference and timestamps separately
from `Records`. `WarmupPassed` is not a formal-frame count or synchronization
qualification. This is an empirical queue-service candidate, not a fixed delay
compensation or a demonstrated firmware-internal diagnosis.

A failed fragment END after a successful event START can precede EVENT_END.
The worker now waits for actual event retirement before opening another ROC.
It keeps the failed notifications in the event record. Missing END, failed START,
malformed/overflowed lifecycle evidence and pending DMA retain failure semantics.

`StopReason` records 1 for session-time limit, 2 for receive-event limit and 3
for the formal-frame limit. Graceful budget completion uses the existing minimum
of two successful frames, both PSF and MIF, every published frame completed, and
safe resource retirement. A fragment/transport failure is not reclassified as
budget completion. `Reason=10` reports warmup failure. The formal budget remains
eight frames, plus the separately recorded single probe. SyncTimingQualified
remains zero until independent OTA and peer acceptance validation.


## C35 warmup event scope and START diagnostics

The single action11 role6 40-byte untimed warmup remains submitted only in a witnessed successful open NORMAL ROC fragment. Its pending lifetime and completion use the same UID and complete event, allowing successful fragment gaps and the next fragment. It still fails on whole END, failed notifications, malformed/overflowed fragment evidence, changed ownership/generation/DMA, or the existing 128TU event bound. Formal PSF/MIF and action12 retain original-fragment checks. No extra retry, queue lifetime change, or fixed delay compensation is added. WarmupProbe and ManagementTx export ResidencyEventScope, and warmup success requires the recorded scope.

Each ROC preserves StartWaitReason, StartWaitNs, StartWaitPhase, StartWaitStationReasons and StartWaitSleepResult before teardown can change the event. Reasons are 0 unattempted, 1 started, 2 resource/epoch invalid, 3 STA rejected, 4 uncertain lifecycle, 5 failed notification, 6 unexpected sleep result, 7 bounded wait expired, 8 event retired before observing a usable START, and 9 ADD transaction rejected. Retirement waits do not overwrite START diagnostics. Reason7 at the control-session level remains a failure until the actual underlying branch is known.

## C36 dedicated management windows after warmup

Keep the role6 NORMAL ROC receive/bootstrap and one event-scoped warmup. After warmup success, retire its actual event before preparing a formal descriptor. A formal PSF/MIF requests the existing type9 management ROC with 16TU duration and max_frags0, waits for the matching successful START, then samples GP2 and rebuilds the mapped frame before the doorbell. Scope2 records its complete, nonfragmented management-event authority even when UID is zero and fragment serial is zero. Scope1 remains the NORMAL warmup. Original-fragment legacy probes remain scope0.

Both whole-event deadlines and completion validation use the actual requested duration. END, failed/malformed fragment notifications, wrong UID/generation/DMA and missing retirement still revoke or quarantine. An unexpected fragment notification for type9 cannot grant transmit authority. No ACK-based DMA release, new timeout constant, fixed latency compensation, or changed queue/rate/lifetime parameter is introduced.

RX and TX events share the existing 16-record capacity, with at most eight type9 requests and eight formal frames within four seconds. After warmup, refresh NORMAL RX only when the sync model is unavailable, rather than reserving a long RX event after every frame. If a fresh source is lost while waiting for management START, retire the unsubmitted window before refreshing. StopReason4 records exhaustion of the existing transmit-event budget. A bounded stop is successful only with both PSF/MIF and matching successful completion of every published frame. Failed START, missing END and pending DMA retain failure semantics.


## C37 definite management START refusal recovery

An action11 management window with no successful START can be retired and rescheduled only before any frame publication or descriptor submission, in the live warmed session. Require the original validated ADD receipt, matching failed START and real whole END, current owner/generation/DMA and STA, no malformed/overflowed notifications, no REMOVE-based cancellation, and no physical-stop substitution. Missing/ambiguous END stays a failure. No rejected window grants TX or advances the PSF/MIF schedule.

Recovered refusals consume the existing eight-management-event and sixteen-total-event budgets inside the four-second session. Every later frame still requires its own new successful START and fresh GP2 build. All refused windows stay in the raw records. StartRefusals, RecoveredStartRefusals and RecoveryReason2 distinguish admission refusal retirement from ordinary unused started-window retirement. Exhausting all requests without PSF/MIF remains failure. No duration, guard, sleep, queue, firmware or success criterion is changed.

## C38 warmup starts in a new NORMAL event

C37 live attempts both deferred from fragment1 into fragment2 of the same NORMAL event, leaving only about 28ms before the complete END. The 40-byte cold-queue warmup then reached END and was dropped. Record warmup eligibility even during a gap, defer across the whole UID, and admit only an open first fragment of a later known-UID event. UID zero remains valid. A late second fragment of any later event still cannot grant warmup admission.

Invalidate that eligibility point whenever the source model becomes unavailable, and establish a new point after it becomes valid. Reset deferral metadata after successful warmup so it does not mislabel subsequent dedicated formal frames. This selects an earlier event phase; it does not promise a fixed minimum fragment length or a guaranteed hardware service latency. No time, queue or retry constants change. C37 definite-START-refusal retirement remains intact and has not yet received live coverage because these attempts stopped before it.
