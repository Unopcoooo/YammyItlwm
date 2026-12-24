#include <cassert>
#include <cstdio>
#include <cerrno>
#include "coexistence-native-abi.hpp"
#include "SharedManagementTx.hpp"
static uint64_t itlAwdlRocNowNs(){return 100;}
#define IWM_SCD_QUEUE_WRPTR(q) (100+(q))
#define IWM_SCD_QUEUE_RDPTR(q) (200+(q))
#define IWM_SCD_QUEUE_STATUS_BITS(q) (300+(q))
#define IWM_SCD_EN_CTRL 400
#define IWM_SCD_ACTIVE 500
#define IWM_DEVICE_SYSTEM_TIME_REG 501
#define IWM_SCD_TXFACT 502
#define IWM_SCD_GP_CTRL 503
#define IWM_FH_TCSR_CHNL_TX_CONFIG_REG(i) (1200+(i))
#define IWM_FH_TCSR_CHNL_TX_CREDIT_REG(i) (1300+(i))
#define IWM_FH_TSSR_TX_ERROR_REG 1400
#define IWM_FH_MEM_CBBC_QUEUE(q) (600+(q))
#define IWM_FH_TCSR_CHNL_NUM 8
#define IWM_FH_TSSR_TX_STATUS_REG 700
#define IWM_FH_TX_TRB_REG(i) (800+(i))
#define IWM_SCD_CONTEXT_QUEUE_OFFSET(q) (900+(q))
#define IWM_SCD_TX_STTS_QUEUE_OFFSET(q) (1000+(q))
#define IWM_SCD_TRANS_TBL_OFFSET_QUEUE(q) (1100+(q))
struct Com {uint32_t sc_generation=5,reads=0,expectedQueue=2,sched_base=0x10000;bool change=false;
 struct {int cur=1,tail=0,queued=1;struct {uint64_t paddr=0x123400;} desc_dma;} txq[19];
};
static uint32_t readRegister(Com *sc,unsigned reg){
 assert(reg==1203 || reg==1303 || reg==1400 || reg==600+sc->expectedQueue || reg==700 || (reg>=800 && reg<808));++sc->reads;return reg==600+sc->expectedQueue?0x1234:reg;
}
#define IWM_READ(sc,reg) readRegister(sc,reg)
struct Hal {Com com;uint64_t dmaEpoch=6;bool locked=false,lockOk=true;unsigned locks=0,unlocks=0,memCalls=0,failMemory=0;
 int iwm_nic_lock(Com*){++locks;locked=lockOk;return lockOk;}
 void iwm_nic_unlock(Com*){assert(locked);locked=false;++unlocks;}
 int iwm_read_mem(Com *sc,uint32_t address,void *out,int words){
  assert(!locked);++memCalls;
  assert((address==sc->sched_base+900+sc->expectedQueue && words==2) || (address==sc->sched_base+1000+sc->expectedQueue && words==4) || (address==sc->sched_base+1100+sc->expectedQueue && words==1));
  if(failMemory==memCalls)return EBUSY;
  assert(iwm_nic_lock(sc));auto data=static_cast<uint32_t*>(out);
  for(int i=0;i<words;++i)data[i]=address+uint32_t(i);
  iwm_nic_unlock(sc);return 0;
 }
 uint32_t iwm_read_prph(Com *sc,unsigned reg){assert(locked);++sc->reads;
  if(reg==500 && sc->change){++sc->sc_generation;++dmaEpoch;}
  assert(reg==100+sc->expectedQueue || reg==200+sc->expectedQueue || reg==300+sc->expectedQueue || reg==400 || (reg>=500 && reg<=503));return reg;
 }
};
struct Port {Hal *hal;unsigned queueId=2;ItlP2p::SharedManagementTx evidence;bool ready=true,station=true;
 bool current(){return ready && hal->com.sc_generation==5 && hal->dmaEpoch==6;}
 bool stationCurrent(){return station;}
#include "shared-management-scheduler-method.inc"
};
int main(){
 Hal h;Port p{};p.hal=&h;p.schedulerSnapshot(4);assert(!h.locks && !h.com.reads);
 p.ready=false;p.schedulerSnapshot(0);assert(p.evidence.scheduler[0].result==1 && !h.locks);
 p.ready=true;p.station=false;p.schedulerSnapshot(0);assert(!h.locks);
 p.station=true;h.lockOk=false;p.schedulerSnapshot(0);assert(p.evidence.scheduler[0].result==2 && !h.com.reads && !h.unlocks);
 h.lockOk=true;p.schedulerSnapshot(0);const auto &s=p.evidence.scheduler[0];
 assert(s.result==4 && s.writePointer==102 && s.readPointer==202 && s.queueStatus==302);
 assert(s.enableControl==400 && s.active==500 && s.descriptorBaseMatches==1);
 assert(s.hostCur==1 && !s.hostTail && s.hostQueued==1 && s.generationBefore==5 && s.generationAfter==5);
 assert(s.dmaBefore==6 && s.dmaAfter==6 && h.com.reads==21 && h.unlocks==4 && !h.locked);
 assert(s.memoryError==0 && s.context[0]==h.com.sched_base+902 && s.txStatus[3]==h.com.sched_base+1005);
 assert(s.ratidWord==h.com.sched_base+1102 && s.flowStatus==700 && s.flowTrb[7]==807 && h.memCalls==3);
 assert(!p.evidence.owner.pending && !p.evidence.submittedNs && !p.evidence.reclaimed);
 h.com.change=true;p.schedulerSnapshot(1);assert(p.evidence.scheduler[1].result==3);
 assert(p.evidence.scheduler[1].generationAfter==6 && p.evidence.scheduler[1].dmaAfter==7 && h.unlocks==5 && h.memCalls==3 && !h.locked);
 assert(p.evidence.scheduler[0].result==4 && !p.evidence.reclaimed && !p.evidence.owner.pending);
 Hal failed;Port f{};f.hal=&failed;failed.failMemory=2;f.schedulerSnapshot(0);
 assert(f.evidence.scheduler[0].result==5 && f.evidence.scheduler[0].memoryError==EBUSY && failed.memCalls==2 && !failed.locked);
 assert(!f.evidence.owner.pending && !f.evidence.reclaimed);
 Hal noBase;Port n{};n.hal=&noBase;noBase.com.sched_base=0;n.schedulerSnapshot(0);
 assert(n.evidence.scheduler[0].result==5 && n.evidence.scheduler[0].memoryError==EINVAL && !noBase.memCalls);
 Hal middle;Port mid{};mid.hal=&middle;mid.schedulerSnapshot(2);assert(mid.evidence.scheduler[2].result==4 && !middle.memCalls && middle.unlocks==1);
 assert(mid.evidence.scheduler[2].fhConfig==1203 && mid.evidence.scheduler[2].fhCredit==1303 && mid.evidence.scheduler[2].fhError==1400);
 Hal peer;Port peerPort{};peerPort.hal=&peer;peerPort.queueId=peer.com.expectedQueue=18;
 peer.com.txq[18].cur=7;peerPort.schedulerSnapshot(0);
 const auto &snapshot=peerPort.evidence.scheduler[0];
 assert(snapshot.result==4 && snapshot.hostCur==7 && snapshot.writePointer==118 && snapshot.readPointer==218);
 assert(snapshot.descriptorBaseMatches && snapshot.ratidWord==peer.com.sched_base+1118);
 using T=ItlP2p::SharedManagementTx;
 assert(T::managementAntenna(3,2,true)==2 && T::managementAntenna(3,2,false)==1);
 assert(!T::managementAntenna(1,2,true) && !T::managementAntenna(3,3,true) && !T::managementAntenna(3,0,true));
 assert(T::managementAntenna(4,4,true)==4 && !T::managementAntenna(0,2,false));
 puts("PASS actual scheduler sampler: owner/station admission, lock failure, bounded queue2 and queue18 reads, unlock, stale epoch rejection, no TX/retirement authority");
}
