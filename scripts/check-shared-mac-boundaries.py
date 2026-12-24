#!/usr/bin/env python3
"""Check the real command admission and physical-reset hook ordering; no I/O."""
from pathlib import Path

root = Path(__file__).resolve().parents[1]
hal = root / 'itlwm/hal_iwm'
phy = (hal / 'phy.cpp').read_text()
start = phy.index('int ItlIwm::\niwm_send_cmd(')
body = phy[start:phy.index('\nint ItlIwm::\n', start + 1)]
guard = body.index('if(!awdlSharedCommandAllowed(hcmd))')
assert body.index('getMainCommandGate()->runAction') < guard
for operation in ['malloc(', 'desc = ', 'IWM_WRITE(', 'iwm_update_sched(', 'commandPending = true']:
    assert guard < body.index(operation), operation
assert '{hcmd->resp_pkt=nullptr;return EBUSY;}' in body

hw = (hal / 'hw.cpp').read_text()
start = hw.index('iwm_stop_device(struct iwm_softc *sc)')
body = hw[start:hw.index('\nvoid ItlIwm::\n', start + 1)]
release = body.index('awdlSharedHardwareStopped();')
for operation in ['IWM_CSR_RESET_REG_FLAG_SW_RESET', 'setBusMasterEnable(false)',
                  'iwm_reset_rx_ring(', 'iwm_reset_tx_ring(']:
    assert body.rindex(operation) < release, operation
exclusive = (root / 'itlwm/awdl/IbssExclusiveRuntime.hpp').read_text()
start = exclusive.index('bool canBegin() const')
body = exclusive[start:exclusive.index('bool clearStoppedAggregation', start)]
assert body.index('getMainWorkLoop()->inGate()') < body.index('!hal->awdlSharedResourcesProtected()')
runtime = (root / 'itlwm/awdl/SharedMacRuntime.hpp').read_text()
start = runtime.index('bool ItlIwm::awdlSharedReserveMac(')
bookkeeping = runtime[start:]
for forbidden in ['iwm_send_cmd', 'IWM_WRITE(', 'commandSleep(', 'runAction(', 'enableQueue(']:
    assert forbidden not in bookkeeping, forbidden
assert 'initialInventoryReady()' in bookkeeping and 'stationHealth.associatedAndAuthorized()' in bookkeeping
assert 'cancelUnused(ticket)' in bookkeeping
print('PASS admission/physical-stop ordering; scoped ownership; qualified request/preflight has no firmware commands, register writes or gate release')
