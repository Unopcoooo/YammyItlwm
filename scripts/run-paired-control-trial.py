#!/usr/bin/env python3
"""One bounded capture and one action11 or single transport probe; requires an authenticated SSH master.
No retry, qualification, installation or reboot. Capture coverage is checked after retrieval.
"""
from pathlib import Path
import argparse, getpass, importlib.util, json, os, re, shlex, subprocess, sys, threading, time

R=Path(__file__).resolve().parents[1]

def runner_command(args):
    return [sys.executable,str(R/'scripts/run-listener-context-trial.py'),'--output',str(args.output/'sender-trial'),
            '--expected-uuid',args.expected_uuid,'--tool',str(args.tool),'--interface',args.interface,'--shared-native' if getattr(args,'shared_native',False) else '--shared-data' if getattr(args,'shared_data',False) else '--p2p-probe' if getattr(args,'p2p_probe',False) else '--p2p-control-session']

def remote_script(args):
    q=shlex.quote; d=args.remote_output
    child=['/usr/bin/python3',args.remote_rejoin,'--capture-tool',args.remote_capture,'--output',d]
    ready="for _ in range(400):\n try: status=json.loads(Path("+repr(d+'.association.json')+").read_text())\n except (FileNotFoundError,json.JSONDecodeError): status={}\n if status.get('error'): raise RuntimeError(status['error'])\n if status.get('phase')=='ready' and status.get('network_identity_verified') is True: break\n time.sleep(.1)\nelse: raise TimeoutError('Recovery app not ready; no sender')\n"
    clock=['/usr/bin/python3',args.remote_clock,d+'-clock.jsonl']
    code="import subprocess,sys,time,json; from pathlib import Path; data=sys.stdin.buffer.read(8193); p=subprocess.Popen("+repr(child)+",stdin=subprocess.PIPE,stdout=open("+repr(d+'.rejoin.log')+",'x'),stderr=subprocess.STDOUT,start_new_session=True); p.stdin.write(data); p.stdin.close(); exec("+repr(ready)+"); subprocess.Popen("+repr(clock)+",stdin=subprocess.DEVNULL,stdout=open("+repr(d+'-clock.log')+",'x'),stderr=subprocess.STDOUT,start_new_session=True); print('CAPTURE_LAUNCHED',flush=True)"
    # printf is a shell builtin; credential bytes stay in stdin/memory, never process argv or a heredoc file.
    return ('set -eu\n[ "$(id -u)" = 0 ]\n'+
            'test ! -e '+q(d)+'\ntest ! -e '+q(d+'-clock.jsonl')+'\n'+
            "printf '%s\\n' "+q(json.dumps(args.network_input))+' | /usr/bin/python3 -c '+q(code)+'\nexit\n')

def preflight(args, run=subprocess.run):
    if os.geteuid()!=0:raise ValueError('run as administrator')
    if args.output.exists():raise ValueError('output must be new')
    if not args.tool.is_file():raise ValueError('missing trial tool')
    if not re.fullmatch(r'[A-Fa-f0-9-]{36}',args.expected_uuid):raise ValueError('invalid UUID')
    if not re.fullmatch(r'en[0-9]+',args.interface):raise ValueError('invalid Wi-Fi interface')
    if not re.fullmatch(r'[A-Za-z0-9_.-]+@[A-Za-z0-9_.-]+',args.peer):raise ValueError('invalid SSH peer')
    for value in (args.remote_output,args.remote_clock,args.remote_capture,args.remote_rejoin):
        if not value.startswith('/') or '\n' in value:raise ValueError('expected absolute remote path')
    spec=importlib.util.spec_from_file_location('runner',R/'scripts/run-listener-context-trial.py')
    m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
    loaded=run(['/usr/bin/kmutil','showloaded','--list-only'],capture_output=True,text=True,timeout=10,check=True).stdout
    if args.expected_uuid.upper() not in loaded.upper():raise ValueError('loaded UUID mismatch')
    status=json.loads(run([str(args.tool),'--status'],capture_output=True,text=True,timeout=15,check=True).stdout)
    a=status.get('after') or {}
    if not m.inventory_ready(status.get('resources') or {}) or not m.qualification_ready(status):raise ValueError('qualification absent/stale')
    if any(a.get(k,0) for k in ('Busy','ProtectedResources','PowerLease','StationLease','TimeEventLease')) or (a.get('ManagementTx') or {}).get('Pending',0):raise ValueError('resources not retired')
    if getattr(args,'shared_data',False) or getattr(args,'shared_native',False):
        m.bsd_identity(run(['/sbin/ifconfig','awdl0'],capture_output=True,text=True,timeout=5,check=True).stdout)
    probe,network=m.wifi_probe(args.interface)
    run(probe+['-c','3','-W','1000',network['gateway']],capture_output=True,timeout=8,check=True)
    return status

def clock_probe(ssh, path):
    samples=[]
    for _ in range(3):
        before=time.time_ns()
        p=subprocess.run(ssh+['/usr/bin/python3 -c '+shlex.quote('import time;print(time.time_ns())')],capture_output=True,text=True,timeout=8,check=True)
        samples.append(dict(local_before_ns=before,remote_ns=int(p.stdout),local_after_ns=time.time_ns()))
    path.write_text(json.dumps(samples,indent=2)+'\n')

def witness(path):
    with path.open('x') as f:
        for _ in range(600):
            f.write(json.dumps(dict(wall_ns=time.time_ns(),mono_ns=time.monotonic_ns()))+'\n');f.flush();time.sleep(.1)

def launch(args, ssh, password):
    # sudo and the launcher share this actual remote PTY; no cross-session sudo cache.
    # macOS canonical PTYs truncate long launcher lines at 1024 bytes.
    command="stty -echo; exec sudo -S -p PAIRED_AUTH: /bin/sh +i -c 'stty -echo -icanon min 1 time 0; printf ROOT_READY; exec /bin/sh +i -s'"
    p=subprocess.Popen(ssh[:1]+['-tt']+ssh[1:]+[command],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
    import select
    def receive(marker,seconds):
        data=b'';deadline=time.monotonic()+seconds
        while marker not in data:
            if time.monotonic()>=deadline:raise RuntimeError('remote handshake timeout; no sender')
            if select.select([p.stdout],[],[],.2)[0]:
                c=os.read(p.stdout.fileno(),4096)
                if not c:raise RuntimeError('remote handshake ended; no sender: '+data.decode(errors='replace').replace(password,'[redacted]')[-1200:])
                data+=c
    try:
        receive(b'PAIRED_AUTH:',15)
        # Separate writes: sudo may consume queued stdin beyond the password.
        p.stdin.write((password+'\n').encode());p.stdin.flush()
        receive(b'ROOT_READY',8)
        p.stdin.write(remote_script(args).encode());p.stdin.flush()
        receive(b'CAPTURE_LAUNCHED',45)
    finally:
        # Do not wait for SSH teardown after monitor mode breaks the network.
        p.kill();p.wait(timeout=5)
        p.stdin.close();p.stdout.close()
    # LAUNCHED is not tcpdump READY. Offline ready/stop coverage remains mandatory.

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    for name in ('expected-uuid','interface','peer','host-key-alias','socket','remote-output','remote-capture','remote-clock','remote-rejoin','ssid','gateway'):ap.add_argument('--'+name,required=True)
    ap.add_argument('--output',type=Path,required=True);ap.add_argument('--tool',type=Path,required=True)
    mode=ap.add_mutually_exclusive_group()
    mode.add_argument("--shared-native",action="store_true",help="Qualify then execute the bounded native BSD/service path (action14)")
    mode.add_argument("--shared-data",action="store_true",help="BSD identity, two controls, then one plain data frame (action13)")
    mode.add_argument("--p2p-probe",action="store_true",help="Send one witnessed transport probe in action 12")
    ap.add_argument('--identity-file',type=Path);ap.add_argument('--known-hosts-file',type=Path)
    a=ap.parse_args();pre=preflight(a)
    ssh=['ssh','-S',a.socket,'-o','BatchMode=yes','-o','ConnectTimeout=4','-o','ServerAliveInterval=2','-o','ServerAliveCountMax=2','-o','HostKeyAlias='+a.host_key_alias,a.peer]
    if getattr(a,'identity_file',None):ssh[1:1]=['-i',str(a.identity_file),'-o','IdentitiesOnly=yes']
    if getattr(a,'known_hosts_file',None):ssh[1:1]=['-o','UserKnownHostsFile='+str(a.known_hosts_file)]
    subprocess.run(ssh+['test -x '+shlex.quote(a.remote_capture)+' && test -f '+shlex.quote(a.remote_clock)+' && test -f '+shlex.quote(a.remote_rejoin)+' && test ! -e '+shlex.quote(a.remote_output)+' && test ! -e '+shlex.quote(a.remote_output+'-clock.jsonl')],timeout=10,check=True)
    # Parse the exact runner CLI now; argparse exits before status/RF when --help is present.
    subprocess.run(runner_command(a)+['--help'],stdout=subprocess.DEVNULL,timeout=5,check=True)
    password=getpass.getpass('Native Mac sudo password (not saved): ')
    a.network_input={'ssid':a.ssid,'gateway':a.gateway,'password':'console-keychain'}
    a.output.mkdir(mode=0o700,parents=True,exist_ok=False)
    (a.output/'before-launch.json').write_text(json.dumps(pre,indent=2)+'\n')
    clock_probe(ssh,a.output/'clock-pre.json')
    t=threading.Thread(target=witness,args=(a.output/'clock-local.jsonl',),daemon=True);t.start()
    record={'sender_invocations':0,'capture_ready_claim':False,'capture_launch_confirmed':False,
            'launch_failure_scope':'Missing ACK may leave a bounded remote capture running; never retry launch or sender automatically.'}
    try:
        launch(a,ssh,password);password=None;a.network_input=None
        record['capture_launch_confirmed']=True
        launched=time.monotonic();time.sleep(6)
        record['launch_ack_to_runner_s']=time.monotonic()-launched
        record['sender_invocations']=1
        with (a.output/'runner.log').open('w') as f:
            p=subprocess.run(runner_command(a),stdout=f,stderr=subprocess.STDOUT,timeout=90)
        record['runner_exit']=p.returncode
        print('Sender finished. No retries. Capture files must be retrieved and coverage verified.',flush=True)
        try:clock_probe(ssh,a.output/'clock-post.json')
        except (subprocess.SubprocessError,ValueError):record['post_clock_pending_reconnect']=True
        t.join(timeout=65)
    finally:
        password=None;a.network_input=None
        (a.output/'orchestration.json').write_text(json.dumps(record,indent=2)+'\n')
    if record.get('runner_exit')!=0:raise SystemExit(1)
if __name__=='__main__':main()
