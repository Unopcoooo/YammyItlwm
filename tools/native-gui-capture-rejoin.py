#!/usr/bin/env python3
"""Bounded capture with a pre-authorized GUI CoreWLAN recovery process.
The FIFO carries network metadata; credentials stay in the app and encrypted keychain.
"""
import argparse,importlib.util,json,os,pwd,re,subprocess,sys,time
from pathlib import Path

def wait_status(path, phases, seconds):
    deadline=time.monotonic()+seconds
    while time.monotonic()<deadline:
        try:
            value=json.loads(path.read_text())
            if value.get('error'):raise RuntimeError(value['error'])
            if value.get('phase') in phases:return value
        except (FileNotFoundError,json.JSONDecodeError):pass
        time.sleep(.2)
    raise TimeoutError('GUI recovery status timeout')

def gateway(config):
    for _ in range(30):
        p=subprocess.run(['/usr/sbin/ipconfig','getifaddr','en0'],capture_output=True,text=True,timeout=5)
        source=p.stdout.strip()
        if p.returncode==0 and source:
            p=subprocess.run(['/sbin/ping','-n','-b','en0','-S',source,'-c','1','-W','1000',config['gateway']],capture_output=True,text=True,timeout=4)
            if p.returncode==0:return True
        time.sleep(1)
    return False

def main():
    p=argparse.ArgumentParser();p.add_argument('--output',type=Path,required=True);p.add_argument('--capture-tool',type=Path);p.add_argument('--recover-only',action='store_true');p.add_argument('--configure',action='store_true');a=p.parse_args()
    if os.geteuid()!=0:raise SystemExit('root required')
    s=importlib.util.spec_from_file_location('input_validation',Path(__file__).with_name('native-capture-rejoin.py'))
    module=importlib.util.module_from_spec(s);s.loader.exec_module(module)
    config=module.read_config(sys.stdin)
    app=Path(__file__).with_name('AWDL Capture Recovery.app')
    if not app.is_dir():raise SystemExit('authorized recovery app missing; no capture')
    if a.output.exists():raise SystemExit('new output path required')
    if not (a.recover_only or a.configure) and (not a.capture_tool or not os.access(a.capture_tool,os.X_OK)):raise SystemExit('capture tool missing')
    uid=os.stat('/dev/console').st_uid
    if uid==0:raise SystemExit('active console user required; no capture')
    user=pwd.getpwuid(uid)
    status=Path(str(a.output)+'.association.json');gate=Path(str(status)+'.go');fifo=Path(str(a.output)+'.credential.pipe')
    if any(x.exists() for x in (status,gate,fifo)):raise SystemExit('fresh recovery paths required')
    os.mkfifo(fifo,0o600);os.chown(fifo,uid,user.pw_gid)
    fd=os.open(fifo,os.O_RDWR)
    worker=None;armed=False
    record=dict(capture_executed=False,plaintext_credential_persisted=False,credential_source='application_keychain',gateway_verified=False,association_accepted=False)
    def save():
        if a.output.is_dir():
            q=a.output/'recovery.json.tmp';q.write_text(json.dumps(record,indent=2)+'\n');q.replace(a.output/'recovery.json')
    try:
        data=(json.dumps(config)+'\n').encode()
        if os.write(fd,data)!=len(data):raise RuntimeError('incomplete credential pipe')
        command=['/bin/launchctl','asuser',str(uid),'/usr/bin/sudo','-u',user.pw_name,'/usr/bin/open','-W','-n',str(app),'--stdin',str(fifo),'--args','--configure' if a.configure else '--armed',str(status),'stdin']
        worker=subprocess.Popen(command,stdin=subprocess.DEVNULL,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,start_new_session=True)
        ready=wait_status(status,{'configured'} if a.configure else {'ready'},120)
        if a.configure:
            a.output.mkdir(mode=0o700);record.update(configured=ready.get('configured')==1 and ready.get('status')==0,gateway_verified=gateway(config));return
        armed=True
        record['gui_ready']=ready
        os.close(fd);fd=None;fifo.unlink()
        if a.recover_only:a.output.mkdir(mode=0o700)
        else:
            record['capture_executed']=True
            with Path(str(a.output)+'.log').open('x') as f:
                try:
                    result=subprocess.run([str(a.capture_tool),str(a.output)],stdin=subprocess.DEVNULL,stdout=f,stderr=subprocess.STDOUT,timeout=80)
                    record['capture_process_exit']=result.returncode
                except subprocess.TimeoutExpired:record['capture_timeout']=True
            record['capture_ok']=bool((a.output/'capture.pcap').is_file() and (a.output/'window.native.json').is_file() and re.search(r'capture_exit=0(?:\s|$)',Path(str(a.output)+'.log').read_text()))
    except (OSError,RuntimeError,TimeoutError) as e:
        record['orchestration_error']=type(e).__name__+': '+str(e)
    finally:
        if fd is not None:os.close(fd)
        fifo.unlink(missing_ok=True)
        if armed:
            gate.touch();save()
            try:
                association=wait_status(status,{'associated'},90)
                record['gui_association']=association
                record['association_accepted']=association.get('association_verified') is True
                record['gateway_verified']=record['association_accepted'] and gateway(config)
            except (OSError,RuntimeError,TimeoutError,subprocess.SubprocessError) as e:
                record['recovery_error']=type(e).__name__+': '+str(e)
        config=None;save();print(json.dumps(record),flush=True)
        if worker is not None and worker.poll() is None:worker.terminate()
        if a.output.is_dir():
            os.chown(a.output,uid,user.pw_gid)
            for file in a.output.iterdir():os.chown(file,uid,user.pw_gid)
    if not record['gateway_verified'] or (not (a.recover_only or a.configure) and not record.get('capture_ok')):raise SystemExit(1)
if __name__=='__main__':main()
