# Continuous resource observation (offline candidate)

This change observes existing IWM MAC, PHY and Binding commands at the native
command-ring publication and return boundaries. It adds no radio commands,
resource allocation, backend selection or coexistence activation.

With the existing `-itlwm_awdl_probe` option, `AWDLRxProbe` exposes an optional
`CoexistenceResources` dictionary. Its numeric snapshot contains generation,
DMA epoch, completion counters, presence masks, Binding members with colors,
PHY channels and MAC roles/TSF IDs. Unknown values use `0xffffffff`; an unknown
resource is never evidence of a free resource. Without the option, recording is
disabled. Querying the property does not start a session.

Only a valid synchronous zero-status response makes a Binding snapshot known.
MAC/PHY presence can reflect native command completion without an explicit
firmware status; it is diagnostic evidence, not a resource allocation grant.
Async submissions, errors, malformed commands and overlapping operations cannot
establish ownership. Reset, generation and DMA-epoch changes revoke old receipts.
Reads return a coherent snapshot or omit it, without blocking a command writer.

This inventory is deliberately incomplete for allocation: station IDs, TX queues,
Time Events and quota ownership still need their own evidence. It must not be
used to bypass ordinary/exclusive permits or to treat a host completion as
proof of radio execution. All existing DMA, cancellation and recovery paths stay
in place. The Beta 1 tag remains the regression reference.

Offline checks:

```sh
python3 scripts/test-coexistence-observation.py
python3 scripts/check-coexistence-native-delta.py
python3 scripts/test-awdl-beta.py
```

The first check compiles the production observer and adapter with structures,
flags and response-length functions extracted from the native headers. It tests
ambiguous/truncated responses, stale epochs, overlap, disabled/off-gate paths,
unchanged command bytes and concurrent snapshot reads under ASan/UBSan. The
second compares the native command/reset source against Beta after removing
only the added observation hooks. None of these checks proves firmware
coexistence or replaces a controlled hardware test.

A read-only collector is available as `python3 scripts/collect-coexistence-resources.py`.
It reads only the numeric IORegistry dictionary, does not invoke the driver user
client and never arms a lease. Before the matching candidate is loaded it reports
`available: false`; it never substitutes invented free-resource values. Its parser
check is `python3 tests/awdl/coexistence_collector_test.py`.
