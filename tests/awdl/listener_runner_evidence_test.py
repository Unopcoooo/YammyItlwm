from pathlib import Path
import copy,runpy
module=runpy.run_path(str(Path(__file__).resolve().parents[2]/'scripts/run-listener-context-trial.py'))
f=module['transaction_evidence'];qualified=module['qualification_ready']
initial={'after':None,'resources':{'Generation':5,'DmaEpochHigh':0,'DmaEpochLow':6}}
first={'after':{'Action':5,'Attempt':1,'Result':2},'resources':initial['resources'],'ior_return':0}
assert f(initial,first,5,0)['passed']
malformed=copy.deepcopy(initial);malformed['after']={'Action':5}
assert not f(malformed,first,5,0)['passed']
before={'resources':{'Generation':11,'DmaEpochHigh':0,'DmaEpochLow':12},
        'after':{'Action':10,'Attempt':3,'Result':4,'ReceiveObservation':{'StartedNs':100},
                 'ControlSession':{'Generation':5,'Dma':6}}}
# A denied request preserves the previous Reason/result and never starts a new attempt.
denied=copy.deepcopy(before);denied['ior_return']=-536870184
assert f(before,denied,10,1)['classification']=='rejected_before_trial'
denied['ior_return']=0
assert not f(before,denied,10,0)['passed']
live=copy.deepcopy(before);live['ior_return']=0
live['after'].update(Attempt=4,Result=2,ReceiveObservation={'StartedNs':200},ControlSession={'Generation':11,'Dma':12})
assert f(before,live,10,0)['passed']
wrong=copy.deepcopy(live);wrong['resources']['Generation']=12
assert not f(before,wrong,10,0)['passed']
wrong=copy.deepcopy(live);wrong['after']['Action']=9
assert not f(before,wrong,10,0)['passed']
wrong=copy.deepcopy(live);wrong['after']['ControlSession']={'Generation':5,'Dma':6}
assert not f(before,wrong,10,0)['passed']
live['ior_return']=-536870212;live['after']['Result']=4
assert f(before,live,10,1)['classification']=='trial_failed'
print('PASS stale registry rejection, fresh action/attempt and firmware/DMA correlation, failure classification')
q=copy.deepcopy(before);q['after'].update(SeparateQualified=1,QualifiedGeneration=5,QualifiedDma=6)
assert not qualified(q)
q['after'].update(QualifiedGeneration=11,QualifiedDma=12);assert qualified(q)
q['after'].pop('QualifiedGeneration');q['after'].pop('QualifiedDma')
q['after']['WireCommands']=[{'GenerationBefore':5,'GenerationAfter':5,'DmaBefore':6,'DmaAfter':6}]
assert not qualified(q)
q['after']['WireCommands']=[{'GenerationBefore':11,'GenerationAfter':11,'DmaBefore':12,'DmaAfter':12}]
assert qualified(q)
print('PASS current-epoch qualification required before dispatch, including legacy C13 receipt fallback')

# Durable private evidence and an intent recorded before any helper invocation.
import json,os,tempfile
from unittest.mock import patch
with tempfile.TemporaryDirectory() as directory:
    path=Path(directory)/'intent.json'
    real_fsync=os.fsync
    with patch.object(os,'fsync',wraps=real_fsync) as sync:
        module['save_evidence'](path,{'action':11,'claim':'intent only'})
        assert sync.call_count==1
    assert json.loads(path.read_text())['action']==11 and path.stat().st_mode&0o777==0o600
source=(Path(__file__).resolve().parents[2]/'scripts/run-listener-context-trial.py').read_text()
assert source.index("save('request-intent.json'")<source.index('p=subprocess.run([str(args.tool),operation]')
assert "save('boot.json',boot)" in source
print('PASS flushed private evidence, boot identity and pre-helper intent; intent is not completion proof')

# The new stage cannot inherit control-only success or a historical data receipt.
for key,value in [('DataPassed',0),('FrameControl',0xd0),('Reclaimed',0),('Pending',1),('Error',128),('Status',142)]:
    data=copy.deepcopy(live);data['ior_return']=0;data['after'].update(Action=13,Result=2)
    m={'DataPassed':1,'FrameControl':8,'Reclaimed':1,'Pending':0,'Error':0,'Status':0x201}
    data['after']['ManagementTx']=m
    assert f(before,data,13,0)['passed']
    m[key]=value;assert not f(before,data,13,0)['passed']
print('PASS action13 requires current data completion, correct frame class and clean retirement')

text="\tether 02:00:00:00:01:02\n\tinet6 fe80::ff:fe00:102%awdl0 prefixlen 64\n"
assert module['bsd_identity'](text)['mac']=='02:00:00:00:01:02'
for bad in (text.replace(':102%',':103%'),text.replace('02:00','03:00'),text.replace('ether','missing')):
    try:module['bsd_identity'](bad)
    except ValueError:pass
    else:raise AssertionError('changed BSD identity must be refused')
print('PASS actual BSD MAC/link-local consistency required before shared-data dispatch')

# Native success needs a new physical scope and real service/BSD traffic, not just an UP flag.
native=copy.deepcopy(live);native['ior_return']=0;native['after'].update(Action=14,Result=2)
native['after']['ManagementTx']={'Serial':21}
native['shared_native']={'Generation':11,'Dma':12,'TicketSerial':21,'Epoch':9,'Retired':1,'Active':0,'BSDOpened':1,'RoleConfirmed':1,'ControlCompleted':2,'DataCompleted':1,'ControlFailed':0,'DataFailed':0}
native['discovery']={'Epoch':9,'Closed':1,'Open':0,'ServiceMifTx':1,'Delivered':1,'InputErrors':0,'Failed':0}
assert f(before,native,14,0)['passed']
for section,key,value in [('shared_native','TicketSerial',20),('shared_native','Generation',12),('shared_native','Dma',13),('shared_native','Retired',0),('shared_native','Active',1),('shared_native','BSDOpened',0),('shared_native','RoleConfirmed',0),('shared_native','DataCompleted',0),('shared_native','ControlFailed',1),('discovery','Epoch',8),('discovery','ServiceMifTx',0),('discovery','Delivered',0),('discovery','InputErrors',1),('discovery','Open',1)]:
    bad=copy.deepcopy(native);bad[section][key]=value;assert not f(before,bad,14,0)['passed'],(section,key)
print('PASS action14 requires matching retired scope, real native role, service TX, BSD RX and clean completion')

stale_scope=copy.deepcopy(before);stale_scope['shared_native']={'Epoch':9}
assert not f(stale_scope,native,14,0)['passed']
assert not f(stale_scope,native,14,0)['native_scope_started']
print('PASS action14 rejects preserved native state when no new native epoch started')

retired=copy.deepcopy(native)
retired['after']['ManagementTx']={'Serial':0}
retired['after']['Residency']={'Generation':11,'Dma':12,'Owner':21}
assert f(before,retired,14,0)['passed']
for key,value in [('Generation',12),('Dma',13),('Owner',22)]:
    bad=copy.deepcopy(retired);bad['after']['Residency'][key]=value
    assert not f(before,bad,14,0)['native_scope_started']
retired['after']['ManagementTx']['Serial']=22
assert not f(before,retired,14,0)['passed']
