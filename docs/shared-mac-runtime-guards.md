# Shared MAC runtime guards: C4 offline candidate

C3 has been loaded and passively verified on the AC9560. It recorded empty
8-byte MAC replies with zero flags, verified MAC0/three-PHY ACK evidence, and a
regular-image startup witness. Other MACs remain unknown; the startup witness
does not enumerate or manufacture free resources.

C4 connects the reservation rules to the real native submission path. It is
compiled and tested offline, but is not installed and has no allocation or RF
activation entry point.

## Native interception

`iwm_send_cmd` invokes `awdlSharedCommandAllowed` after command-gate routing and
before response-buffer allocation, descriptor/register writes or publication.
With no protected resources the guard permits the existing path. With a lease:

- Reserved MAC/color/TSF mutations require that lease's current thread-bound
  `CommandScope`. The scope reuses the existing `CommandAuthority` primitive and
  survives a synchronous command wait; another thread cannot borrow it.
- An ordinary MAC update cannot take a reserved TSF. Pending, ambiguous or weak
  MAC evidence cannot authorize another mutation.
- Shared Binding edits are checked against the latest authoritative roster.
  The lease owner may add/remove only its own member. Other callers must preserve
  its exact membership and color; they cannot add, drop or move it. A pending
  shared Binding rejects overlapping mutation before publication.
- Borrowed PHY mutations are refused, and a still-bound MAC cannot be removed.
  A MAC-only command scope cannot mutate unrelated resources or send other
  firmware-command types.

Denials return EBUSY before native side effects. Successful calls keep their
original payload, flags and native result. The existing exclusive backend also
refuses admission while shared reservations/scopes are protected, preventing a
new exclusive session from taking an active shared context.

## Physical stop

The existing `iwm_stop_device` path now notifies the resource store **after** its
software processor reset, bus-master disable, RX reset and every TX-ring reset.
The callback rechecks the gate and bus-master state and revokes prior leases
using the new DMA epoch. It does not start a stop/reset or change DMA cleanup.

A scope that is still unwinding cannot submit into the new firmware image. Its
MAC slot cannot be reserved again until scope exit, and its old ticket cannot
release a newer reservation. An unrelated ordinary reinitialization is allowed
after the old leases have been revoked; an orphan scope does not globally block
the new firmware. New reservations still need a new authoritative inventory.

## Tests

```sh
python3 scripts/test-coexistence-observation.py
python3 scripts/check-coexistence-native-delta.py
python3 scripts/check-shared-mac-boundaries.py
python3 scripts/test-awdl-beta.py
```

The production runtime helpers are compiled in the host adapter tests, alongside
the real native ABI declarations. Cases include owner/nonowner/nested scopes,
in-flight MAC and Binding mutations, color/TSF errors, latest membership edits,
off-gate denial, physical-stop proof, stale owner rejection and scope exit/reuse.
The source-boundary check confirms admission precedes native writes and lease
revocation follows the existing physical reset. The native source comparison
isolates the explicit observation/admission hooks; it does **not** claim behavior
is unchanged when a lease is held. Full Release build and Beta regressions are
recorded in the private C4 archive.

## Remaining work before live activation

There is no resource-request entry, complete native creation/retirement transport,
station/queue allocator, or data-resource quiescence provider yet. All live stores
would therefore start empty. Tests seed synthetic authoritative inventories to
exercise held-lease paths; they are not evidence of an actual shared MAC trial.

Implement an initial inventory policy justified by the tested regular-firmware
initialization contract, including evidence invalidation and every relevant
mutation path. It must distinguish that initialization inference from firmware
enumeration and must not rely on a nonexistent "list every context" command.
Then add bounded native create/retire coordination and explicit HAL lifetime
retention. Ordinary deassociation/channel changes need coordinated shared-session
retirement; permanently returning EBUSY is not a finished coexistence policy.

These guards cover MAC/PHY/Binding commands, not station/queue commands or direct
DMA-register writes. Existing Peer queues 10..17 still conflict with ordinary
STA aggregation and must not be enabled under a MAC-only lease. No shared AirDrop
or RF concurrency claim follows from this candidate.
