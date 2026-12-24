#include <cassert>
#include <initializer_list>
#include "NativeControlAdapter.hpp"
struct Owner {unsigned pins=0;bool down=true,stopped=false;};
struct Ops {
 using Owner=::Owner;using Adapter=ItlAwdl::NativeControlAdapter<Ops>;
 Owner *expected=nullptr;Adapter *adapter=nullptr;ItlAwdl::NativeSearchOwner search;
 bool publishReady=true;bool gated=true,backend=true,cancelUp=false,downConfirmed=true;uint64_t now=100;
 unsigned up=0,down=0;
 bool inGate(){return gated;}
 template<class F>void withGate(F f){assert(!gated);gated=true;f();gated=false;}
 Adapter::Sample sample(Owner *owner){Adapter::Sample s;s.search=search;s.qualified=backend&&owner==expected&&!owner->stopped;s.now=now;s.publishReady=publishReady;return s;}
 bool pin(Owner *owner){assert(gated);if(owner!=expected||!owner->down||owner->pins)return false;++owner->pins;return true;}
 void unpin(Owner *owner){assert(gated&&owner->pins==1&&owner->down);--owner->pins;}
 bool publish(Owner *owner){assert(!gated&&owner->pins==1);++up;owner->down=false;
  if(cancelUp)withGate([&]{assert(adapter->cancel(*this,search.epoch));});return true;}
 bool withdraw(Owner *owner){assert(!gated&&owner->pins==1);++down;if(downConfirmed)owner->down=true;return downConfirmed;}
 void start(uint64_t epoch){const uint8_t local[]={2,1,2,3,4,5};assert(search.commit(epoch,local,now,1000)&&search.bindGeneration(epoch,5)&&search.configured(epoch,5,now));}
};
int main(){
 // A scan before publication keeps the pin, then permits one native UP.
 {Owner owner;Ops ops;Ops::Adapter adapter;ops.expected=&owner;ops.start(1);
  assert(adapter.begin(ops,&owner));ops.gated=false;ops.publishReady=false;
  for(unsigned i=0;i<3;++i){assert(!adapter.pump(ops));assert(owner.pins==1&&!ops.up&&!ops.down);}
  ops.publishReady=true;assert(adapter.pump(ops)&&ops.up==1);
  ops.publishReady=false;assert(!adapter.pump(ops)&&owner.pins==1&&!ops.down);
  ops.backend=false;assert(adapter.pump(ops)&&ops.down==1&&!owner.pins);}
 // Cancellation remains actionable while radio publication is suspended.
 {Owner owner;Ops ops;Ops::Adapter adapter;ops.expected=&owner;ops.start(1);
  assert(adapter.begin(ops,&owner));ops.publishReady=false;assert(adapter.cancel(ops,1));
  ops.gated=false;assert(adapter.pump(ops)&&!ops.up&&ops.down==1&&!owner.pins);}

 for(unsigned fault=0;fault<7;++fault){
  Owner owner;Ops ops;Ops::Adapter adapter;ops.expected=&owner;ops.start(1);
  ops.search.systemManaged=fault!=1;
  ops.search.deadlineNs=ops.now+ItlAwdl::kNativeReceiveValidationNs;
  assert(adapter.begin(ops,&owner));ops.gated=false;assert(adapter.pump(ops));
  const auto oldEnd=ops.search.deadlineNs;
  ops.now+=134217728000ULL;ops.search.startNs=ops.now;
  ops.search.deadlineNs=ops.now+ItlAwdl::kNativeReceiveValidationNs;
  if(fault==2)++ops.search.epoch;
  if(fault==3)++ops.search.generation;
  if(fault==4)ops.search.stopRequested=true;
  if(fault==5)ops.now=oldEnd;
  if(fault==6)ops.backend=false;
  assert(adapter.pump(ops)==bool(fault));
  assert(ops.up==1 && ops.down==bool(fault) && owner.pins==!fault);
 }
 for(bool cancel:{false,true}){Owner owner;Ops ops;Ops::Adapter adapter;ops.expected=&owner;ops.adapter=&adapter;ops.start(1);
  assert(adapter.begin(ops,&owner)&&owner.pins==1);ops.cancelUp=cancel;ops.gated=false;
  assert(adapter.pump(ops)&&ops.up==1&&owner.pins==1);
  if(!cancel){ops.gated=true;assert(adapter.cancel(ops,1));ops.gated=false;}
  assert(adapter.pump(ops)&&ops.down==1&&owner.down&&owner.pins==0);
  ops.gated=true;assert(adapter.idle(ops));}
 {Owner owner;Ops ops;Ops::Adapter adapter;ops.expected=&owner;ops.adapter=&adapter;ops.start(1);assert(adapter.begin(ops,&owner));
  ops.backend=false;ops.gated=false;assert(adapter.pump(ops));assert(!ops.up&&ops.down==1&&owner.pins==0);}
 {Owner owner;Ops ops;Ops::Adapter adapter;ops.expected=&owner;ops.adapter=&adapter;ops.start(1);assert(adapter.begin(ops,&owner));
  ops.gated=false;assert(adapter.pump(ops));ops.gated=true;assert(adapter.cancel(ops,1));ops.gated=false;
  ops.downConfirmed=false;assert(adapter.pump(ops));ops.gated=true;
  assert(adapter.quarantined(ops)&&owner.pins==1&&!owner.down&&!adapter.idle(ops));
  assert(!adapter.begin(ops,&owner));}
}
