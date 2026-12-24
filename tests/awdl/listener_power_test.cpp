#include <cassert>
#include <initializer_list>
#include <cstdio>
#include <cstring>
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include "coexistence-native-abi.hpp"
#pragma clang diagnostic pop
#include "ListenerContextTrace.hpp"
using namespace ItlP2p;
constexpr int IEEE80211_M_MONITOR=8;
struct Hal {ListenerContextTrace awdlListenerContextTrace;
 struct {struct {int ic_opmode=1;}sc_ic;}com;
};
struct Port {Hal *h;bool clean=true,changePolicy=false,stop=false;unsigned sends=0;SharedReply reply=SharedReply::Accepted;
 bool noDataResources(const SharedMacResources::Ticket &){return clean;}
 SharedReply send(uint32_t id,const void *wire,size_t n){
  ++sends;assert(id==IWM_POWER_TABLE_CMD && n==4);auto &p=h->awdlListenerContextTrace.power;
  auto t=h->awdlListenerContextTrace.state.ticket;auto c=static_cast<const iwm_device_power_cmd*>(wire);
  assert(!c->reserved && p.permits(t,le16toh(c->flags)));
  assert(p.deferPolicy()); // Native PM reentry must defer, including during restore.
  if(changePolicy){changePolicy=false;h->com.sc_ic.ic_opmode=IEEE80211_M_MONITOR;}
  if(stop)p.hardwareStopped(t.dmaEpoch+1);
  return reply;
 }
#include "listener-power-methods.inc"
};
static SharedMacResources::Ticket ticket(){SharedMacResources::Ticket t;t.serial=1;t.generation=7;t.dmaEpoch=11;t.separate=true;t.role=2;return t;}
int main(){
 const auto t=ticket();auto stale=t;++stale.serial;
 for(auto failure:{SharedReply::NotSubmitted,SharedReply::Unknown}){
  Hal h;h.awdlListenerContextTrace.state.ticket=t;Port p{&h};p.reply=failure;
  assert(p.applyPower()==failure);auto &l=h.awdlListenerContextTrace.power;
  assert(!l.ready(t) && l.held()==(failure==SharedReply::Unknown));
  if(l.held()){assert(p.restorePower(t)==SharedReply::Unknown);l.hardwareStopped(11);assert(l.held());l.hardwareStopped(12);assert(!l.held());}
 }
 {Hal h;h.awdlListenerContextTrace.state.ticket=t;Port p{&h};auto &l=h.awdlListenerContextTrace.power;
  assert(p.applyPower()==SharedReply::Accepted && l.ready(t) && !l.ready(stale));assert(!l.acquire(t));
  p.clean=false;assert(p.restorePower(t)==SharedReply::Unknown && p.sends==1 && l.ready(t)); // Pending DMA keeps override.
  p.clean=true;p.changePolicy=true;
  assert(p.restorePower(t)==SharedReply::Accepted && p.sends==3 && !l.held()); // Changed current policy triggers one resend.
  assert(!l.deferPolicy());
 }
 {Hal h;h.awdlListenerContextTrace.state.ticket=t;Port p{&h};auto &l=h.awdlListenerContextTrace.power;
  assert(p.applyPower()==SharedReply::Accepted);p.reply=SharedReply::NotSubmitted;
  assert(p.restorePower(t)==SharedReply::NotSubmitted && l.held() && !l.ready(t));
  p.reply=SharedReply::Accepted;assert(p.restorePower(t)==SharedReply::Accepted && !l.held());
 }
 {Hal h;h.awdlListenerContextTrace.state.ticket=t;Port p{&h};auto &l=h.awdlListenerContextTrace.power;
  assert(p.applyPower()==SharedReply::Accepted);p.reply=SharedReply::Unknown;
  assert(p.restorePower(t)==SharedReply::Unknown && l.held());p.reply=SharedReply::Accepted;
  assert(p.restorePower(t)==SharedReply::Unknown && p.sends==2); // No retry after an ambiguous submitted command.
 }
 {Hal h;h.awdlListenerContextTrace.state.ticket=t;Port p{&h};assert(p.applyPower()==SharedReply::Accepted);
  p.stop=true;assert(p.restorePower(t)==SharedReply::Unknown && !h.awdlListenerContextTrace.power.held());}
 ListenerCommandRecord r;r.command=IWM_POWER_TABLE_CMD;r.length=4;r.queue=0;r.slot=3;r.responseCount=1;
 r.generationBefore=r.generationAfter=7;r.dmaBefore=r.dmaAfter=11;
 for(unsigned payload:{0u,4u}){
  r.responseCopied=r.responseLength=8+payload;auto pkt=reinterpret_cast<iwm_rx_packet*>(r.response);
  pkt->len_n_flags=htole32(4+payload);pkt->hdr.code=IWM_POWER_TABLE_CMD;pkt->hdr.idx=3;
  assert(listenerPowerReply(r,t));
  for(unsigned bad=0;bad<14;++bad){auto b=r;auto q=reinterpret_cast<iwm_rx_packet*>(b.response);
   switch(bad){case 0:b.responseCount=0;break;case 1:b.responseCount=2;break;case 2:b.generationAfter++;break;
    case 3:b.dmaAfter++;break;case 4:q->hdr.code++;break;case 5:q->hdr.idx++;break;case 6:q->hdr.qid++;break;
    case 7:q->hdr.flags=IWM_CMD_FAILED_MSK;break;case 8:b.nativeError=5;break;case 9:b.responseCopied--;break;
    case 10:b.responseLength++;break;case 11:q->len_n_flags++;break;case 12:b.flags=IWM_CMD_ASYNC;break;case 13:b.slot=Invalid;break;}
   assert(!listenerPowerReply(b,t));
  }
  if(payload){pkt->data[3]=1;assert(!listenerPowerReply(r,t));pkt->data[3]=0;}
 }
 static_assert(ListenerCommandCapacity>=14,"full lifecycle and policy retry fit");
 puts("PASS actual power transport methods: apply, deferred policy, pending DMA, latest-policy restore/retry, unsent/unknown commands, physical-stop epochs and exact raw receipts");
}
