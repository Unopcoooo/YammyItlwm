#include <cassert>
#include <cstdio>
#include "SharedMacResources.hpp"
using namespace ItlP2p;
struct Fixture {
 ResourceLedger l;SharedMacResources r;SharedMacResources::Ticket t;
 void apply(ResourceCommand c){auto a=l.begin(c,5);assert(a.valid()&&l.finish(a,5,Completion::StatusAccepted));}
 Fixture(){l.invalidate(5);ResourceCommand c;
  for(unsigned i=0;i<3;++i){c={};c.action=1;c.context=i;c.channel=i?1:36;c.phyBytes=40;apply(c);}
  for(unsigned i=0;i<4;++i){c={};c.kind=ResourceKind::Mac;c.action=3;c.context=i;apply(c);}
  c={};c.kind=ResourceKind::Mac;c.action=1;c.context=0x200;c.role=5;c.tsf=0;apply(c);
  for(unsigned i=0;i<3;++i){c={};c.kind=ResourceKind::Binding;c.action=3;c.context=i;c.phy=0;apply(c);}
  c={};c.kind=ResourceKind::Binding;c.action=1;c.context=0;c.phy=0;c.macs[0]=0x200;apply(c);
  t=r.reserveSeparate(l,5,6,0,1,1,1,1,6);assert(t.valid()&&r.current(t,l,5,6));
 }
 bool allowed(unsigned channel=36,unsigned index=0){return r.homeReceive(t,l,5,6,channel,index);}
};
int main(){
 {Fixture f;assert(f.r.cancelUnused(f.t));
  assert(!f.r.reserveUnassociatedListener(f.l,5,6).valid());
  auto c=f.l.get(ResourceKind::Binding,0)->command;c.action=3;f.apply(c);
  assert(!f.r.reserveUnassociatedListener(f.l,5,6).valid());
  c=f.l.get(ResourceKind::Mac,0)->command;c.action=3;f.apply(c);
  assert(!f.r.reserveUnassociatedListener(f.l,4,6).valid());
  auto t=f.r.reserveUnassociatedListener(f.l,5,6);
  assert(t.valid()&&f.r.current(t,f.l,5,6)&&t.homePhy==Invalid&&t.phy==1&&t.role==6);
  assert(!f.r.reserveUnassociatedListener(f.l,5,6).valid());
  assert(!f.r.homeReceive(t,f.l,5,6,36,0));
  // STA may program its own PHY and binding while the listener retires.
  c=f.l.get(ResourceKind::Phy,0)->command;c.action=2;c.channel=44;
  assert(f.r.permits(c,f.l,5,6,7));f.apply(c);
  c={};c.kind=ResourceKind::Mac;c.action=1;c.context=0x200;c.role=5;c.tsf=0;
  assert(f.r.permits(c,f.l,5,6,7));f.apply(c);
  c={};c.kind=ResourceKind::Binding;c.action=1;c.context=0;c.phy=0;c.macs[0]=0x200;
  assert(f.r.permits(c,f.l,5,6,7));f.apply(c);
  assert(f.r.current(t,f.l,5,6)&&f.r.release(t,f.l,5,6));}

 {Fixture f;assert(f.allowed());assert(!f.allowed(6)&&!f.allowed(44)&&!f.allowed(36,1)&&!f.allowed(36,0x10)&&!f.allowed(36,0xf0));
  assert(!f.r.homeReceive(f.t,f.l,6,6,36,0)&&!f.r.homeReceive(f.t,f.l,5,7,36,0));auto stale=f.t;++stale.serial;assert(!f.r.homeReceive(stale,f.l,5,6,36,0));}
 for(unsigned mutation=0;mutation<9;++mutation){Fixture f;ResourceCommand c;
  if(mutation==0){c=f.l.get(ResourceKind::Mac,0)->command;c.action=2;c.role=6;f.apply(c);}
  if(mutation==1){c=f.l.get(ResourceKind::Binding,0)->command;c.action=2;c.macs[0]=2;f.apply(c);}
  if(mutation==2){c=f.l.get(ResourceKind::Binding,0)->command;c.action=2;c.phy=2;f.apply(c);}
  if(mutation==3){c=f.l.get(ResourceKind::Mac,0)->command;c.action=2;auto p=f.l.begin(c,5);assert(p.valid());}
  if(mutation==4){c=f.l.get(ResourceKind::Phy,0)->command;c.action=2;c.channel=44;f.apply(c);}
  if(mutation==5)f.l.invalidate(5);
  if(mutation==6){c=f.l.get(ResourceKind::Mac,0)->command;c.action=2;auto p=f.l.begin(c,5);assert(f.l.finish(p,5,Completion::NativeCompleted));}
  if(mutation==7){c=f.l.get(ResourceKind::Binding,0)->command;c.action=2;auto p=f.l.begin(c,5);assert(f.l.finish(p,5,Completion::NativeCompleted));}
  if(mutation==8){c=f.l.get(ResourceKind::Binding,0)->command;c.action=2;c.macs[0]=0;f.apply(c);}
  assert(!f.allowed());}
 puts("PASS actual home admission: current owner/epoch/home PHY channel/native STA role/full-colour binding membership; foreign, pending and changed resources refused");
}
