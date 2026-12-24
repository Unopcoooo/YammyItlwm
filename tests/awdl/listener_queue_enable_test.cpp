#include <cassert>
#include <cerrno>
#include <vector>
#include "coexistence-native-abi.hpp"
#define AIRPORT_WCL 1
#define XYLog(...) ((void)0)
#define isset(x,y) ((x)&(y))
#define IWM_UCODE_TLV_CAPA_DQA_SUPPORT 1
#define IWM_AGG_SSN_TO_TXQ_IDX(x) ((x)&255)
#define IWM_SCD_CFG_ENABLE_QUEUE 1
#define IWM_HBUS_TARG_WRPTR 10
#define IWM_SCD_QUEUE_RDPTR(q) (20+(q))
#define IWM_SCD_CONTEXT_QUEUE_OFFSET(q) (30+(q)*8)
#define IWM_SCD_QUEUE_STATUS_BITS(q) (40+(q))
#define IWM_SCD_EN_CTRL 50
#define IWM_SCD_QUEUE_CTX_REG2_WIN_SIZE_POS 0
#define IWM_SCD_QUEUE_CTX_REG2_WIN_SIZE_MSK 127
#define IWM_SCD_QUEUE_CTX_REG2_FRAME_LIMIT_POS 16
#define IWM_SCD_QUEUE_CTX_REG2_FRAME_LIMIT_MSK (127<<16)
#define IWM_SCD_QUEUE_STTS_REG_POS_ACTIVE 3
#define IWM_SCD_QUEUE_STTS_REG_POS_TXF 0
#define IWM_SCD_QUEUE_STTS_REG_POS_WSL 4
#define IWM_SCD_QUEUE_STTS_REG_MSK 0x017f0000
#define IWM_FH_MEM_CBBC_QUEUE(q) (1000+(q))
#define IWM_READ(sc,reg) ((void)(reg),(sc)->base)
struct iwm_tx_ring {struct{uint64_t paddr=0x40000;}desc_dma;int cur=0,read=0,tail=0;};
struct iwm_softc {int agg_queue_mask=0,sc_mqrx_supported=1,cmdqid=0,sc_enabled_capa=1,sched_base=100; uint32_t base=0x400; iwm_tx_ring txq[IWM_MAX_QUEUES];};
namespace ItlP2p {struct ListenerStationLease {bool allow=true;struct QueueWriter {bool ok;QueueWriter(ListenerStationLease &s,bool relevant,bool):ok(!relevant||s.allow){}explicit operator bool()const{return ok;}};};}
struct ItlIwm {struct {bool protectedResources()const{return true;}}awdlSharedMacResources;ItlP2p::ListenerStationLease awdlListenerStation;struct {int action=11;struct{struct{int role=6;}ticket;}state;} awdlListenerContextTrace;
 bool owner=true;int error=0,ownerCalls=0;std::vector<int> writes;iwm_scd_txq_cfg_cmd wire{};
 bool awdlListenerQueueOwner(int,int,int,int,int,int){++ownerCalls;return owner;}
 void iwm_nic_assert_locked(iwm_softc*){}
 void iwm_write_prph(iwm_softc*,int r,int){writes.push_back(r);}
 void iwm_write_mem32(iwm_softc*,int r,int){writes.push_back(r);}
 int iwm_read_prph(iwm_softc*,int){return 1;}
 int iwm_send_cmd_pdu(iwm_softc*,int id,int,int n,void *p){assert(id==IWM_SCD_QUEUE_CFG && n==sizeof(wire));wire=*static_cast<iwm_scd_txq_cfg_cmd*>(p);writes.push_back(999);return error;}
 int iwm_enable_txq(iwm_softc*,int,int,int,int,int,int);
};
#define IWM_WRITE(sc,r,v) writes.push_back(r)
#include "listener-queue-enable-method.inc"
int main(){
 (void)&iwm_rx_packet_payload_len;
 for(int mode=0;mode<3;++mode){
  iwm_softc s;ItlIwm h;h.awdlListenerContextTrace.action=14;
  if(mode==1)h.owner=false;
  if(mode==2)s.base=0;
  const int result=h.iwm_enable_txq(&s,5,18,1,0,8,0);
  if(mode==0)assert(!result && h.wire.scd_queue==18 && h.wire.sta_id==5 && h.writes==std::vector<int>({10,999}));
  else assert(result==(mode==1?EBUSY:EIO) && h.writes.empty());
 }
 for(int ssn: {0,1,255}){iwm_softc s;ItlIwm h;s.txq[2].cur=ssn;assert(!h.iwm_enable_txq(&s,2,2,3,ssn,8,0));assert(h.ownerCalls==1 && h.writes==std::vector<int>({10,999}));assert(s.txq[2].cur==ssn && s.txq[2].tail==ssn && s.txq[2].read==ssn);assert(h.wire.scd_queue==2 && h.wire.tx_fifo==3 && h.wire.sta_id==2 && h.wire.tid==8 && !h.wire.aggregate && le16toh(h.wire.ssn)==ssn);}
 for(int mode=0;mode<4;++mode){iwm_softc s;ItlIwm h;if(mode==0)h.awdlListenerContextTrace.action=10;if(mode==1)h.awdlListenerContextTrace.state.ticket.role=2;if(mode==2)s.sc_enabled_capa=0;if(mode==3)h.owner=false;assert(!h.iwm_enable_txq(&s,2,2,3,0,8,0));assert(h.writes.size()>2 && h.writes.front()==10 && h.writes.back()==999);}
 {iwm_softc s;ItlIwm h;h.owner=false;h.awdlListenerStation.allow=false;assert(h.iwm_enable_txq(&s,2,2,3,0,8,0)==EBUSY && h.writes.empty());}
 {iwm_softc s;ItlIwm h;h.error=EIO;assert(h.iwm_enable_txq(&s,2,2,3,0,8,0)==EIO && h.writes==std::vector<int>({10,999}));}
}
