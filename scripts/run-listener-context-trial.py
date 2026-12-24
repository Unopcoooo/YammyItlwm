#!/usr/bin/env python3
"""Explicit single context/management transport trial with private evidence and continuous gateway probes."""
from pathlib import Path
import argparse, datetime, ipaddress, json, os, re, subprocess

def save_evidence(path,value):
    with path.open('w') as stream:
        path.chmod(0o600)
        stream.write(json.dumps(value,indent=2)+'\n')
        stream.flush()
        os.fsync(stream.fileno())

def inventory_ready(r):
    # The CPU preflight is opportunistic, not allocation authority. The kernel
    # rechecks the live STA and every resource under its gate before reserving.
    if not isinstance(r,dict):return False
    required={'InitialInventoryPolicy':1,'ImageStartupWitnessed':1,'MacUnknownMask':0,
              'BindingUnknownMask':0,'BindingKnownMask':7,'MacRole0':5,'MacTsf0':0}
    if any(r.get(k)!=v for k,v in required.items()):return False
    if r.get('ResourcePreflightResult') not in (0,1):return False
    return bool(r.get('MacPresentMask',0)&1 and r.get('MacAbsentMask',0)&2 and
                r.get('MacAuthoritativeMask',0)&1 and r.get('PhyAuthoritativeMask',0)&1)

def wifi_probe(interface):
    if not re.fullmatch(r'en[0-9]+',interface):raise ValueError('expected an explicit enN Wi-Fi interface')
    def option(*args):
        return subprocess.check_output(['/usr/sbin/ipconfig',*args,interface],text=True,timeout=5).strip()
    source=str(ipaddress.IPv4Address(option('getifaddr')))
    gateway=str(ipaddress.IPv4Address(subprocess.check_output(
        ['/usr/sbin/ipconfig','getoption',interface,'router'],text=True,timeout=5).strip()))
    return ['/sbin/ping','-n','-b',interface,'-S',source],{'interface':interface,'source':source,'gateway':gateway}

def qualification_ready(status):
    state=status.get('after') or {};resources=status.get('resources') or {}
    g=resources.get('Generation');lo=resources.get('DmaEpochLow');hi=resources.get('DmaEpochHigh')
    if state.get('SeparateQualified')!=1 or any(type(v) is not int for v in (g,hi,lo)):return False
    dma=(hi<<32)|lo
    if 'QualifiedGeneration' in state or 'QualifiedDma' in state:
        return state.get('QualifiedGeneration')==g and state.get('QualifiedDma')==dma
    # C13 has no qualification epoch property: its actual command receipts must be current.
    rows=state.get('WireCommands') or []
    return bool(rows) and all(row.get('GenerationBefore')==g and row.get('GenerationAfter')==g and
        row.get('DmaBefore')==dma and row.get('DmaAfter')==dma for row in rows)

def transaction_evidence(before, result, action, client_exit):
    old=before.get('after') or {};after=result.get('after') or {}
    def epoch(value):
        r=value.get('resources') or {}
        return (r.get('Generation'),r.get('DmaEpochHigh'),r.get('DmaEpochLow'))
    same_epoch=epoch(before)==epoch(result) and all(type(v) is int for v in epoch(result))
    prior=old.get('Attempt',0 if not old else None)
    advanced=type(prior) is int and after.get('Attempt')==prior+1
    started=after.get('Action')==action and (action==2 or advanced)
    control=after.get('ControlSession') or {}
    dma=(epoch(result)[1]<<32)|epoch(result)[2] if same_epoch else None
    control_started=bool(started and same_epoch and control.get('Generation')==epoch(result)[0] and
        control.get('Dma')==dma and
        (after.get('ReceiveObservation') or {}).get('StartedNs',0)>
        (old.get('ReceiveObservation') or {}).get('StartedNs',0))
    ior=result.get('ior_return')
    passed=bool(started and same_epoch and client_exit==0 and ior==0 and after.get('Result')==(6 if action==2 else 2))
    passed=passed and not any(after.get(k,0) for k in ('Busy','ProtectedResources','PowerLease','StationLease','TimeEventLease'))
    if action in (10,11,12,13,14):passed=passed and control_started
    if action==13:
        m=after.get('ManagementTx') or {}
        passed=passed and m.get('DataPassed')==1 and m.get('FrameControl')==8 and m.get('Reclaimed')==1 and m.get('Pending')==0 and m.get('Error')==0 and (m.get('Status',0)&255) in (1,2)
    if action==14:
        n=result.get('shared_native') or {};d=result.get('discovery') or {};m=after.get('ManagementTx') or {}
        prior_native=before.get('shared_native') or {}
        # A later prepare can clear the last management TX receipt. The residency
        # ledger retains the serial of the lease used by the whole transaction.
        residency=after.get('Residency') or {}
        if 'Owner' in residency:
            owner=residency['Owner']
            owner_matches=(residency.get('Generation')==epoch(result)[0] and
                           residency.get('Dma')==dma and m.get('Serial',0) in (0,owner))
        else:
            owner=m.get('Serial')
            owner_matches=True
        native_started=bool(started and control_started and same_epoch and n.get('Epoch',0)>prior_native.get('Epoch',0) and owner_matches and n.get('TicketSerial')==owner and n.get('TicketSerial',0) and n.get('Generation')==epoch(result)[0] and n.get('Dma')==dma)
        passed=passed and native_started
        passed=passed and n.get('Generation')==epoch(result)[0] and n.get('Dma')==dma and n.get('Retired')==1 and n.get('Active')==0 and n.get('BSDOpened')==1 and n.get('RoleConfirmed')==1 and n.get('ControlCompleted',0)>=2 and n.get('DataCompleted',0)>=1 and not n.get('ControlFailed',1) and not n.get('DataFailed',1) and d.get('Epoch')==n.get('Epoch') and d.get('Closed')==1 and d.get('Open')==0 and d.get('ServiceMifTx',0)>=1 and d.get('Delivered',0)>=1 and d.get('InputErrors')==0 and d.get('Failed')==0
    return {'requested_action':action,'ior_return':ior,'request_started':started,
            'control_session_started':control_started if action in (10,11,12,13,14) else None,
            'native_scope_started':native_started if action==14 else None,
            'same_firmware_dma_epoch':same_epoch,'before_epoch':epoch(before),'after_epoch':epoch(result),
            'passed':passed,'classification':'passed' if passed else 'trial_failed' if started else 'rejected_before_trial',
            'claim':'Only a new matching attempt may describe this request; preserved registry state is historical.'}

def bsd_identity(text):
    mac=re.search(r'^\s*ether ([0-9a-fA-F:]{17})$',text,re.M)
    if not mac:raise ValueError('awdl0 BSD address unavailable; no command issued')
    local=bytes.fromhex(mac[1].replace(':',''))
    if len(local)!=6 or not any(local) or local[0]&1:raise ValueError('invalid BSD identity')
    expected=ipaddress.IPv6Address(bytes([0xfe,0x80])+bytes(6)+bytes([local[0]^2])+local[1:3]+bytes([0xff,0xfe])+local[3:])
    addresses=re.findall(r'inet6 ([0-9a-fA-F:]+)(?:%awdl0)?\s',text)
    if expected not in [ipaddress.IPv6Address(x) for x in addresses]:
        raise ValueError('BSD link-local differs from AWDL EUI-64 identity; no command issued')
    return {'interface':'awdl0','mac':mac[1].lower(),'link_local':str(expected),'claim':'BSD identity only; no link-ready or peer-acceptance claim'}

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--output',required=True)
    ap.add_argument('--expected-uuid',required=True)
    ap.add_argument('--tool',type=Path,required=True)
    ap.add_argument('--interface',required=True,help='Wi-Fi enN interface; never use the default route')
    mode=ap.add_mutually_exclusive_group()
    mode.add_argument('--cleanup',action='store_true')
    mode.add_argument('--rx-observe',action='store_true')
    mode.add_argument('--rx-management',action='store_true')
    mode.add_argument('--separate',action='store_true')
    mode.add_argument('--separate-rx',action='store_true')
    mode.add_argument('--station',action='store_true')
    mode.add_argument('--queue',action='store_true')
    mode.add_argument('--management-tx',action='store_true')
    mode.add_argument('--control-session',action='store_true')
    mode.add_argument('--p2p-control-session',action='store_true')
    mode.add_argument('--p2p-probe',action='store_true')
    mode.add_argument('--shared-data',action='store_true')
    mode.add_argument('--shared-native-long',action='store_true')
    mode.add_argument('--shared-native',action='store_true')
    args=ap.parse_args()
    if os.geteuid()!=0:raise SystemExit('run as administrator')
    loaded=subprocess.check_output(['/usr/bin/kmutil','showloaded','--list-only'],stderr=subprocess.DEVNULL,text=True)
    if args.expected_uuid.upper() not in loaded.upper():raise SystemExit('loaded UUID does not match; no command issued')
    out=Path(args.output);out.mkdir(mode=0o700,parents=True,exist_ok=False)
    def save(name,value):
        save_evidence(out/name,value)
    def sample(name):
        p=subprocess.run([str(args.tool),'--status'],capture_output=True,text=True,timeout=15)
        save(name,{'exit':p.returncode,'stdout':p.stdout,'stderr':p.stderr})
        return json.loads(p.stdout) if p.returncode==0 else None
    boot={'session_uuid':subprocess.check_output(['/usr/sbin/sysctl','-n','kern.bootsessionuuid'],text=True).strip(),
          'boot_time':subprocess.check_output(['/usr/sbin/sysctl','-n','kern.boottime'],text=True).strip(),
          'expected_uuid':args.expected_uuid}
    save('boot.json',boot)
    before=sample('before.json')
    if before is None:raise SystemExit('status unavailable; no command issued')
    resources=before.get('resources') or {}
    if not args.cleanup and not inventory_ready(resources):
        raise SystemExit('qualified inventory/preflight not ready; no command issued')
    if any((args.separate_rx,args.station,args.queue,args.management_tx,args.control_session,args.p2p_control_session,args.p2p_probe,args.shared_data,args.shared_native,args.shared_native_long)) and not qualification_ready(before):
        raise SystemExit('Separate qualification is absent/stale; run --separate in the current firmware/DMA epoch first; no command issued')
    probe,network=wifi_probe(args.interface);gateway=network['gateway']
    save('network.json',network)
    if args.shared_data or args.shared_native or args.shared_native_long:
        identity=bsd_identity(subprocess.check_output(['/sbin/ifconfig','awdl0'],text=True,timeout=5))
        save('bsd-identity.json',identity)
    subprocess.run(probe+['-c','3','-W','1000',gateway],check=True,stdout=(out/'gateway-before.txt').open('w'),timeout=8)
    trace=out/'gateway-during-after.txt'
    operation='--shared-native-long' if args.shared_native_long else '--shared-native' if args.shared_native else '--shared-data' if args.shared_data else '--p2p-probe' if args.p2p_probe else '--p2p-control-session' if args.p2p_control_session else '--cleanup' if args.cleanup else '--rx-observe' if args.rx_observe else '--rx-management' if args.rx_management else '--separate' if args.separate else '--separate-rx' if args.separate_rx else '--station' if args.station else '--queue' if args.queue else '--control-session' if args.control_session else '--management-tx' if args.management_tx else '--run'
    action={'--run':1,'--cleanup':2,'--rx-observe':3,'--rx-management':4,'--separate':5,'--separate-rx':6,'--station':7,'--queue':8,'--management-tx':9,'--control-session':10,'--p2p-control-session':11,'--p2p-probe':12,'--shared-data':13,'--shared-native':14,'--shared-native-long':14}[operation]
    with trace.open('w') as stream:
        # Cover qualification, the normal 20 s native search, and teardown.
        samples=1550 if args.shared_native_long else 150 if args.shared_native else 100
        ping=subprocess.Popen(probe+['-i','0.2','-c',str(samples),gateway],stdout=stream,stderr=subprocess.STDOUT)
        try:
            started=datetime.datetime.now(datetime.timezone.utc).isoformat()
            save('request-intent.json',{'started_utc':started,'action':15 if args.shared_native_long else action,'operation':operation,
                'boot_session_uuid':boot['session_uuid'],'expected_uuid':args.expected_uuid,
                'claim':'Intent recorded before helper launch; not proof of kernel dispatch or completion.'})
            p=subprocess.run([str(args.tool),operation],capture_output=True,text=True,timeout=340 if args.shared_native_long else 60)
            save('transaction.json',{'started_utc':started,'ended_utc':datetime.datetime.now(datetime.timezone.utc).isoformat(),
                 'exit':p.returncode,'stdout':p.stdout,'stderr':p.stderr})
            evidence=transaction_evidence(before,json.loads(p.stdout),action,p.returncode)
            if args.shared_native_long and evidence['passed']:
                n=json.loads(p.stdout)['shared_native']
                if n['StopReason']!=1 or n['DeadlineNs']-n['HandoffNs']!=300_000_000_000 or n['StopNs']+2_000_000<n['DeadlineNs']:
                    evidence.update(passed=False,classification='extended_deadline_mismatch')
            save('transaction-evidence.json',evidence)
            sample('after.json')
            ping.wait(timeout=samples*0.2+10)
        finally:
            if ping.poll() is None:ping.terminate();ping.wait(timeout=5)
    save('run.json',{'expected_uuid':args.expected_uuid,'cleanup_only':args.cleanup,'gateway_probe_exit':ping.returncode,'network':network,
         'claim':'Management TX transport probe; inspect raw TX completion, DMA retirement, native command receipts, STA states and ping. Not full AWDL data coexistence.' if args.management_tx else 'Inspect native command receipts, STA states and ping. Not full AWDL data coexistence.'})
    print(out)
    if not evidence['passed']:raise SystemExit('Request did not pass: '+evidence['classification'])
if __name__=='__main__':main()
