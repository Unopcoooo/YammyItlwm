#!/usr/bin/env python3
"""Check actual x86_64 Release stack frames on the manual LISTENER panic path."""
from pathlib import Path
import argparse, hashlib, json, re, subprocess

SYMBOLS = [
 '__ZN12AirportItlwm13setPropertiesEP8OSObject',
 '__ZN6ItlIwm26awdlListenerContextRequestEj',
 '__ZN6ItlP2p23runListenerContextTrialI27ItlListenerContextTransportEENS_19ListenerTrialResultERT_RNS_18SharedMacResourcesERNS_18ListenerTrialStateE',
 '__ZN27ItlListenerContextTransport7observeEv',
 '__ZN27ItlListenerContextTransport12controlTrialEv',
 '__ZN27ItlListenerContextTransport15managementTrialEPKhm',
 '__ZN27ItlListenerContextTransport22flushExpiredManagementEv',
 '__ZN21ItlSharedManagementTx17schedulerSnapshotEj',
 '__ZN6ItlIwm12iwm_read_memEP9iwm_softcjPvi',
]

SHARED_TX = [
 '__ZN27ItlListenerContextTransport11nativeTrialEv',
 '__ZN27ItlListenerContextTransport10nativeSendEj',
 '__ZN27ItlListenerContextTransport18nativeControlFrameEjjyyRN7ItlAwdl19SelfControlEvidenceE',
 '__ZN6ItlIwm23awdlSharedNativeCurrentEv',
]
SHARED_HELPERS = [
 '__ZN7ItlAwdl21SharedNativeDiscovery12selectWindowERNS0_12WindowSampleERKNS_22NativeDiscoverySessionEjyjjRj',
 '__ZN7ItlAwdl22NativeDiscoverySession12takeWindowTxEjyRNS0_6PacketERh',
 '__ZNK7ItlAwdl21SharedNativeDiscovery14dataVisitDelayEPKhjyj',
 '__ZNK7ItlAwdl21SharedNativeDiscovery14dataVisitDelayEPKhjyjPj',
 '__ZN7ItlAwdl19PeerMulticastWindow8considerERKNS_4PeerEj',
 '__ZN27ItlListenerContextTransport9dataTrialEv',
 '__ZZN27ItlListenerContextTransport9dataTrialEvENKUljE_clEj',
 '__ZN27ItlListenerContextTransport15retireResidencyEv',
 '__ZN27ItlListenerContextTransport13waitResidencyEb',
 '__ZN27ItlListenerContextTransport20receiveResidencyFitsEv',
 '__ZNK7ItlAwdl21SharedNativeDiscovery13lateTxSuccessERKN6ItlP2p17ListenerTimeEventERKNS1_18SharedManagementTxE',
 '__ZNK7ItlAwdl21SharedNativeDiscovery14reclaimedTxEndERKN6ItlP2p17ListenerTimeEventERKNS1_18SharedManagementTxEb',
 '__ZN7ItlAwdl22BoundedControlSchedule13retireFlushedENS0_4KindE',
 '__ZNK7ItlAwdl21SharedNativeDiscovery16reclaimedDataEndERKN6ItlP2p17ListenerTimeEventERKNS1_18SharedManagementTxE',
 '__ZNK6ItlP2p18SharedManagementTx24reclaimedResponseCurrentEjyy',
 '__ZNK6ItlP2p18SharedManagementTx11wireMatchesEPK13iwm_rx_packet',
 '__ZN7ItlAwdl21SharedNativeDiscovery5beginERKN6ItlP2p18SharedMacResources6TicketEmyPKhyy',
 '__ZN7ItlAwdl21SharedNativeDiscovery8recordedEPKhmjRKN6ItlP2p18SharedManagementTxE',
 '__ZN7ItlAwdl29buildSelfControlAdvertisementERKNS_16SelfControlInputEPhmRmRNS_19SelfControlEvidenceE',
 '__ZN7ItlAwdl21SharedNativeDiscovery15importBootstrapERKN6ItlP2p20SharedControlSessionEy',
 '__ZNK7ItlAwdl21SharedNativeDiscovery17dataWindowCurrentEjy',
 '__ZNK7ItlAwdl21SharedNativeDiscovery17dataWindowCurrentEjyPj',
 '__ZNK7ItlAwdl21SharedNativeDiscovery22localDataWindowCurrentEjy',
 '__ZNK7ItlAwdl21SharedNativeDiscovery22localDataWindowCurrentEjyb',
 '__ZN21ItlSharedManagementTx10startFrameERKN6ItlP2p18SharedMacResources6TicketEPKhjS6_m',
 '__ZN27ItlListenerContextTransport14prepareControlEPKhm',
 '__ZN27ItlListenerContextTransport13roomResidencyEv',
 '__ZN27ItlListenerContextTransport23acquireReceiveResidencyEv',
 '__ZN27ItlListenerContextTransport23acquireReceiveResidencyEb',
 '__ZN27ItlListenerContextTransport26recoverShortReceiveRefusalEy',
 '__ZNK6ItlP2p17ListenerTimeEvent26retiredShortReceiveRefusalEv',
 '__ZN27ItlListenerContextTransport14beginResidencyEb',
 '__ZN27ItlListenerContextTransport14beginResidencyEbb',
 '__ZN27ItlListenerContextTransport14beginResidencyEbbb',
 '__ZN27ItlListenerContextTransport16acquireResidencyEjb',
 '__ZN27ItlListenerContextTransport16acquireResidencyEj',
]
RX_CONTROL = [
 '__ZN6ItlIwm14iwm_rx_mpdu_mqEP9iwm_softcP6__mbufPvmP9mbuf_listm',
 '__ZN6ItlIwm18awdlListenerRxWireEPKvm',
 '__ZN7ItlAwdl21SharedNativeDiscovery7observeEPKhmjy',
 '__ZN7ItlAwdl19ingestAdvertisementERNS_9PeerTableEPKhS3_mj',
 '__ZN7ItlAwdl19ingestAdvertisementERNS_9PeerTableEPKhS3_mjb',
 '__ZN7ItlAwdl19decodeAdvertisementEPKhmRNS_13AdvertisementE',
]
RX_BOOTSTRAP = [
 '__ZN6ItlIwm14iwm_rx_mpdu_mqEP9iwm_softcP6__mbufPvmP9mbuf_listm',
 '__ZN6ItlIwm18awdlListenerRxWireEPKvm',
 '__ZN6ItlP2p20SharedControlSession7observeEPKhmjyjy',
 '__ZN7ItlAwdl19ingestAdvertisementERNS_9PeerTableEPKhS3_mj',
 '__ZN7ItlAwdl19ingestAdvertisementERNS_9PeerTableEPKhS3_mjb',
 '__ZN7ItlAwdl19decodeAdvertisementEPKhmRNS_13AdvertisementE',
]
RX = [
 '__ZN6ItlIwm14iwm_rx_mpdu_mqEP9iwm_softcP6__mbufPvmP9mbuf_listm',
 '__ZN6ItlIwm18awdlListenerRxWireEPKvm',
 '__ZN6ItlIwm23awdlSharedNativeReceiveEPKvmRKN7ItlAwdl13RawRxMetadataE',
 '__ZN6ItlIwm23awdlSharedNativeCurrentEv',
 '__ZN7ItlAwdl22NativeDiscoverySession7receiveEPKhmyjb',
]
BSD = ['__ZN23ItlNativeControlCallout13discoveryPumpEv','__ZN7ItlAwdl22NativeDiscoverySession6takeRxEyjRNS0_6PacketE']
OOB = ['__ZN16ItlAwdlInterface24setAWDL_OOB_AUTO_REQUESTEP27apple80211_awdl_oob_request',
       '__ZN7ItlAwdl16NativeMifService5offerEPKhmS2_yyjy', '__ZN7ItlAwdl16NativeMifService5offerEPKhmS2_yyjyS2_S2_']
OPEN = ['__ZN6ItlIwm23awdlNativeDiscoveryOpenEP8OSObjecty',
        '__ZN6ItlIwm26awdlSharedNativeLearnPeersEv']

def frame(text):
    pushes = 0
    eax = None
    probe = False
    for line in text.splitlines():
        m = re.search(r'\t(pushq|popq|movl|subq|andq|callq|retq)(?:\s+(.*))?$', line)
        if not m:
            continue
        op, args = m.groups();args=args or ''
        if op == 'retq':
            return {'allocation': 0, 'conservative_bytes': pushes + 8, 'probe': probe, 'leaf': True}
        if op == 'pushq':
            pushes += 8
        if op == 'movl':
            value = re.match(r'\$(0x[0-9a-f]+|\d+), %eax', args)
            if value:
                eax = int(value[1], 0)
        if op == 'andq' and '%rsp' in args:
            raise AssertionError('unmodelled stack alignment')
        if op == 'callq':
            if 'chkstk' in args:
                probe = True
                continue
            return {'allocation': 0, 'conservative_bytes': pushes + 8, 'probe': probe}
        if op == 'subq' and args.endswith('%rsp'):
            value = re.match(r'\$(0x[0-9a-f]+|\d+), %rsp', args)
            if value:
                size = int(value[1], 0)
            else:
                assert args == '%rax, %rsp' and probe and eax is not None, args
                size = eax
            return {'allocation': size, 'conservative_bytes': size + pushes + 8, 'probe': probe}
    raise AssertionError('no recognized non-leaf stack prologue')

def inspect(binary, out):
    out.mkdir(parents=True, exist_ok=True)
    rows = {}
    available=set(subprocess.check_output(['nm','-j',str(binary)],text=True).splitlines())
    old_current='__ZN6ItlIwm23awdlSharedNativeCurrentEv'
    current='__ZN6ItlIwm23awdlSharedNativeCurrentEb'
    def resolve(symbol):
        return current if symbol==old_current and current in available else symbol
    tx_symbols=list(map(resolve,SHARED_TX))
    rx_symbols=list(map(resolve,RX))
    shared=tx_symbols if tx_symbols[0] in available else []
    helpers=[symbol for symbol in SHARED_HELPERS if symbol in available]
    follower_helpers=sorted(sym for sym in available if sym.startswith(('__ZNK7ItlAwdl21SharedNativeDiscovery8follower','__ZNK7ItlAwdl21SharedNativeDiscovery15currentFollower','__ZNK7ItlAwdl21SharedNativeDiscovery15receiveVisitDue','__ZN7ItlAwdl19PeerMulticastWindow8consider')) and sym not in helpers)
    pair_symbols=sorted(s for s in available if s.startswith(('__ZN27ItlListenerContextTransport17tryNativeFollower',
        '__ZN27ItlListenerContextTransport20finishNativeFollower','__ZN27ItlListenerContextTransport20accountNativeReceipt',
        '__ZN15ItlNativeTxPair7receive','__ZN21ItlSharedManagementTx10startFrame')) and s not in helpers)
    helpers+=pair_symbols
    window_helpers=('controlBulkVisitFits','receiveGrantFits','bulkTxVisitFits','awaitReceiveFeedback','receiveWindowRemaining','dataVisitDelay')
    helpers+=sorted(s for s in available if '7ItlAwdl21SharedNativeDiscovery' in s and
                    any(name in s for name in window_helpers) and s not in helpers)
    helpers+=follower_helpers
    wide_caps=sorted(s for s in available if any(n in s for n in ('Transport14listenerRxCaps','29appendNativeLinkAdvertisement','Transport10phyCommand')))
    helpers.extend(s for s in wide_caps if s not in helpers)
    receive=[symbol for symbol in rx_symbols if symbol in available]
    bsd=[symbol for symbol in BSD if symbol in available]
    # The BSD callout claims a BA window under the gate, then delivers outside it.
    bsd += sorted(symbol for symbol in available if '16drainDiscoveryRxEv' in symbol)
    control_rx=[symbol for symbol in RX_CONTROL if symbol in available]
    bootstrap_rx=[symbol for symbol in RX_BOOTSTRAP if symbol in available]
    oob=[symbol for symbol in OOB if symbol in available]
    opening=[symbol for symbol in OPEN if symbol in available]
    retune=sorted(sym for sym in available if any(name in sym for name in
        ('Transport12nativeRetune', 'retuneListenerI27ItlListenerContextTransport',
         'Transport4sendEjPKvm', 'Transport14quiesceStation', 'Transport16configureStation',
         'ItlIwm14iwm_enable_txq', 'ItlIwm24awdlSharedCommandAllowed')))
    peer_lane=sorted(s for s in available if 'Transport17configurePeerLane' in s or 'Transport14retirePeerLane' in s or 'Transport14peerLaneTarget' in s)
    handshake=sorted(s for s in available if 'Transport16handshakeReplyAt' in s or 'recentBaAgreement' in s)
    ba=sorted(s for s in available if any(n in s for n in ('setPeerBaFilter','BaFilter7permits','Transport13peerBaCommand','Transport13servicePeerBa','servicePeerTxBa','awdlPeerBlockAck','baProgress','ItlNativeTxPair6finish','14PeerRxBaWindow','SharedNativeOrdered','SharedNativeExpireRxBa','SharedHardwareStopped','PeerLane9observeBa','PeerLane10adoptEarly','PeerLane13answerCurrent')))
    for symbol in dict.fromkeys(SYMBOLS+shared+helpers+receive+bsd+control_rx+bootstrap_rx+oob+opening+retune+peer_lane+ba+handshake):
        text = subprocess.check_output(['xcrun', 'llvm-objdump', '--macho', '--disassemble',
                                       '--dis-symname', symbol, str(binary)], text=True)
        assert symbol + ':' in text, symbol
        (out / (symbol + '.S')).write_text(text)
        rows[symbol] = frame(text)
    paths={'legacy_panic':SYMBOLS}
    if shared:
        callers=SYMBOLS[:5]+tx_symbols[:2]
        paths['qualification_tx']=SYMBOLS+[s for s in helpers if 'Transport9dataTrial' in s and not s.startswith('__ZZ')]
        paths['qualification_defer']=SYMBOLS[:5]+[s for s in helpers if 'dataTrial' in s or 'retireResidency' in s or 'waitResidency' in s]
        paths['shared_tx_wait']=SYMBOLS+tx_symbols[:2]+tx_symbols[3:]
        paths['shared_control_build']=callers+[tx_symbols[2]]+[s for s in helpers if 'buildSelfControl' in s]+tx_symbols[3:]
        if any('listenerRxCaps' in s for s in wide_caps):
            paths['wide_rx_advertisement']=paths['shared_control_build']+[s for s in wide_caps if 'phyCommand' not in s]
        paths['shared_scope_begin']=SYMBOLS[:5]+[tx_symbols[0]]+[s for s in helpers if '5beginE' in s]
        paths['shared_drained_tail']=callers+[s for s in helpers if 'reclaimed' in s or 'retireFlushed' in s or 'wireMatches' in s]
        paths['shared_late_completion']=callers+[s for s in helpers if 'lateTxSuccess' in s or 'reclaimedResponseCurrent' in s or 'wireMatches' in s]
        paths['shared_completion_record']=callers+[s for s in helpers if '8recordedE' in s]
        paths['shared_peer_import']=SYMBOLS[:5]+[tx_symbols[0]]+[s for s in helpers if 'importBootstrap' in s]
        paths['shared_data_window']=callers+[s for s in helpers if 'dataWindowCurrent' in s or 'localDataWindowCurrent' in s]
        paths['shared_final_data_window']=SYMBOLS+tx_symbols[:2]+[s for s in helpers if 'startFrame' in s or 'dataWindowCurrent' in s or 'localDataWindowCurrent' in s]
        visit=[s for s in helpers if 'dataVisitDelay' in s or '8consider' in s or '8follower' in s or 'currentFollower' in s]
        paths['shared_final_data_window']+=visit
        if any('tryNativeFollower' in s for s in helpers):
            paths['pair_submit']=paths['shared_final_data_window']+[s for s in helpers if 'tryNativeFollower' in s]
            paths['pair_account']=callers+[s for s in helpers if 'finishNativeFollower' in s or 'accountNativeReceipt' in s or 'reclaimedResponseCurrent' in s or 'wireMatches' in s]
            paths['pair_response']=[s for s in helpers if 'ItlNativeTxPair7receive' in s or 'wireMatches' in s]
        paths['shared_planning']=SYMBOLS[:5]+tx_symbols[:1]+[s for s in helpers if 'selectWindow' in s]+visit
        if any('tryNativeFollower' in s for s in helpers):
            paths['pair_planning']=paths['shared_planning']+[tx_symbols[1],SYMBOLS[5]]+[s for s in helpers if 'tryNativeFollower' in s]
        if any('bulkTxVisitFits' in s for s in helpers):
            window=[s for s in helpers if 'receiveWindowRemaining' in s or 'receiveGrantFits' in s]
            paths['bulk_visit_planning']=callers+[s for s in helpers if 'bulkTxVisitFits' in s]+window+visit
            paths['receive_feedback_hold']=SYMBOLS[:5]+tx_symbols[:1]+[s for s in helpers if 'awaitReceiveFeedback' in s]+window+visit
            paths['control_bulk_visit_planning']=paths['bulk_visit_planning']+[tx_symbols[1]]+[s for s in helpers if 'controlBulkVisitFits' in s]
        paths['shared_queue_claim']=SYMBOLS[:5]+tx_symbols[:1]+[s for s in helpers if 'takeWindowTx' in s]
        paths['shared_prepare']=callers+[s for s in helpers if 'prepareControl' in s]
        paths['shared_history_reuse']=callers+[s for s in helpers if 'roomResidency' in s]
        paths['shared_receive_history_reuse']=SYMBOLS[:5]+tx_symbols[:1]+[s for s in helpers if 'acquireReceiveResidency' in s or 'roomResidency' in s]
        paths['shared_request_clock']=callers+[s for s in helpers if '16acquireResidency' in s or 'beginResidency' in s]
        paths['shared_receive_refusal']=SYMBOLS[:5]+tx_symbols[:1]+[s for s in helpers if 'ShortReceiveRefusal' in s or 'waitResidency' in s]
        paths['shared_receive_request_clock']=SYMBOLS[:5]+tx_symbols[:1]+[s for s in helpers if 'acquireReceiveResidency' in s or 'beginResidency' in s]
        paths['shared_follower_rx']=SYMBOLS[:5]+tx_symbols[:1]+[s for s in helpers if 'receiveVisitDue' in s or '8follower' in s or 'currentFollower' in s]
        if any('nativeRetune' in s for s in retune):
            paths['shared_retune']=SYMBOLS[:5]+tx_symbols[:1]+retune+[s for s in wide_caps if 'phyCommand' in s]
        if peer_lane:
            paths['peer_lane_setup_retire']=SYMBOLS[:5]+tx_symbols[:1]+peer_lane+handshake+[s for s in retune if 'sendE' in s or 'iwm_enable_txq' in s or 'awdlSharedCommandAllowed' in s]
            if 'shared_retune' in paths:
                paths['shared_retune'] += [s for s in peer_lane if 'retirePeerLane' in s]
        if any('Transport13peerBaCommand' in s for s in ba):
            service=[s for s in ba if s.startswith('__ZN27ItlListenerContextTransport13servicePeerBa')]
            common=SYMBOLS[:5]+tx_symbols[:1]+service
            if handshake:
                paths['peer_ba_contention']=common+handshake
            paths['peer_ba_firmware']=common+[s for s in ba if s.startswith('__ZN27ItlListenerContextTransport13peerBaCommand')]+[s for s in retune if 'sendE' in s or 'awdlSharedCommandAllowed' in s]
            filter_frames=[s for s in ba if 'setPeerBaFilter' in s or 'BaFilter7permits' in s]
            paths['peer_ba_filter']=common+filter_frames+[s for s in retune if 'sendE' in s or 'awdlSharedCommandAllowed' in s]
            if 'shared_retune' in paths:
                paths['shared_retune']+=filter_frames
            paths['peer_ba_answer']=common+SYMBOLS[5:]+[s for s in helpers if 'startFrame' in s]+[s for s in ba if 'answerCurrent' in s or 'ownsAnswer' in s]
            ordered=[s for s in ba if 'awdlSharedNativeOrdered' in s]
            retiring=[s for s in peer_lane if 'retirePeerLane' in s]
            handoff=[s for s in ba if 'Window7advance' in s and 'retirePeerLane' in s]
            if retiring and ordered:
                paths['peer_handoff_delivery']=SYMBOLS[:5]+tx_symbols[:1]+retiring+handoff+ordered+receive[3:]
                paths['peer_handoff_delivery'] += [s for s in peer_lane if 'configurePeerLane' in s]
                paths['retune_handoff_delivery']=SYMBOLS[:5]+tx_symbols[:1]+[s for s in retune if 'nativeRetune' in s]+retiring+handoff+ordered+receive[3:]
            paths['peer_ba_receive']=receive+ordered+[s for s in ba if 'Window7receive' in s]
            paths['peer_ba_bar']=receive[:2]+ordered+receive[3:]+[s for s in ba if any(marker in s for marker in ('Window7advance','Window3bar','Window11consecutive')) and 'ListenerRxWire' in s]
            paths['peer_ba_expiry']=common+ordered+receive[3:]+[s for s in ba if 'Window7advance' in s and 'servicePeerBa' in s]
            expiry=[s for s in ba if 'SharedNativeExpireRxBa' in s]
            if expiry:
                paths['bsd_rx_ba_expiry']=bsd+expiry+ordered+receive[3:]
            tx_service=[s for s in ba if 'servicePeerTxBa' in s]
            if tx_service:
                paths['peer_tx_addba']=paths['peer_ba_answer']+tx_service
                paths['peer_tx_queue']=common+tx_service+[s for s in retune if 'sendE' in s or 'enable_txq' in s or 'awdlSharedCommandAllowed' in s]
                paths['peer_tx_block_ack']=[s for s in ba if 'awdlPeerBlockAck' in s or 'baProgress' in s or 'ItlNativeTxPair6finish' in s]
            paths['peer_ba_stop']=[s for s in ba if 'HardwareStopped' in s]
    paths['bootstrap_receive']=bootstrap_rx
    path_bytes={name:sum(rows[s]['conservative_bytes'] for s in path) for name,path in paths.items()}
    total=max(path_bytes.values())
    receive_total=sum(rows[s]['conservative_bytes'] for s in receive)
    bsd_total=sum(rows[s]['conservative_bytes'] for s in bsd)
    control_rx_total=sum(rows[s]['conservative_bytes'] for s in control_rx)
    oob_total=sum(rows[s]['conservative_bytes'] for s in oob)
    open_total=bsd_total+sum(rows[s]['conservative_bytes'] for s in opening)
    return {'binary': str(binary), 'sha256': hashlib.sha256(binary.read_bytes()).hexdigest(),
            'frames': rows, 'conservative_panic_path_bytes': total,'process_paths_bytes':path_bytes,
            'receive_application_bytes':receive_total,'bsd_callback_application_bytes':bsd_total,'control_receive_application_bytes':control_rx_total,
            'oob_application_bytes':oob_total,'bsd_open_application_bytes':open_total,
            'within_budget': all(r['allocation'] <= 2048 for r in rows.values()) and max(total,receive_total,bsd_total,control_rx_total,oob_total,open_total) <= 8192}

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('binary', type=Path)
    p.add_argument('--baseline', type=Path, required=True)
    p.add_argument('--output', type=Path, required=True)
    a = p.parse_args()
    # Check parsing of the large Darwin stack-probe sequence and normal frames.
    assert frame('\tpushq %rbp\n\tmovl $0x2748, %eax\n\tcallq ___chkstk_darwin\n\tsubq %rax, %rsp')['allocation'] == 10056
    assert frame('\tpushq %rbp\n\tsubq $0x88, %rsp')['allocation'] == 136
    assert frame('\tpushq %rbp\n\tmovq %rsp, %rbp\n\tpopq %rbp\n\tretq')['conservative_bytes'] == 16
    before = inspect(a.baseline, a.output / 'baseline')
    after = inspect(a.binary, a.output / 'candidate')
    result = {'baseline': before, 'candidate': after,
              'limits': {'per_frame_allocation': 2048, 'panic_path_conservative_sum': 8192},
              'limit': 'Static application frames, not an upper bound for kernel/interrupt stacks or all possible call paths.'}
    (a.output / 'stack-budget.json').write_text(json.dumps(result, indent=2) + '\n')
    assert after['within_budget'], result
    print(json.dumps({'baseline_bytes': before['conservative_panic_path_bytes'],
                      'candidate_bytes': after['conservative_panic_path_bytes'], 'passed': True}))

if __name__ == '__main__':
    main()
