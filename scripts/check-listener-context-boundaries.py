#!/usr/bin/env python3
"""Static boundaries of the manual context and management transport trial; no hardware access."""
from pathlib import Path
import subprocess
R=Path(__file__).resolve().parents[1]
s=(R/'itlwm/awdl/ListenerContextRuntime.hpp').read_text()
for prohibited in ['iwm_init(', 'iwm_stop(', 'IWM_WRITE(', 'IWM_TX_CMD',
                   'awdlIbssExclusiveBegin(', 'awdlNativeSearchRequest(', 'setAwdlMasterChannel(']:
    assert prohibited not in s,prohibited
assert 'cmd.resp_pkt_len=sizeof(iwm_rx_packet)+sizeof(iwm_cmd_response)' in s
assert 'SharedMacResources::CommandScope scope' in s
assert 'ItlAwdlRocLifetime lifetime(this,getMainCommandGate(),getMainWorkLoop())' in s
assert 'ItlAwdlRocLifetime controllerLifetime' in s
assert 'before.v[CoexistenceSnapshot::Submitted]' in s
assert 'authoritativeMacCompletion(after->proof)' in s
assert 'IWM_UCODE_TLV_CAPA_DYNAMIC_QUOTA' in s
entry=(R/'AirportItlwm/AirportItlwmV2.cpp').read_text()
a=entry.index('    if(root && root->getObject("AWDLListenerContextTrial"))')
b=entry.index('    auto ibssProbe=',a)
block=entry[a:b]
assert 'kIOClientPrivilegeAdministrator' in block and 'root->getCount()!=1' in block
assert 'version->unsigned64BitValue()<1 || version->unsigned64BitValue()>15' in block
# The only caller is this explicit administrator property, never a startup/timer.
assert entry.count('hal->awdlListenerContextRequest(')==1
print('PASS context-only trial boundaries: manual admin entry; bounded ABI; lifetimes; scoped MAC/Binding/independent PHY; scoped station-only lifecycle; owned queue lifecycle; management TX delegated to isolated lane; no reset operations')

start=entry.index('#ifdef AIRPORT_VTD\n    if(root && root->getObject("AWDLListenerContextTrial"))')
legacy=entry[:start]+entry[b:]
helpers=entry[entry.index('bool ItlSharedNativeControlBusy('):entry.index('bool AirportItlwm::awdlControlPrepare(')]
assert 'OSDynamicCast(AirportItlwm,object)' in helpers and 'root->awdlControlSubmitDiagnostic(epoch)' in helpers
legacy=legacy.replace(helpers,'')
# The callback consumes the selected model and generation in both modes.
current_rx='if(hal&&hal->awdlNativeDiscoveryReady())\n                {uint64_t tick='
epoch_check='if(model.modelEpoch&&model.modelGeneration==hal->awdlNativeDiscovery.generation)\n                     have='
assert legacy.count(current_rx)==1 and legacy.count(epoch_check)==1
legacy=legacy.replace(current_rx,current_rx.replace('Ready())','Ready()&&hal->awdlProbeCounters)'))
legacy=legacy.replace(epoch_check,'have=')
legacy=legacy.replace('hal->awdlNativeDiscoveryModel(model);','hal->awdlProbeCounters->dataModelView(model);')
shared_disable='#ifdef AIRPORT_VTD\n                if(hal&&hal->awdlSharedNative.active){hal->awdlSharedNative.stopping=true;hal->awdlNativeDiscoveryStop();}\n#endif\n'
assert legacy.count(shared_disable)==1
legacy=legacy.replace(shared_disable,'')
published='hal->awdlNativeDiscovery.peers[peerSlot].published=true;hal->awdlNativeDiscovery.updatePeers();'
assert legacy.count(published+'hal->awdlNativeDiscoveryPublish();')==1
legacy=legacy.replace(published+'hal->awdlNativeDiscoveryPublish();',published)
# The bounded shared pre-BSD OOB path must normalize exactly to C40's callback.
# Check the small allowlisted delta, then keep the full older native comparison.
a=legacy.index('IOReturn ItlAwdlInterface::setAWDL_OOB_AUTO_REQUEST(')
b=legacy.index('IOReturn AirportItlwm::awdlPublishNativeControlState()',a)
old_entry=subprocess.check_output(['git','show','b8ccbd2:AirportItlwm/AirportItlwmV2.cpp'],cwd=R,text=True)
c=old_entry.index('IOReturn ItlAwdlInterface::setAWDL_OOB_AUTO_REQUEST(')
d=old_entry.index('IOReturn AirportItlwm::awdlPublishNativeControlState()',c)
old_oob=old_entry[c:d];new_oob=legacy[a:b]
import hashlib
assert hashlib.sha256(old_oob.encode()).hexdigest()=='a30fe16249481e9a637fbb0f34f00a796211873b1263a1c9f64cf930104495b7'
assert hashlib.sha256(new_oob.encode()).hexdigest()=='a6ebbe3c949a5707c24ed71554180ce82becbf1fc65aa194cc66a6522f955bde'
assert 'hal->awdlSharedNativeCurrent()&&controller->awdlControlAllowsWarmParams' in new_oob
assert 'n.pendingService.offer(bytes,count,n.local,revision,n.epoch,n.ticket.generation,now,sharedLocalTemplate)' in new_oob
assert 'OSData::withBytes' in new_oob and 'ItlNativePmVirtualInterface(pm)==this' in new_oob
legacy=legacy[:a]+old_oob+legacy[b:]
sample_begin=legacy.index('    bool backendLive=hal&&hal->awdlNativeSearchEnabled();')
sample_end=legacy.index('    ITL_CONTROL_SAMPLE(9,backendLive);',sample_begin)+len('    ITL_CONTROL_SAMPLE(9,backendLive);')
assert 'hal->awdlNativeSearch.matches(job->epoch)' in legacy[sample_begin:sample_end] and 'hal->awdlSharedNativeCurrent(true)' in legacy[sample_begin:sample_end]
legacy=legacy[:sample_begin]+'    ITL_CONTROL_SAMPLE(9,hal&&hal->awdlNativeSearchEnabled());'+legacy[sample_end:]
scan_begin=legacy.index('hal->awdlNativeSearch.matches(epoch);\n#ifdef AIRPORT_VTD\n        // Keep the bound BSD')
scan_end=legacy.index('        ready=ready&&hal->awdlNativeDiscoveryReady();',scan_begin)+len('        ready=ready&&hal->awdlNativeDiscoveryReady();')
scan=legacy[scan_begin:scan_end]
assert 'if(ready && discoveryBound && hal->awdlNativeDiscovery.open' in scan and 'hal->awdlSharedNativeCurrent(true)' in scan
assert 'pausedForScan=true;return;' in scan
legacy=legacy[:scan_begin]+'hal->awdlNativeSearch.matches(epoch)&&hal->awdlNativeDiscoveryReady();'+legacy[scan_end:]
legacy=legacy.replace('bool pausedForScan=false;bool ready=false;', 'bool ready=false;').replace('    if(pausedForScan)return;\n','')
assert legacy==subprocess.check_output(['git','show','cadad91:AirportItlwm/AirportItlwmV2.cpp'],cwd=R,text=True)
print('PASS native callbacks unchanged except typed shared dispatcher/model/disable hooks')
rx=(R/'itlwm/hal_iwm/rx.cpp').read_text()
a=rx.index('iwm_rx_mpdu_mq(struct iwm_softc *sc')
b=rx.index('iwm_rx_pkt_valid(',a)
assert rx[a:b].index('awdlListenerRxWire(')<rx[a:b].index('iwm_rx_hwdecrypt(')
assert 'if(awdlListenerRxWire(pktdata,diagnosticWireLength)){mbuf_freem(m);return;}' in rx[a:b]
assert 'if(action==4 && !awdlListenerRx.qualified)return kIOReturnNotReady;' in s
assert 'IWM_MAC_FILTER_IN_PROMISC' not in s
assert 'commandSleep(&o,deadline,THREAD_UNINT)' in s
assert 'if(!owned && (o.generation!=' in s
assert 'FilterConfigured' in s and 'Quarantined' in s
print('PASS RX boundaries: ownership-gated AWDL quarantine before STA decrypt; STA delivery isolated; successful observation required first')

assert "if(!awdlSharedMacResources.owns(trace.state.ticket) &&" in s

assert 'independentListenerBinding' in (R/'itlwm/awdl/ListenerContextTrial.hpp').read_text()
assert 'phyCommand(*original,true)' in s and 'ieee80211_ref_node' in s and 'ieee80211_release_node' in s
assert 'acceptPhyCompletion' in s and 'own.ref' in s and 'trace.admissionReasons=stationReasons()' in s
assert '(action==6 || action==7 || action==8 || action==9 || (action==10 || action==11)) && !trace.separateQualified' in s
print('PASS independent PHY: referenced node, scoped native ACK, exact preimage restore, no STA PHY edit, lifecycle qualification before RX')

assert 'listenerStationReply(r,trace.state.ticket,add)' in s
assert 'pool.acquire(t,queueIdle())' in s and 'pool.release(t,queueIdle())' in s
assert 'awdlListenerStation.blocks' in s
q=(R/'itlwm/hal_iwm/tx.cpp').read_text()
for name in ['iwm_enable_ac_txq(', 'iwm_enable_txq(']:
 a=q.index(name);b=q.index('\nint ItlIwm::',a+1)
 body=q[a:b]
 assert body.index('QueueWriter listenerLane')<body.index('IWM_WRITE(')
 assert body.index('if(!listenerLane)return EBUSY')<body.index('IWM_WRITE(')
print('PASS station-only boundary: queue writer exclusion before hardware writes; queue admission guarded; DMA/epoch and real reply checked')

assert 'h->iwm_enable_txq(&h->com,2,2,q.tx_fifo,le16toh(q.ssn),8,0)' in s
assert 'listenerQueueReply(r,trace.state.ticket)' in s
assert 'if(!pool.queueClear())' in s

a=s.index('    bool stationTrial()')
b=s.index('    ItlP2p::SharedReply queueCommand',a)
assert s[a:b].index('queueCommand(true)')<s[a:b].index('send(IWM_ADD_STA')
assert 'if(!cleanup && action>=8)awdlIbssPassiveTraceStart();' in s
print('PASS IWM queue-before-station ordering and existing passive fault recorder armed at trial time')

shared=(R/'itlwm/awdl/SharedManagementTxRuntime.hpp').read_text()
assert shared.index('evidence.begin(')<shared.index('stage(slot,buffer,command,tfd,scheduler);doorbell();')
assert 'p->evidence.owner.quarantine();p->evidence.error=124' in s
assert 'responseMatches(packet,uint32_t(com.sc_generation),dmaEpoch,p->ticket.serial)' in shared
assert 'p->matching(packet->hdr.idx)' in shared
assert 'iwm_reset_rx_ring(&com,&com.rxq)' in shared
assert 'awdlSharedManagementResponse(pkt)' in (R/'itlwm/hal_iwm/mac80211.cpp').read_text()
assert 'that->awdlSharedManagementStopped();' in (R/'itlwm/hal_iwm/ItlIwm.cpp').read_text()
assert 'activeTransmitAllowed()' in s and 'm.permitsActiveIbss(149,uint32_t(h->com.sc_generation))' in shared
assert 'refreshPermission()' in s and 'h->iwm_send_update_mcc_cmd(&h->com,"ZZ")' in s
assert s.index('if(!transport.refreshPermission())')<s.index('runListenerContextTrial(transport,awdlSharedMacResources,trace.state)')
assert 'IWM_UCODE_TLV_CAPA_LAR_MULTI_MCC' in s
assert 'channel6ProfileAllowed' in shared and 'targetChannel==6?3:0' in shared
assert 'pool.release(t,queueIdle())' in s and 'out[1]==out[3]' in s
print('PASS management TX: explicit admin action9; current channel permission; owner before doorbell; exact reply and mbuf identity; no timeout free; detach/physical-stop path; nonzero idle cursors')

assert shared.index('evidence.observeResponse(')<shared.index('if(packet->hdr.qid!=2)return false;')
model=(R/'itlwm/awdl/SharedManagementTx.hpp').read_text()
a=model.index('    void observeResponse(');b=model.index('    void completed(',a)
for forbidden in ['owner.complete(', 'deviceQuiesced(', 'reclaim(', 'IWM_WRITE(', 'OSData', 'withCapacity']:
 assert forbidden not in model[a:b],forbidden
assert 'if(!p || !owner.pending)return;' in model[a:b]
assert 'lastLaneBytes<sizeof(lastLane)?lastLaneBytes:sizeof(lastLane)' in model[a:b]
print('PASS bounded pre-validation TX observations: pending only, full queue byte retained, no allocation or completion/retirement authority')

passive=(R/'itlwm/awdl/IbssLifecycleTraceRuntime.hpp').read_text()
a=passive.index('void ItlIwm::awdlIbssPassiveTraceStart()');b=passive.index('// Called only',a)
assert passive.index('set(ItlIbss::ExperimentObservation::PassiveTrace,1)',a)<passive.index('armLifecycle(',a)
for forbidden in ['IWM_WRITE(', 'iwm_send_', 'iwm_read_', 'armed=true', 'commandSleep(']:
 assert forbidden not in passive[a:b],forbidden
print('PASS manual fault recorder enables capture and bounded deadline without RF, hardware reads or active experiment arming')

a=shared.index('    void schedulerSnapshot(');b=shared.index('    void publish()',a)
sampler=shared[a:b]
for forbidden in ['iwm_write_', 'IWM_WRITE(', 'iwm_send_', 'reclaim(', 'doorbell(', 'owner.complete(', 'deviceQuiesced(']:
 assert forbidden not in sampler,forbidden
assert sampler.index('if(!current() || !stationCurrent())return;')<sampler.index('iwm_nic_lock')<sampler.index('iwm_read_prph')<sampler.index('iwm_nic_unlock')
assert shared.index('schedulerSnapshot(0);')<shared.index('evidence.begin(')
assert 'p->schedulerSnapshot(1);p->evidence.owner.quarantine();' in s
print('PASS bounded scheduler reads: current owner/STA and native NIC lock; no configuration writes, TX retry, completion acceptance or DMA release')

assert sampler.index('iwm_nic_unlock')<sampler.index('s.memoryError=sc.sched_base?hal->iwm_read_mem')
assert sampler.count('hal->iwm_read_mem(')==3
assert 'IWM_FH_TCSR_CHNL_NUM==8' in sampler and 'for(unsigned i=0;i<8;++i)' in sampler
assert 's.result=!stable?3:s.memoryError?5:4;' in sampler
print('PASS bounded SCD SRAM/FH stall evidence: own native memory locks, exact 2/4/1 words, zero-base/read-error/stale-epoch invalidation, no configuration writes')

assert 'if(!ItlP2p::listenerManagementMode(action))return;' in s
rxPolicy=(R/'itlwm/awdl/ListenerRxObservation.hpp').read_text()
assert 'mode==4 || mode==6 || mode==9' in rxPolicy and 'filterConfigured=listenerManagementMode(m)' in rxPolicy
assert '!memcmp(c->bssid_addr,awdlBssid,6)' in shared
assert 'le32toh(c->filter_flags)==ItlP2p::listenerRxFilter(ticket.role,trace.action)' in shared
print('PASS management TX reuses bounded action6 MAC filter/BSSID with matching owner-gated RX quarantine and exact publication precondition; no promiscuous delivery')

assert 'if(action>=9)ItlP2p::listenerTxProfile(cmd,twoGhz())' in s
assert s.index('applyPower()!=ItlP2p::SharedReply::Accepted')<s.index('const auto queueReply=queueCommand(true)')
assert 'listenerPowerReply(r,trace.state.ticket)' in s and 'trace.appendCommand()' in s
trace=(R/'itlwm/awdl/ListenerContextTrace.hpp').read_text()
assert 'active!=Invalid || count>ListenerCommandCapacity' in trace
assert 'power.ready(ticket)' in shared and 'listenerTxProfileMatches(*c,targetChannel==6)' in shared
retire=(R/'itlwm/awdl/SharedMacRetirement.hpp').read_text()
assert retire.index('t.noDataResources(ticket)')<retire.index('t.restorePhy(ticket)')<retire.index('t.restorePower(ticket)')<retire.index('resources.release(ticket')
guard=(R/'itlwm/awdl/SharedMacRuntime.hpp').read_text()
assert guard.index('cmd->id==IWM_POWER_TABLE_CMD')<guard.index('if(!awdlSharedMacResources.protectedResources())return true;')
assert 'trace.power.permits(t,le16toh(c.flags))' in guard
assert 'if (getMainWorkLoop()->inGate() && awdlListenerContextTrace.power.deferPolicy()) return 0;' in (R/'itlwm/hal_iwm/power.cpp').read_text()
assert 'awdlListenerContextTrace.power.hardwareStopped(dmaEpoch)' in guard
print('PASS complete LISTENER initialization: action9 TX profile, device PS before queue, exact command receipt, all-writer guard, latest-policy restore after context retirement, physical-stop release')

assert '(action==10 || action==11)?controlTrial():managementTrial()' in s
assert '(metadata.macPhyIndex&15)' in s and '(metadata.macPhyIndex>>4)' in s and 'metadata.channel==n.radioChannel' in s and 'metadata.channel==control.radioChannel' in s
assert 'control.observe(' in s and 'awdlSharedMacResources.current(' in s
assert 'c.publish(frame,bytes,proof,freshNow)' in s and 'c.complete(h->awdlListenerContextTrace.management)' in s
assert 'residency.mayTransmit(ticket,freshGp2,false)' in s and 'acquireResidency(gp2)' in s
assert 'residency.mayTransmit(ticket,gp2,probe)' in shared
assert 'if(!retireResidency())return false;' in s and 'endWhilePending' in s
assert 'h->iwm_flush_tx_path(&h->com,1<<p->queueId)' in s and 'Flush ACK never authorizes DMA reclamation' in s
assert 'awdlListenerContextTrace.residency.hardwareStopped(dmaEpoch)' in guard
assert 'p->held' in s and '!p->evidence.owner.pending' in s
assert 'buildFollowingPeriodicControl' in (R/'itlwm/awdl/SharedControlSession.hpp').read_text()
assert 'uint16_t(length)' in shared and 'frameBytes' in model
assert 'awdlIbssScheduledTick(' not in s
print('PASS shared control: manual action10, owned channel6 RX model, bounded follower builder and one-pending completion; no exclusive scheduler bypass')

assert "action==11?6:2" in s
assert "listenerQueueCommand(enable,h->awdlListenerContextTrace.state.ticket.role)" in s

control=s[s.index('    bool controlTrial('):s.index('    bool flushExpiredManagement(')]
assert control.index('retireResidency()')<control.index('prepareControl(frame,bytes)')<control.index('acquireResidency(gp2)')<control.index('const auto freshGp2')<control.index('c.publish(frame,bytes,proof,freshNow)')
assert 'releaseControl();' in control
start=shared[shared.index('    bool startFrame('):shared.index('    // Raw scheduler observations')]
assert start.index('replacePrepared(frame,length,buffer)')<start.index('monitorStationDescriptor(')<start.index('controlTimestampCurrent(buffer.frame,length,gp2)')<start.index('evidence.begin(')<start.index('stage(slot,buffer,command,tfd,scheduler);doorbell();')
assert 'if(!retireResidency())' in control
assert 'const bool started=acquireResidency(gp2);' in control
assert 'deferWarmupToNextEvent' in control and 'uidKnown' in control
assert control.index('deferWarmupToNextEvent')<control.index('if(action==11 && !c.warmupDone)')
assert 'c.lastBuildFailure==5)c.resetWarmupAdmission()' in control
assert 'residency.noteReceive(' in s and 'commandWakeup(&control,false)' in s
lease=(R/'itlwm/awdl/ListenerTimeEvent.hpp').read_text()
assert 'ReceiveFragments=2' in lease and 'e.witnesses' in lease and '!e.unexpectedFragments' in lease
assert 'now-e.admissionBeforeNs>=2000000ULL' not in lease and 'e.flushAttempted' in lease
wait=s[s.index('    bool managementTrial('):s.index('    bool prepareControl(')]
assert 'if(action!=11)p->publish();' in wait
assert 'p->evidence.completedNs<p->evidence.freshDeadlineNs' not in wait
assert 'eventDurationNs' in wait and 'read(residency.events[residency.count-1].add+28)' in wait and 'flushExpiredManagement();' in wait
print('PASS prepared control: legacy type9 retained; action11 primes in NORMAL ROC then uses fresh nonfragmented management START, fresh mapped payload/final gate before doorbell, bounded completion deadline and queue-only DROP, no ACK-based free')

assert 'NotificationCapacity=2+2*ReceiveFragments' in lease
assert 'e.fragmentOpen' in lease and 'uint32_t(gp2-e.fragmentStartGp2)' in lease
assert 'p->evidence.residencyRevoked=1;getMainCommandGate()->commandWakeup(p,false)' in s
assert 'p->evidence.residencyCompletion' in shared and 'lease.submissionCurrent(' in shared
assert start.index('evidence.residencyFragment=')<start.index('evidence.begin(')
assert 'p->evidence.residencyRevoked' in wait and 'action==11?p->evidence.residencyCompletion' in wait
print('PASS fragment lifecycle: explicit host boundaries, bounded storage, open-fragment/RX admission, final submission tag, pending revoke wake, completion snapshot and independent DMA retirement')

rx=s[s.index('bool ItlIwm::awdlListenerRxWire('):s.index('// IWM context-only')]
assert 'home=mif && ticket.role==6 && awdlSharedMacResources.homeReceive' in rx
assert 'if(roc && awdlListenerContextTrace.residency.noteReceive' in rx
assert 'const bool accepted=(roc || home) && control.observe' in rx
assert 'control.recordMif(' in rx and 'control.current(' in rx
resources=(R/'itlwm/awdl/SharedMacResources.hpp').read_text()
a=resources.index('    bool homeReceive(');b=resources.index('    Ticket reserve(',a)
for required in ['current(t,l,g,dma)','channel!=home->command.channel','knownMacFact(*mac)','mac->command.role!=5','b.phy==t.homePhy','member==mac->command.context']:
 assert required in resources[a:b],required
assert 'mifReceipts[3]' in (R/'itlwm/awdl/SharedControlSession.hpp').read_text()
print('PASS home sync input: current owner/native STA/binding/home-channel contract, MIF only, ROC-only residency witness and bounded raw ingress evidence')

a=lease.index('    bool reset(');b=lease.index('    bool beginAdd(',a)
assert '*this={}' not in lease[a:b] and 'for(auto &e:events)e={};' in lease[a:b]
print('PASS event reset preserves defaults in place without a whole-lease stack temporary; Release binary stack budget is a separate required check')
