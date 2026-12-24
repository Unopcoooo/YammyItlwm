#include <cassert>
#include <cstring>
#include "DataFrames.hpp"
struct OSObject {unsigned refs=1;void retain(){++refs;}void release(){--refs;}};
namespace ItlAwdl {
struct {OSObject *owner=nullptr;uint8_t registeredLocal[6]={};bool releasePending=false,nativeSession=false;
 struct {bool enabled=false,clear=true;bool empty()const{return clear;}}tx;
 struct {bool pending=false;}hardware;
 bool linkUp=false,linkBusy=false,linkDownPending=false;
}gDataPort;
}
#include "SharedEndpointRuntime.hpp"
int main(){
 OSObject a,b;auto &p=ItlAwdl::gDataPort;
 {ItlSharedEndpoint old(false);assert(old.current());}
 {ItlSharedEndpoint absent(true);assert(!absent.current());}
 p.owner=&a;p.registeredLocal[0]=2;p.registeredLocal[5]=1;
 {ItlSharedEndpoint pin(true);assert(pin.current() && a.refs==2);
  p.registeredLocal[5]=2;assert(!pin.current());p.registeredLocal[5]=1;
  p.owner=&b;assert(!pin.current());p.owner=&a;
  bool *flags[]={&p.releasePending,&p.nativeSession,&p.tx.enabled,&p.hardware.pending,&p.linkUp,&p.linkBusy,&p.linkDownPending};
  for(auto flag:flags){*flag=true;assert(!pin.current());*flag=false;assert(pin.current());}
  p.tx.clear=false;assert(!pin.current());p.tx.clear=true;
 }assert(a.refs==1 && b.refs==1);
 p.registeredLocal[0]=3;{ItlSharedEndpoint multicast(true);assert(!multicast.current() && a.refs==1);}
}
