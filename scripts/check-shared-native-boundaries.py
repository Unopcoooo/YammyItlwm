#!/usr/bin/env python3
"""Regression assertions for the explicit, bounded shared native integration."""
from pathlib import Path

root = Path(__file__).resolve().parents[1]
awdl = root / 'itlwm/awdl'
trial = (awdl / 'SharedNativeTrialRuntime.hpp').read_text()
runtime = (awdl / 'SharedNativeRuntime.hpp').read_text()
transport = (awdl / 'SharedManagementTxRuntime.hpp').read_text()
context = (awdl / 'ListenerContextRuntime.hpp').read_text()
state = (awdl / 'SharedNativeDiscovery.hpp').read_text()
baseline = root.parent / 'public-beta-r26-20261111/itlwm/awdl'
for name in ('NativeControlAdapter.hpp', 'NativeLinkAdvertisement.hpp'):
    assert (awdl / name).read_bytes() == (baseline / name).read_bytes(), name
old_session=(baseline/'NativeDiscoverySession.hpp').read_text()
expected_session=old_session.replace('  const bool response=dnsResponse(eth,n);',
 '  const bool response=dnsResponse(eth,n);\n  const bool dns=n>=74&&eth[20]==17&&dataBe16(eth+54)==5353&&dataBe16(eth+56)==5353;')
expected_session=expected_session.replace('r.dnsBytes=uint16_t(n-62);r.checksum=dataBe16(eth+60);r.response=response;',
 'r.dnsBytes=dns?uint16_t(n-62):0;r.checksum=dns?dataBe16(eth+60):0;r.response=dns&&response;')
session=(awdl/'NativeDiscoverySession.hpp').read_text()
a=session.index(' // Remove the selected destination')
b=session.index(' bool receive(const uint8_t *frame',a)
unchanged=session[:a]+session[b:]
begin=unchanged.index(' // An advancing cumulative ACK')
end=unchanged.index(' bool offer(',begin)
unchanged=unchanged[:begin]+unchanged[end:]
unchanged=unchanged.replace('  if(replaceQueuedTcpControl(eth,n,now))return true;\n','')
expected_session=expected_session.replace('if(txCount==MaxQueued)','if(txCount>=MaxQueued)')
begin=unchanged.index(' // A pre-DMA window miss')
end=unchanged.index(' // Reinsert a failed',begin)
unchanged=unchanged[:begin]+unchanged[end:]
begin=unchanged.index(' bool queuedPacketCurrent(')
end=unchanged.index(' void discardExpiredTx(',begin)
unchanged=unchanged[:begin]+unchanged[end:]
unchanged=unchanged.replace(',closed=false,sharedBsd=false;',',closed=false;')
unchanged=unchanged.replace('if(queuedPacketCurrent(p,now))return;',
 'if(open&&!closed&&now>=startNs&&now>=p.at&&now-p.at<=QueuedLifetimeNs&&now<endNs)return;')
expected_session=expected_session.replace('peerWindowEnd=0;', 'peerWindowEnd=0,maxPeerTxQueueNs=0,maxPeerRxQueueNs=0;')
expected_session=expected_session.replace('--rxCount;if(fresh){out=p;return true;}', """--rxCount;
   if(fresh){
    if(sharedBsd && i>=0 && now-p.at>maxPeerRxQueueNs)maxPeerRxQueueNs=now-p.at;
    out=p;return true;
   }""")
expected_session=expected_session.replace('size_t n,uint8_t retries,uint8_t id,uint64_t now){','size_t n,uint8_t retries,uint8_t id,uint64_t now,uint64_t offered=0){')
expected_session=expected_session.replace('p.at=now;p.softwareRetries=uint8_t(retries+1);','p.at=sharedBsd && !(eth[0]&1) && offered?offered:now;p.softwareRetries=uint8_t(retries+1);')
expected_session=expected_session.replace('uint32_t model,uint32_t nowGp2){','uint32_t model,uint32_t nowGp2,uint8_t channel=6){')
expected_session=expected_session.replace('visits|=peer.channels.entries[i].channel==6','visits|=peer.channels.entries[i].channel==channel')
assert unchanged==expected_session
turn=trial[trial.index('const bool dataReceive='):trial.index('if(!acquireReceiveResidency(dataReceive))')]
assert 'd.peerPublished && d.peerSubmitted' in turn
assert 'if(!retireResidency()){n.residencyExit=decltype(n.residencyExit)::TxToRx;n.stopReason=7;break;}' in turn and 'continue;' in turn
assert 'if(!d.queuedPacketCurrent(packet,now))continue;' in state
# The measured multi-service fix changes only offer's record selection.
old_service=(baseline/'NativeMifService.hpp').read_text()
new_service=(awdl/'NativeMifService.hpp').read_text()
assert new_service[:new_service.index('    bool offer(')]==old_service[:old_service.index('    bool offer(')]
assert new_service[new_service.index('    size_t take('):]==old_service[old_service.index('    size_t take('):]
for proof in ('rev!=currentOobRevision()', 'memcmp(v,local,6)', 'memcmp(v+6,local,6)',
              'now>UINT64_MAX-200000000', 'total>sizeof(bytes)', 'if(dst->data)return false;',
              'v[end-3]!=0xc0||v[end-2]!=7', 'memcmp(v+2,a+9,1u+a[9])'):
    assert proof in new_service,proof
for proof in ('!p.nativeSession', '!p.tx.enabled', '!p.hardware.pending',
              'awdlSharedMacResources.current(', 'confirmedPresent(n.ticket)',
              'queueEvidence()==2', 'power.ready(n.ticket)', 'inGate()'):
    assert proof in runtime, proof
handoff=trial[trial.index(' if(!data){'):trial.index(' if(data && (!e.count')]
assert handoff.index('if(!retireResidency())return false;') < handoff.index('if(scanOnly())') < handoff.index('if(!roomResidency())return false;')
for proof in (
              'e.mayTransmit(n.ticket,gp2,false)', 'n.dataWindowCurrent(gp2,now)',
              'snapshot.take(', 'service.revision!=snapshot.revision',
              'receipt.residencyCompletion&&!receipt.residencyRevoked',
              'd.mifService.sent&&n.dataCompleted&&d.delivered',
              '(ready&&!d.controlRetired)', 'd.closed&&d.controlRetired'):
    assert proof in trial, proof
assert trial.index('n.stopping=true;n.dataPrepared=false;o.stop(') < trial.index('while((ItlSharedNativeControlBusy(')
assert 'native.preparedServiceRevision!=ItlAwdl::currentOobRevision()' in transport
assert transport.index('native.preparedServiceRevision!=') < transport.index('stage(slot,buffer,command,tfd,scheduler);doorbell()')
assert transport.index('native.dataWindowCurrent(gp2,itlAwdlRocNowNs(),&peerRemaining)') < transport.index('stage(slot,buffer,command,tfd,scheduler);doorbell()')
assert 'h->awdlListenerContextTrace.action==14)ok=nativeTrial()' in context
assert '(requested==14 || cleanup)' in context
assert 'peer.preparing=peer.prepared=peer.published=false;awdlNativeDiscovery.updatePeers();awdlNativeDiscoveryPublish();' in context
assert 'memset(&r,0,sizeof(r))' in state
assert 'end-now>nativeReceiveLimit(extended)' in state
assert 'RecordCapacity=ItlP2p::ListenerTimeEvent::Capacity' in state
assert trial.index('e.nativeData=true;')>trial.index('if(!n.begin(')
assert 'n.count>=n.RecordCapacity' not in trial and 'e.count>=ItlP2p::ListenerTimeEvent::Capacity' not in trial
assert '!itlSharedManagementTx && e.reuseHistory(t,queueIdle())' in context
assert 'IWM_DEVICE_SYSTEM_TIME_REG);h->iwm_nic_unlock' in context[context.index('    bool beginResidency('):context.index('    bool roomResidency(')]
assert 'RequestClockKnown' in context and 'RequestGp2' in context
assert '!(d.txCount&&e.eventSubmissionCurrent(e.uid(),2))' in trial
assert 'end-tick>=ItlAwdl::kSelfControlHorizonNs' in trial
assert 'itlAwdlRocNowNs()+2000000ULL<end)' in trial
discovery=(awdl/'NativeDiscoveryRuntime.hpp').read_text()
assert 's.mifService=awdlSharedNative.pendingService' in discovery
assert 'awdlSharedNative.bsdOpened=true;awdlSharedNativeLearnPeers()' in discovery
assert 'if(t.action==13 || t.action==14)' in context
print('PASS: two Beta contracts unchanged; session adds bounded DNS trace reads and shared window dequeue; MIF storage/expiry/take unchanged; strict selected-service and shared lifetime guards present')
