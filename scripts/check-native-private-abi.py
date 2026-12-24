#!/usr/bin/env python3
"""Check the AWDL object-access boundary before shipping a kernel build."""
from pathlib import Path
import re
root=Path(__file__).resolve().parents[1]
entry=root/'AirportItlwm/AirportItlwmV2.cpp'
files=[p for d in ('AirportItlwm','itlwm/awdl') for p in (root/d).rglob('*')
       if p.suffix in ('.cpp','.hpp','.h','.mm') and p.name!='NativeAbi.hpp']
bad=[]
for p in files:
    for index,line in enumerate(p.read_text().splitlines(),1):
        code=line.partition('//')[0]
        if re.search(r'\b0x(?:2358|2808|b00)\b|\b(?:expansion|controllerExpansion|priv|header|info\.bytes)\s*\+\s*0x|reinterpret_cast<[^>]*>\((?:this|pm|manager)\)\s*\+\s*\d',code,re.I):
            bad.append((str(p.relative_to(root)),index,code))
if bad:raise SystemExit(str(bad))
src=entry.read_text()
def section(a,b):
    return src.split(a,1)[1].split(b,1)[0]
for name in ('setAWDL_OOB_REQUEST','setAWDL_OOB_AUTO_REQUEST'):
    method=section('IOReturn ItlAwdlInterface::'+name+'(', '\n}')
    assert method.index('!itlNativePeerLayoutKnown()')<method.index('probeCopyPeerManager()')<method.index('snapshot.take(')
    assert 'reinterpret_cast<const uint8_t *>(request)' not in method
factory=section('createVirtualInterface(ether_addr *ether, UInt role)','return super::createVirtualInterface')
assert factory.index('!itlNativePeerLayoutKnown()')<factory.index('new ItlAwdlInterface')
boot=section('bool AirportItlwm::start(IOService *provider)','static bool awdlOwnsProbeIPv6')
assert boot.index('verifyNativeLayout()')<boot.index('if (!verifyNativeLayout("AWDLAbiBootCreate"))')<boot.index('new ItlAwdlInterface')
assert src.count('new ItlAwdlInterface')==2
sky=(root/'AirportItlwm/AirportItlwmSkywalkInterface.cpp').read_text().split('setVIRTUAL_IF_CREATE(struct',1)[1]
assert sky.index('!instance->verifyNativeLayout("AWDLAbiCreate")') < sky.index('attachVirtualInterface(')
assert src.count('NativeLayout::canAdvertise(')==1
assert 'probeNativeLayout(this,phase)==NativeLayout::Check::Verified' in src
assert src.index('port.bind(call.owner')<src.index('engine.availabilityWindowContext=interface')<src.index('if(port.unbind())')
print('PASS AWDL access boundary and admission order,',len(files),'source files scanned')
