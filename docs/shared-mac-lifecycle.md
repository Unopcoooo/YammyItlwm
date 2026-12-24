# Shared IBSS MAC reservation and local retirement: offline core

`SharedMacResources.hpp` adds controller-local MAC/TSF reservations on top of the
existing `ResourceLedger`. `SharedMacRetirement.hpp` uses the existing
`planBindingEdit` to retire only the reserved IBSS MAC from a borrowed PHY/Binding.
There is no activation entry point or complete native creation/retirement
transport. The C4 candidate adds controller-owned submission guards and a
physical-stop callback; see [shared-mac-runtime-guards.md](shared-mac-runtime-guards.md).
It has not been installed; the running C3 backend remains unchanged.

The first stage is intentionally MAC-only. It does not allocate stations or TX
queues, schedule airtime, change power/PHY configuration or transmit frames.
Those steps need additional ownership evidence and integration before a live
coexistence session can start. Reservation does not itself grant RF permission.

## Reservation and release

- One noncopyable store belongs to each controller's command gate. It prevents
  duplicate MAC IDs (including another color of that ID) and duplicate TSF claims.
- Every MAC must have authoritative settled evidence, the proposed MAC must be
  confirmed absent, and all Bindings must be known. An unknown or native-only
  completion cannot establish a free resource. Existing Binding members must
  match the observed MAC identities.

MAC evidence may be an explicit success status or the C3 verified firmware ACK;
it need not contain a four-byte status payload. See
[`coexistence-command-evidence.md`](coexistence-command-evidence.md). Binding
still requires its protocol status, and native return alone remains insufficient.
- Tickets carry a serial, driver generation, DMA epoch, observation epoch,
  borrowed PHY revision and identities/colors. A same-generation observation
  reset also revokes the ticket's eligibility. Stale tickets cannot release a
  later reservation, and deadlines do not release uncertain resources.
- Successful local release requires confirmed MAC absence and no reference to
  that MAC ID in any known Binding. A physical-stop fallback requires an actual
  firmware halt/reset and DMA-quiescence proof from the future native adapter;
  incrementing an epoch or passing a timer is insufficient. It never starts a
  reset itself or marks a new firmware inventory free automatically.

## Local retirement

The future transport must atomically close admission for this ticket and prove
there are no data stations, queues or DMA resources belonging to it. Until that
proof exists, the core waits while retaining ownership. Each command wait may
release the gate, so identity/epoch checks and the no-data proof are repeated
after the wait.

Retirement reads the **latest** Binding roster, removes only the reserved MAC,
and sends MODIFY while other members remain. It sends REMOVE only for the final
member. It never restores an old roster, removes the borrowed PHY, changes global
power settings or resets ordinary Wi-Fi. The command encoder uses actual native
structures and supports the 24/28-byte Binding layouts, with incompatible LMAC
or size rejected. After detachment, it rechecks every Binding before MAC removal.

`SharedReply::NotSubmitted` must mean the native adapter proved no publication
or side effect, and permits a retry with ownership retained. A failed ioctl or
timeout is not such proof. `Accepted` additionally requires authoritative
post-command ledger evidence. Missing, native-only, interleaved or ambiguous
evidence quarantines the session; no automatic rollback/free is guessed.

## Current evidence and remaining integration

C1 has observed MAC0/TSF0 and Binding0 on PHY0/channel36. Its other MACs remain
unknown and its MAC/PHY completions are not explicit firmware acceptance. The
new reservation core correctly refuses this inventory. The tests model stronger
evidence to exercise success paths; they do not claim that such evidence has
already been obtained from AC9560 firmware.

Before live activation, add the evidence provider for the actual firmware image,
route native mutations through the single controller-owned reservation store,
implement and verify the transport and stop proofs, and validate the complete
channel definition and regulatory eligibility. Data queue allocation and DMA
retirement remain separate work; the current Peer queue pool 10..17 overlaps
ordinary STA aggregation queues and cannot be reused unchanged.

## Offline checks

```sh
python3 scripts/test-coexistence-observation.py
python3 scripts/check-coexistence-native-delta.py
```

The first now runs four ASan/UBSan groups using production headers and declarations
extracted from the native IWM ABI, then explicitly instantiates the new core in
a kernel-mode compile with exceptions/RTTI disabled. This compile-only transport
has no device implementation. It is not a linked or installed new kext.

Coverage includes duplicate claims, TSF collision, stale/ABA tickets, observation
reset within a generation, unknown/C1-style inventory refusal, latest-roster
preservation, reentrant waits, 24/28-byte layouts, no-publication retry, unexpected
Binding references, changed PHY/role, missing/weak observation, DMA/admission
guards and idempotent completion. The source comparison confirms the four native
command/reset files still differ from frozen Beta only by C1 observation hooks.
