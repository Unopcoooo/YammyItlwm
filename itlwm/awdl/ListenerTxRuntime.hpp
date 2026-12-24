#pragma once
#include "SingleFrameAdapter.hpp"
#include "Channel6Policy.hpp"
#include "ListenerDmaRuntime.hpp"
struct ItlListenerTxPort : ItlListenerDma {
 ItlIbss::SingleFrameAdapter<ItlListenerTxPort,true> adapter;
 unsigned rejectionDetail=0,calls=0;bool retiring=false,stopEvidence=false,mismatch=false;
 explicit ItlListenerTxPort(ItlIwm *h):ItlListenerDma(h),adapter(*this){}
 void record(const char *name,uint32_t value){
  if(!strcmp(name,"AWDLIbssTxRejectStage"))hal->awdlIbssExperimentEvent(57,9,int(value),rejectionDetail,0);
 }

 bool inGate(){return hal->getMainWorkLoop()->inGate();}
 uint32_t generation(){return uint32_t(hal->com.sc_generation);}
 uint64_t now(){return itlAwdlRocNowNs();}
 bool refuse(unsigned detail){rejectionDetail=detail;return false;}
 static unsigned radioRejection(ItlIwm *hal,bool requireLease){
#ifndef AIRPORT_VTD
  return (1);
#else
  auto sc=&hal->com;auto &state=hal->awdlIbssExclusive;const auto &s=state.session;
  if(!hal->getMainWorkLoop()->inGate())return (10);
  if(hal->dmaDetaching)return (12);
  if(!hal->awdlProbeCounters)return (13);
  if(!hal->awdlListenerTxActive()||!state.ownsRadio)return (14);
  if(state.operation)return (15);
  if(state.resetRequested)return (16);
  if(state.phase!=ItlIbss::ExclusivePhase::FirmwareReady)return (17);
  if(!s.valid())return (18);
  if(s.needsReset)return (19);
  if(s.commandInFlight)return (20);
  if(!s.macAdded)return (21);
  if(!s.binding)return (22);
  if(s.bcast)return (23);
  if(!s.mcast)return (24);
  if(s.bcastQueue)return (25);
  if(!s.mcastQueue)return (26);
  if(!s.quotaConfigured)return (27);
  if(uint32_t(hal->com.sc_generation)!=s.generation)return (28);
  if(requireLease && itlAwdlRocNowNs()>=state.deadline)return (29);
  if(s.mac.channel!=6)return (30);
  if(!sc->sc_pcitag)return (31);
  if(!(sc->sc_pcitag->configRead16(kIOPCIConfigCommand)&kIOPCICommandBusMaster))return (32);
  if(!sc->sc_uc.uc_intr)return (33);
  if(!sc->sc_uc.uc_ok)return (34);
  if(sc->sc_uc_current!=IWM_UCODE_TYPE_REGULAR)return (35);
  if(!(sc->sc_ic.ic_if.if_flags&IFF_UP))return (36);
  if(sc->sc_ic.ic_state!=IEEE80211_S_INIT)return (37);
  if(sc->ns_nstate!=IEEE80211_S_INIT)return (38);
  if(hal->awdlScanSubmitting)return (39);
  if(hal->awdlAuxTx.pending)return (40);
  if(ItlAwdl::gEngine.running)return (41);
  if((sc->sc_flags&(IWM_FLAG_HW_ERR|IWM_FLAG_RFKILL|IWM_FLAG_SHUTDOWN|IWM_FLAG_SCANNING|IWM_FLAG_BGSCAN|IWM_FLAG_MAC_ACTIVE|IWM_FLAG_BINDING_ACTIVE|IWM_FLAG_STA_ACTIVE|IWM_FLAG_TE_ACTIVE)))return (42);
  if(!isset(sc->sc_enabled_capa,IWM_UCODE_TLV_CAPA_DQA_SUPPORT))return (43);
  if(!isset(sc->sc_ucode_api,IWM_UCODE_TLV_API_STA_TYPE))return (44);
  auto phy=&sc->sc_phyctxt[s.resources.phy];
  if(phy->id!=s.resources.phy)return (60);
  if(phy->color!=s.phyColor)return (61);
  if(!phy->channel)return (62);
  if(ieee80211_chan2ieee(&sc->sc_ic,phy->channel)!=6)return (63);
  if(phy->channel->ic_freq!=2437)return (64);
  if((phy->channel->ic_flags&ItlIbss::Channel6NativeDenied))return (65);
  if((phy->channel->ic_flags&ItlIbss::Channel6NativeRequired)!=ItlIbss::Channel6NativeRequired)return (66);
  using D=ItlIbss::ExperimentObservation;const auto &d=hal->awdlProbeCounters->ibss;
  ItlIbss::MccChannelProfile m;m.decoded=d.get(D::MccProfileVersion)==1&&d.get(D::MccDecoded);m.generation=d.get(D::MccGeneration);
  m.status=d.get(D::MccStatus);m.present=uint8_t(d.get(D::MccPresent));m.flags6=d.get(D::MccFlags6);
  const auto c=&sc->sc_ic.ic_channels[6];
  if(!ItlIbss::channel6ProfileAllowed(6,c->ic_freq,c->ic_flags,d.get(D::NvmFlags6),d.get(D::NvmChannelFlagsVersion)==1,m,uint32_t(hal->com.sc_generation)))return (80);
  return 0;
#endif
 }
 bool healthy(){rejectionDetail=retiring?11:radioRejection(hal,true);return !rejectionDetail;}
 bool snapshot(ItlIbss::TxContext &c){
  if(!healthy())return false;auto sc=&hal->com;auto &s=hal->awdlIbssExclusive.session;
  c.resources=s.resources;c.generation=generation();c.slot=unsigned(sc->txq[2].cur);c.now=now();c.leaseEnd=hal->awdlIbssExclusive.deadline;
  uint8_t valid=hal->iwm_fw_valid_tx_ant(sc);c.antenna=uint8_t(valid&uint8_t(-valid));// Actual exclusive channel6 is 2.4GHz management: native coex.cpp priority3.
  // Do not derive this from the old ordinary-STA ic_bss channel.
  c.coexistPriority=3;c.healthy=true;c.ringEmpty=ringIdle(c.slot);if(!c.antenna)return refuse(90);if(!c.ringEmpty)return refuse(91);return true;
 }
 bool revalidate(const ItlIbss::TxContext &c,uint64_t &time){
  time=now();if(!healthy())return false;
  if(memcmp(hal->awdlIbssExclusive.session.mac.source,hal->com.sc_ic.ic_myaddr,6))return refuse(126);
  if(!hal->awdlListenerTxWindowValid())return refuse(125);
  if(c.generation!=generation())return refuse(120);
  if(c.leaseEnd!=hal->awdlIbssExclusive.deadline)return refuse(121);
  if(!ringIdle(c.slot))return refuse(122);
  const auto &a=c.resources;const auto &b=hal->awdlIbssExclusive.session.resources;
  if(!(a.mac==b.mac&&a.tsf==b.tsf&&a.phy==b.phy&&a.mcastSta==b.mcastSta&&a.bcastSta==b.bcastSta&&a.mcastQueue==b.mcastQueue&&a.bcastQueue==b.bcastQueue&&a.exclusivelyReserved==b.exclusivelyReserved))return refuse(123);
  if((hal->iwm_fw_valid_tx_ant(&hal->com)&c.antenna)!=c.antenna)return refuse(124);
  return true;
 }
 bool prepareBuffer(const uint8_t *frame,size_t length,Buffer &b){
#ifndef AIRPORT_VTD
  return refuse(1);
#else
  rejectionDetail=prepare(frame,length,hal->com.sc_ic.ic_myaddr,b);return !rejectionDetail;
#endif
 }
 void stage(const ItlIbss::TxContext &c,Buffer &b,const iwm_device_cmd &command,const iwm_tfd &tfd,uint16_t scheduler){
  ItlListenerDma::stage(c.slot,b,command,tfd,scheduler);
 }
 void doorbell(const ItlIbss::TxContext &){ItlListenerDma::doorbell();record("AWDLIbssTxSubmitted",1);}
 void reclaim(const ItlIbss::TxContext &c,Buffer &b){
  if(!ItlListenerDma::reclaim(c.slot,c.resources.mcastSta,b)){mismatch=true;record("AWDLIbssTxMismatch",1);hal->awdlIbssExclusive.resetRequested=true;return;}
  record("AWDLIbssTxReclaimed",1);
 }
 bool flush(uint32_t mask){
  if(!inGate() || hal->getMainWorkLoop()->onThread() || mask!=(1u<<2))return false;
  ItlIbss::CommandScope authority(hal->awdlIbssExclusive.commandAuthority,reinterpret_cast<uintptr_t>(current_thread()));
  if(!authority)return false;record("AWDLIbssTxFlushRequested",1);bool ok=!hal->iwm_flush_tx_path(&hal->com,int(mask));if(!ok)record("AWDLIbssTxFlushFailed",1);return ok;
 }
 bool stopProof(const ItlIbss::TxContext &c){return stopEvidence&&inGate()&&hal->com.sc_pcitag&&!(hal->com.sc_pcitag->configRead16(kIOPCIConfigCommand)&kIOPCICommandBusMaster)&&matching(c.slot);}
};
static ItlListenerTxPort *itlListenerTxPort=nullptr;
