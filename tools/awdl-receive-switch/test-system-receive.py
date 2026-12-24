import importlib.util
import pathlib
from types import SimpleNamespace
from unittest.mock import Mock, patch

spec=importlib.util.spec_from_file_location('bridge',pathlib.Path(__file__).with_name('system-receive.py'))
bridge=importlib.util.module_from_spec(spec)
spec.loader.exec_module(bridge)
events=iter([b'2\n',b'0\n1\n',b'',b'',b'0\n2\n',b'',b''])
log=[]
tick=0
epoch=10
qual=False
job=None
def read(*_):
    global tick
    tick+=1
    if tick==7:bridge.quit_requested=True
    return next(events)
def status():
    return dict(active=bool(job and job.poll() is None),managed=True,epoch=epoch,qualified=qual)
def start(stage):
    global job,epoch,qual
    job=Mock()
    if stage=='--separate':
        qual=True
        job.returncode=0
    else:
        epoch+=1
        job.returncode=None
    job.poll.side_effect=lambda:job.returncode
    log.append((stage,epoch))
    return job
def stop(e):
    assert e==epoch
    log.append(('stop',e))
    job.returncode=0
observer=Mock()
observer.poll.return_value=None
import tempfile
with tempfile.TemporaryDirectory() as tmp:
    bridge.BASE=pathlib.Path(tmp)
    (bridge.BASE/'driver-uuid').write_text('candidate')
    with patch.object(bridge.subprocess,'check_output',return_value='candidate'), patch.object(bridge.os,'stat',return_value=SimpleNamespace(st_uid=501)), patch.object(bridge.subprocess,'Popen',return_value=observer), patch.object(bridge.select,'select',return_value=([1],[],[])), patch.object(bridge.os,'read',side_effect=read), patch.object(bridge,'status',side_effect=status), patch.object(bridge,'start',side_effect=start), patch.object(bridge,'stop_epoch',side_effect=stop):
        assert bridge.main()==0
assert log==[('--separate',10),('--system-receive',11),('stop',11),('--system-receive',12),('stop',12)],log
print('PASS queued Off/On while running, fresh epoch, ordered stop and shutdown')

def sample(local, completed, sockets, previous=None, epoch=1):
    info = {'shared_native': {'Active': 1, 'SystemManaged': 1, 'Epoch': epoch},
            'discovery': {'Epoch': epoch, 'Open': 1, 'RxAddressedGroup': 10,
                          'RxAddressedLocal': local, 'UnicastCompleted': completed}}
    with patch.object(bridge.subprocess, 'check_output', side_effect=[bridge.json.dumps(info), sockets]):
        return bridge.cold_receive_sample(previous)

pending = 'tcp6 0 0 fe80::1%awdl0.50000 fe80::2%awdl0.8770 SYN_SENT'
action, first = sample(0, 4, pending)
assert action == 'wait' and first
assert sample(0, 5, pending, first)[0] == 'recover'
assert sample(0, 4, pending, first)[0] == 'wait'
assert sample(0, 5, pending.replace('fe80::2', 'fe80::3'), first)[0] == 'wait'
assert sample(0, 5, pending.replace('awdl0', 'en0'), first)[0] == 'wait'
assert sample(1, 5, pending, first)[0] == 'done'
assert sample(0, 5, pending, first, epoch=2)[0] == 'done'
assert sample(0, 5, pending.replace('SYN_SENT', 'ESTABLISHED'), first)[0] == 'done'
print('PASS first-epoch recovery evidence, healthy and later epochs excluded')

info = {'shared_native': {'Active': 1, 'SystemManaged': 1, 'Epoch': 1,
                          'ColdSynFirstNs': 1, 'ColdSynLastNs': 10000000001},
        'discovery': {'Epoch': 1, 'Open': 1}}
with patch.object(bridge.time,'monotonic_ns',return_value=12000000000), patch.object(bridge.subprocess,'check_output',return_value=bridge.json.dumps(info)):
    assert bridge.cold_receive_sample(None)[0]=='recover'
with patch.object(bridge.time,'monotonic_ns',return_value=30000000000), patch.object(bridge.subprocess,'check_output',return_value=bridge.json.dumps(info)):
    assert bridge.cold_receive_sample(None)[0]=='wait'
info['discovery']['RxAddressedLocal']=1
with patch.object(bridge.subprocess,'check_output',return_value=bridge.json.dumps(info)):
    assert bridge.cold_receive_sample(None)[0]=='done'

with patch.object(bridge.subprocess, 'check_output', side_effect=[
        bridge.subprocess.TimeoutExpired('status', 4), b'{}',
        b'{"active":1,"managed":1,"epoch":3,"qualified":1}']):
    assert bridge.status() is None
    assert bridge.status() is None
    assert bridge.status()['epoch'] == 3
print('PASS unavailable status remains unknown until the next valid observation')
