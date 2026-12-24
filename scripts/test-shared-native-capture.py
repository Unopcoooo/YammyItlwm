from pathlib import Path
import copy,importlib.util,json,re,struct,zlib
S=Path(__file__).resolve().parents[1];R=S.parents[1]
spec=importlib.util.spec_from_file_location('native_air',S/'scripts/verify-shared-native-capture.py');m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
reference=m.load_reference(R/'tools/verify-shared-control-air-capture.py')
sender=json.loads((R/'reports/native-bsd-data-c39-20261114/boot-validation/paired-02/sender.json').read_text())
sender['after']['Action']=14;a=sender['after'];mgmt=a['ManagementTx'];generation=sender['resources']['Generation'];dma=sender['resources']['DmaEpochLow']
rows=a['ControlSession']['Records'];local=bytes.fromhex(rows[0]['Frame']['hex'])[10:16]
def native(frame,nonce):
    out=bytearray(frame);out[32]^=nonce;at=40
    while at<len(out):
        n=int.from_bytes(out[at+1:at+3],'little')
        if out[at]==24:out[at+3:at+9]=local;out[at+9:at+15]=local
        at+=3+n
    return bytes(out)
psf=native(bytes.fromhex(rows[0]['Frame']['hex']),91);mif=native(bytes.fromhex(rows[1]['Frame']['hex']),92)
raw=(S/'tests/awdl/fixtures/native_mif_oob.hpp').read_text().split('nativeMifFixture[]={',1)[1].split('};',1)[0]
raw=bytes(map(int,raw.split(',')));at=0
while at<len(raw):
    n=int.from_bytes(raw[at+1:at+3],'little')
    if raw[at] in (16,2):mif+=raw[at:at+3+n]
    at+=3+n
data=bytearray.fromhex(mgmt['DataWire']['hex']);data[34]^=1
native_frames=[psf,mif,bytes(data)]
sender['shared_native']={'Generation':generation,'Dma':dma,'TicketSerial':mgmt['Serial'],'Active':0,'Retired':1,'BSDOpened':1,'RoleConfirmed':1,'Records':[]}
for kind,frame in zip((0,3,8),native_frames):
    sender['shared_native']['Records'].append({'Kind':kind,'Frame':{'hex':frame.hex()},'SubmittedNs':10,'CompletedNs':20,'Error':0,'Status':0x201,'Reclaimed':1,'InWindow':1})
frames=[bytes.fromhex(r['Frame']['hex']) for r in rows]+[bytes.fromhex(mgmt['DataWire']['hex'])]+native_frames
def capture(frames):
    raw=struct.pack('<IHHIIII',0xa1b2c3d4,2,4,0,0,2048,127)
    for i,f in enumerate(frames):
        radio=struct.pack('<BBHIBxHH',0,0,14,10,16,2437,0xa0)
        p=radio+f+struct.pack('<I',zlib.crc32(f));raw+=struct.pack('<IIII',1,i*10000,len(p),len(p))+p
    return raw
v=m.analyze(sender,capture(frames),reference);assert v['content_match_pass'] and v['matched_frames']==6
assert not m.analyze(sender,capture(frames[:-1]),reference)['content_match_pass']
wrong=bytearray(frames[-1]);wrong[-1]^=1;assert not m.analyze(sender,capture(frames[:-1]+[bytes(wrong)]),reference)['content_match_pass']
for field,value in [('TicketSerial',mgmt['Serial']+1),('Active',1),('Retired',0),('BSDOpened',0),('RoleConfirmed',0)]:
    bad=copy.deepcopy(sender);bad['shared_native'][field]=value
    try:m.analyze(bad,capture(frames),reference)
    except ValueError:pass
    else:raise AssertionError(field)
bad=copy.deepcopy(sender);bad['after']['Result']=4
try:m.analyze(bad,capture(frames),reference)
except ValueError:pass
else:raise AssertionError('failed native trial counted as success')
assert m.analyze(bad,capture(frames),reference,True)['diagnostic_submissions_only']
print('PASS synthetic native capture: bootstrap/native/service/data matching; missing or changed data, stale scope and incomplete BSD proof rejected. No OTA claim.')
