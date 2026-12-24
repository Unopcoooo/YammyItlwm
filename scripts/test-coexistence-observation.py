#!/usr/bin/env python3
"""Host-only tests of the actual observer/adapter and native ABI; no radio I/O."""
from pathlib import Path
import hashlib
import json
import re
import subprocess

R = Path(__file__).resolve().parents[1]
O = R / 'build/coexistence-host-tests'
O.mkdir(parents=True, exist_ok=True)
H = R / 'itlwm/hal_iwm'
header = (H / 'if_iwmreg.h').read_text()
var = (H / 'if_iwmvar.h').read_text()


def structure(text, name, packed=True):
    match=re.search(r'\bstruct\s+'+re.escape(name)+r'\s*\{',text)
    assert match,name
    start=match.start()
    end = '} __packed;' if packed else '};'
    return text[start:text.index(end, start) + len(end)]


names = ['iwm_device_power_cmd', 'iwm_mcc_update_cmd_v1', 'iwm_mcc_update_cmd', 'iwm_mcc_update_resp_v1', 'iwm_mcc_update_resp_v3', 'iwm_mac_data_ap', 'iwm_mac_data_ibss', 'iwm_mac_data_sta',
         'iwm_mac_data_go', 'iwm_mac_data_p2p_sta', 'iwm_mac_data_pibss',
         'iwm_mac_data_p2p_dev', 'iwm_ac_qos', 'iwm_mac_ctx_cmd',
         'iwm_binding_cmd_v1', 'iwm_binding_cmd', 'iwm_fw_channel_info_v1',
         'iwm_fw_channel_info', 'iwm_phy_context_cmd', 'iwm_phy_context_cmd_uhb',
         'iwm_cmd_header', 'iwm_rx_packet', 'iwm_agg_tx_status', 'iwm_tx_resp', 'iwm_add_sta_cmd_v7', 'iwm_add_sta_cmd', 'iwm_rm_sta_cmd', 'iwm_scd_txq_cfg_cmd']
defines = ['IWM_POWER_TABLE_CMD', 'IWM_DEVICE_POWER_FLAGS_POWER_SAVE_ENA_MSK', 'IWM_MAC_FILTER_IN_CONTROL_AND_MGMT', 'IWM_MAC_FILTER_ACCEPT_GRP', 'IWM_MAC_FILTER_IN_PROMISC', 'IWM_MCC_UPDATE_CMD', 'IWM_MCC_SOURCE_GET_CURRENT', 'IWM_TX_CMD', 'IWM_FRAME_LIMIT', 'IWM_MAX_TID_COUNT', 'ETHER_ADDR_LEN', 'IWM_STA_FLG_FAT_EN_80MHZ','IWM_STA_FLG_MIMO_EN_MIMO2','IWM_STA_FLG_FAT_EN_MSK', 'IWM_STA_FLG_MIMO_EN_MSK', 'IWM_STA_GENERAL_PURPOSE', 'IWM_ADD_STA_STATUS_MASK', 'IWM_ADD_STA_SUCCESS', 'IWM_ADD_STA', 'IWM_REMOVE_STA', 'IWM_SCD_QUEUE_CFG', 'IWM_AC_NUM', 'IWM_MAX_MACS_IN_BINDING', 'IWM_PHY_CONTEXT_CMD',
           'IWM_MAC_CONTEXT_CMD', 'IWM_BINDING_CONTEXT_CMD', 'IWM_CMD_FAILED_MSK',
           'IWM_FH_RSCSR_FRAME_SIZE_MSK', 'IWM_MAX_CMD_TBS_PER_TFD', 'IWM_TX_RING_COUNT', 'IWM_MAX_QUEUES', 'IWM_FLAG_HW_ERR',
           'IWM_DEVICE_FAMILY_9000', 'IWM_NUM_MAC_INDEX_DRIVER', 'IWM_MAC_INDEX_AUX', 'IWM_NUM_PHY_CTX', 'IWM_FW_MAC_TYPE_BSS_STA',
           'IWM_FLAG_RFKILL', 'IWM_FLAG_SHUTDOWN', 'IWM_FLAG_SCANNING', 'IWM_FLAG_BGSCAN', 'IWM_FLAG_TE_ACTIVE',
           ]
abi = '#pragma once\n#define __packed __attribute__((packed))\n#define AIRPORT_VTD 1\n'
defines += ['IWM_RX_MPDU_MFLG2_AMSDU','IWM_RX_MPDU_AMSDU_LAST_SUBFRAME','IWM_RX_MPDU_REORDER_BA_OLD_SN','IWM_RX_MPDU_REORDER_SN_MASK','IWM_RX_MPDU_REORDER_SN_SHIFT','IWM_RX_MPDU_REORDER_BAID_MASK','IWM_RX_MPDU_REORDER_BAID_SHIFT','IWM_RX_MPDU_REORDER_NSSN_MASK','IWM_RX_MPDU_RES_STATUS_SRC_STA_FOUND','IWM_ADD_STA_BAID_MASK','IWM_ADD_STA_BAID_SHIFT','IWM_ADD_STA_BAID_VALID_MASK','IWM_RX_REORDER_DATA_INVALID_BAID','RX_REORDER_BUF_TIMEOUT_MQ_USEC','IWM_STA_MODE_MODIFY','IWM_STA_MODIFY_ADD_BA_TID','IWM_STA_MODIFY_REMOVE_BA_TID','IWM_MAX_RX_BA_SESSIONS']
defines += ['IWM_TX_STATUS_FAIL_STA_INVALID','IWM_STA_FLG_RTS_MIMO_PROT','IWM_STA_FLG_MAX_AGG_SIZE_SHIFT','IWM_STA_FLG_MAX_AGG_SIZE_MSK','IWM_STA_FLG_AGG_MPDU_DENS_SHIFT','IWM_STA_FLG_AGG_MPDU_DENS_MSK','IWM_UCODE_TLV_API_STA_TYPE','IWM_STA_LINK','IWM_ADD_STA_STATIONS_OVERLOAD','IWM_TX_FIFO_BE','IWM_DQA_MIN_DATA_QUEUE','IWM_FIRST_AGG_TX_QUEUE','IWM_LAST_AGG_TX_QUEUE','IWM_AWDL_PEER_STA','IWM_AWDL_PEER_QUEUE','IWM_TX_STATUS_MSK','IWM_TX_STATUS_SUCCESS','IWM_TX_STATUS_DIRECT_DONE','IWM_TX_STATUS_FAIL_SHORT_LIMIT','IWM_TX_STATUS_FAIL_LONG_LIMIT','IWM_TX_STATUS_FAIL_TID_DISABLE','IWM_TX_STATUS_FAIL_FIFO_FLUSHED','IWM_TIME_EVENT_CMD','IWM_TE_P2P_CLIENT_ASSOC','IWM_T2_V2_START_IMMEDIATELY','IWM_TXPATH_FLUSH']
names += ['iwm_ba_notif']
defines += ['IWM_AWDL_AGG_QUEUE','IWM_STA_MODIFY_QUEUES','IWM_STA_MODIFY_TID_DISABLE_TX','IWM_LQ_CMD','IWM_LQ_MAX_RETRY_NUM','IWM_BA_NOTIF']
for name in defines:
    if name=='ETHER_ADDR_LEN':
        abi += '#define ETHER_ADDR_LEN 6\n';continue
    match = re.search(r'^#define\s+' + name + r'\s+[^\n]+', header + '\n' + var, re.M)
    assert match, name
    abi += match[0] + '\n'
a = var.index('enum IWM_CMD_MODE {')
abi += var[a:var.index('};', a) + 2] + '\n'
a = var.index('enum iwm_ucode_type {')
abi += var[a:var.index('};', a) + 2] + '\n'
abi += '#include <libkern/OSByteOrder.h>\n#define le32toh(x) OSSwapLittleToHostInt32(x)\n#define htole32(x) OSSwapHostToLittleInt32(x)\n#define htole16(x) OSSwapHostToLittleInt16(x)\n#define le16toh(x) OSSwapLittleToHostInt16(x)\n'
names += ['iwm_time_event_cmd','iwm_time_event_resp','iwm_time_event_notif']
abi += '\n'.join(structure(header, n) for n in names) + '\n'
abi += structure(header, 'iwm_lq_cmd', False) + '\n'
abi += structure(header, 'iwm_cmd_response', False) + '\n'
abi += structure(var, 'iwm_host_cmd', False) + '\n'
a = header.index('static uint32_t\niwm_rx_packet_len(')
b = header.index('#define IWM_MIN_DBM', a)
abi += header[a:b]
(O / 'coexistence-native-abi.hpp').write_text(abi)

runtime=(R/'itlwm/awdl/SharedManagementTxRuntime.hpp').read_text()
a=runtime.index('    static bool transmitAllowed(');b=runtime.index('    static bool wideAllowed(',a)
(O/'native-channel-admission.inc').write_text(runtime[a:b])
a=runtime.index('    struct Receipt {');b=runtime.index('\n};',a)
(O/'native-pair-receipt.inc').write_text(runtime[a:b])
a=runtime.index('    void schedulerSnapshot(');b=runtime.index('    void publish()',a)
(O/'shared-management-scheduler-method.inc').write_text(runtime[a:b])

tx=(H/'tx.cpp').read_text()
a=tx.index('iwm_enable_txq(');b=tx.index('\nint ItlIwm::',a)
(O/'listener-queue-enable-method.inc').write_text('int ItlIwm::'+tx[a:b])

context=(R/'itlwm/awdl/ListenerContextRuntime.hpp').read_text()
a=context.index('    ItlAwdl::ListenerRxCaps listenerRxCaps(');b=context.index('    bool activeTransmitAllowed()',a)
c=context.index('    ItlP2p::SharedReply phyCommand(',b);d=context.index('    ItlP2p::SharedReply preparePhy()',c)
(O/'listener-wide-rx.inc').write_text(context[a:b]+context[c:d])

a=context.index('    ItlP2p::SharedReply peerBaCommand(');b=context.index('    bool quiesceStation()',a)
(O/'peer-lane-methods.inc').write_text(context[a:b])
a=context.index('    void configureMac(');b=context.index('    bool observe()',a)
(O/'listener-management-filter-method.inc').write_text(context[a:b])

a=context.index('    ItlP2p::SharedReply applyPower(');b=context.index('    ItlP2p::SharedReply queueCommand(',a)
(O/'listener-power-methods.inc').write_text(context[a:b])

a=context.index('void ItlIwm::awdlSharedTimeEventNotify(');b=context.index('bool ItlIwm::awdlListenerRxWire(',a)
(O/'listener-fragment-notify-method.inc').write_text(context[a:b])
a=runtime.index('bool ItlIwm::awdlSharedManagementResponse(');b=runtime.index('void ItlIwm::awdlSharedManagementStopped(',a)
(O/'listener-fragment-response-method.inc').write_text(runtime[a:b])
a=context.index('bool ItlIwm::awdlListenerRxWire(');b=context.index('// IWM context-only',a)
(O/'shared-control-rx-method.inc').write_text(context[a:b])
a=context.index('    bool managementTrial(');b=context.index('    bool prepareControl(',a)
(O/'listener-management-wait-method.inc').write_text(context[a:b])
a=context.index('    bool prepareControl(');b=context.index('    bool controlTrial(',a)
(O/'listener-prepared-control-methods.inc').write_text(context[a:b])
a=context.index('    __attribute__((noinline)) ItlP2p::SharedControlSession::Qualification dataTrial(');b=context.index('    bool flushExpiredManagement()',a)
(O/'listener-data-trial-method.inc').write_text(context[a:b])
a=context.index('    bool controlTrial(');b=context.index('    bool nativeTrial();',a)
(O/'listener-control-loop-method.inc').write_text(context[a:b])
a=context.index('    bool waitResidency(');b=context.index('    ItlP2p::SharedReply applyPower(',a)
(O/'listener-time-event-runtime-methods.inc').write_text(context[a:b])
a=context.index('    bool noDataResources(');b=context.index('    void queueSnapshot(',a)
(O/'listener-no-data-method.inc').write_text(context[a:b])

shared=(R/'itlwm/awdl/SharedNativeRuntime.hpp').read_text()
a=shared.index('bool ItlIwm::awdlSharedNativeCurrent(');b=shared.index('IOReturn ItlIwm::awdlSharedNativeStartMaster(',a)
(O/'shared-native-current-methods.inc').write_text(shared[a:b])
entry=(R/'AirportItlwm/AirportItlwmV2.cpp').read_text()
a=entry.index('IOReturn ItlAwdlInterface::setAWDL_OOB_AUTO_REQUEST(')
b=entry.index('IOReturn AirportItlwm::awdlPublishNativeControlState()',a)
snapshot=entry[entry.index('struct NativeOobCopy {'):entry.index('\n};',entry.index('struct NativeOobCopy {'))+3]
direct=entry[entry.index('IOReturn ItlAwdlInterface::setAWDL_OOB_REQUEST('):entry.index('IOReturn ItlAwdlInterface::setAWDL_ELECTION_METRIC(')]
(O/'shared-native-oob-method.inc').write_text(snapshot+'\n'+direct+entry[a:b])
a=shared.index('void ItlIwm::awdlSharedNativeLearnPeers(')
b=shared.index('void ItlIwm::awdlSharedNativeRxTcp(',a)
(O/'shared-native-learn-method.inc').write_text(shared[a:b])
discovery=(R/'itlwm/awdl/NativeDiscoveryRuntime.hpp').read_text()
a=discovery.index('bool ItlIwm::awdlNativeDiscoveryOpen(')
b=discovery.index('int ItlIwm::awdlNativeDiscoveryOffer(',a)
(O/'shared-native-open-method.inc').write_text(discovery[a:b])
a=b;b=discovery.index('void ItlIwm::awdlNativeDiscoveryStop(',a)
(O/'shared-native-offer-method.inc').write_text(discovery[a:b])
a=b;b=discovery.index('void ItlIwm::awdlNativeDiscoveryReceive(',a)
(O/'shared-native-stop-method.inc').write_text(discovery[a:b])

a=context.index('    bool nativeStationCurrent(');b=context.index('\n    }',a)+6
(O/'native-station-wait.inc').write_text(context[a:b])
trial=(R/'itlwm/awdl/SharedNativeTrialRuntime.hpp').read_text()
a=trial.index('   const auto kind=n.schedule.due(');b=trial.index('   if(d.open&&',a)
(O/'shared-native-arbitration.inc').write_text(trial[a:b])
a=trial.index('  const bool dataReceive=');b=trial.index(';',a)+1
(O/'shared-native-receive-policy.inc').write_text(trial[a:b])
a=trial.index('while(submitted&&');b=trial.index('){',a)
(O/'shared-native-loop-condition.inc').write_text(trial[a+6:b])
a=trial.index('void ItlListenerContextTransport::tryNativeFollower(');b=trial.index('void ItlListenerContextTransport::finishNativeFollower(',a)
(O/'native-pair-submit.inc').write_text(trial[a:b].replace('ItlListenerContextTransport::',''))
a=trial.index('bool ItlListenerContextTransport::nativeControlFrame(');b=trial.index('__attribute__((noinline)) ItlP2p::SharedReply ItlListenerContextTransport::nativeRetune(',a)
(O/'shared-native-send-methods.inc').write_text(trial[a:b].replace('ItlListenerContextTransport::',''))
a=trial.index('    d.discardExpiredTx(dataTick);');b=trial.index('    if(!h->iwm_nic_lock(&h->com))break;',a)
(O/'shared-native-data-slot.inc').write_text(trial[a:b])
a=trial.index(' const bool ready=')+len(' const bool ready=');b=trial.index(';',a)
(O/'shared-native-ready.inc').write_text(trial[a:b])
a=trial.index('       // A published sequence');b=trial.index('       d.state(id,sent?',a)
(O/'shared-native-retry.inc').write_text(trial[a:b])




results = []
# Exercise the actual interleaved-scan callbacks, not a second scheduler model.
a=shared.index('void ItlIwm::awdlSharedNativeReceive(');b=shared.index('void ItlIwm::awdlSharedNativeOrdered(',a)
(O/'peer-ba-rx-method.inc').write_text(shared[a:b])
a=shared.index('void ItlIwm::awdlSharedNativeExpireRxBa(')
b=shared.index('bool ItlIwm::awdlSharedScanQuiet(',a)
(O/'peer-ba-expiry-method.inc').write_text(shared[a:b])
a=shared.index('bool ItlIwm::awdlSharedScanQuiet(');b=shared.index('void ItlIwm::awdlSharedNativePublish(',a)
(O/'shared-scan-quiet.inc').write_text(shared[a:b])
scan=(H/'scan.cpp').read_text();rx=(H/'rx.cpp').read_text();mac=(H/'mac80211.cpp').read_text()
wcl=(R/'AirportItlwm/WCL/WCL.cpp').read_text()
a=scan.index('int ItlIwm::\niwm_umac_scan_abort(');b=scan.index('int ItlIwm::\niwm_lmac_scan_abort(',a)
(O/'shared-scan-abort.inc').write_text(scan[a:b])
a=mac.index('void ItlIwm::\niwm_endscan(');b=mac.index('/*\n * Aging',a)
(O/'shared-scan-end.inc').write_text(mac[a:b])
a=scan.index('unsigned ItlIwm::sharedBackgroundScanDelay(');b=scan.index('\n#endif',a)
(O/'shared-background-scan.inc').write_text(scan[a:b])
a=rx.index('            case IWM_SCAN_COMPLETE_UMAC:');b=rx.index('            case IWM_SCAN_ITERATION_COMPLETE_UMAC:',a)
(O/'shared-scan-rx.inc').write_text(rx[a:b])
a=wcl.index('        case IEEE80211_EVT_SCAN_FAILED:');b=wcl.index('        case IEEE80211_EVT_STA_ASSOC_DONE:',a)
(O/'shared-scan-client.inc').write_text(wcl[a:b])
a=trial.index('  if(h->awdlScanPlan.yield){');b=trial.index('  const auto clockNow=',a)
(O/'shared-scan-yield.inc').write_text(trial[a:b])
a=scan.index('    if(plan.active){');b=scan.index('\n#endif',a)
(O/'shared-scan-admission.inc').write_text(scan[a:b])

for name in ['listener_peer_queue', 'shared_scan_window', 'shared_scan_plan', 'shared_scan_runtime', 'shared_native_drain', 'shared_native_send_wait', 'shared_native_arbitration', 'shared_native_peer_model', 'native_mif_multiservice', 'shared_native_open_runtime', 'shared_native_oob_runtime', 'native_bsd_binding', 'shared_native_control_lifecycle', 'shared_native_service', 'shared_native_runtime', 'shared_data_rx', 'shared_native_state', 'shared_endpoint', 'home_sync_admission', 'listener_fragment_runtime', 'listener_management_wait', 'listener_queue_enable', 'coexistence_observation', 'coexistence_observation_runtime', 'shared_mac_retirement', 'resource_ack', 'initial_image_inventory', 'listener_context_trial', 'listener_rx_observation', 'listener_station_lease', 'shared_management_tx', 'listener_mcc_query', 'passive_lifecycle_runtime', 'shared_management_scheduler', 'listener_management_filter', 'listener_power', 'shared_control_session', 'shared_control_rx_runtime', 'listener_time_event', 'listener_time_event_runtime']:
    source = R / 'tests/awdl' / (name + '_test.cpp')
    binary = O / name
    cmd = ['clang++', '-std=c++14', '-Wall', '-Wextra', '-Werror',
           '-fsanitize=address,undefined', '-pthread', '-I' + str(R / 'itlwm/awdl'),
           '-I' + str(O), str(source), '-o', str(binary)]
    p = subprocess.run(cmd, capture_output=True, text=True)
    (O / (name + '-compile.log')).write_text(p.stdout + p.stderr)
    results.append({'name': name + '-compile', 'exit': p.returncode})
    if p.returncode:
        break
    p = subprocess.run([str(binary)], capture_output=True, text=True)
    (O / (name + '.log')).write_text(p.stdout + p.stderr)
    results.append({'name': name, 'exit': p.returncode, 'stdout': p.stdout, 'stderr': p.stderr})
    if p.returncode:
        break
(O / 'results.json').write_text(json.dumps(results, indent=2) + '\n')
assert len(results) == 80 and all(t['exit'] == 0 for t in results), results
cmd = ['clang++', '-std=c++14', '-Wall', '-Wextra', '-Werror', '-Wno-unused-function',
       '-mkernel', '-ffreestanding', '-fno-exceptions', '-fno-rtti', '-fno-stack-protector',
       '-mno-red-zone', '-I' + str(R / 'itlwm/awdl'), '-I' + str(O), '-c',
       str(R / 'tests/awdl/shared_mac_kernel_compile.cpp'), '-o', str(O / 'shared-mac-kernel.o')]
p = subprocess.run(cmd, capture_output=True, text=True)
(O / 'shared-mac-kernel-compile.log').write_text(p.stdout + p.stderr)
results.append({'name': 'shared-mac-kernel-compile', 'command': cmd, 'exit': p.returncode})
(O / 'results.json').write_text(json.dumps(results, indent=2) + '\n')
assert p.returncode == 0, p.stderr
inputs = [R / 'itlwm/awdl' / n for n in ['CoexistenceObservation.hpp',
          'CoexistenceObservationRuntime.hpp', 'ResourceLedger.hpp', 'ResourceWire.hpp',
          'BindingPlan.hpp', 'SharedMacResources.hpp', 'SharedMacRetirement.hpp', 'ResourceAck.hpp',
          'CoexistenceImageRuntime.hpp', 'SharedMacRuntime.hpp', 'IbssCommandAuthority.hpp', 'InitialImagePolicy.hpp', 'ListenerContextTrial.hpp', 'ListenerContextTrace.hpp', 'ListenerTimeEvent.hpp', 'ListenerPowerLease.hpp', 'ListenerTxProfile.hpp', 'SharedControlSession.hpp', 'ListenerContextRuntime.hpp', 'ListenerRxObservation.hpp', 'ForbiddenListenerBinding.hpp', 'ActionFrame.hpp', 'ListenerStationLease.hpp', 'SharedManagementTx.hpp', 'SharedManagementTxRuntime.hpp', 'SharedEndpointRuntime.hpp', 'SharedDataRx.hpp', 'SharedNativeDiscovery.hpp', 'SharedNativeRuntime.hpp', 'SharedNativeTrialRuntime.hpp', 'NativeDiscoveryRuntime.hpp', 'NativeSyncRoleRuntime.hpp', 'NativeSyncParamsRuntime.hpp', 'NativeElectionRuntime.hpp', 'NativeLinkAdvertisement.hpp', 'NativeDiscoverySession.hpp', 'PeerMulticastWindow.hpp', 'PeerTable.hpp', 'TimingAudit.hpp', 'ProtocolModel.hpp', 'NativePeerRegistration.hpp', 'DataFrames.hpp', 'ListenerDmaRuntime.hpp', 'ListenerMccQuery.hpp', 'IbssLifecycleTraceRuntime.hpp', 'IbssLifecycleTrace.hpp', 'IbssExperiment.hpp']] + [H / 'if_iwmreg.h', H / 'if_iwmvar.h']
(O / 'input-hashes.json').write_text(json.dumps({str(p.relative_to(R)):
    hashlib.sha256(p.read_bytes()).hexdigest() for p in inputs}, indent=2) + '\n')
print('PASS: forty ASan/UBSan resource test groups and kernel-mode compile; no RF/hardware claim')
