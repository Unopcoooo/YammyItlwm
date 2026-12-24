#!/usr/bin/env python3
"""Match action14's real qualification/native submissions in an external capture.

Reuses the established radiotap/FCS parser and clock-window validator. Content
matching is independent reception evidence, never peer protocol acceptance.
"""
from pathlib import Path
import argparse,hashlib,importlib.util,json,sys

def load_reference(path):
    sys.path.insert(0,str(path.parent))
    spec=importlib.util.spec_from_file_location('shared_air_reference',path)
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    return module

def normalize(frame):
    if len(frame)<24 or frame[0] not in (8,0xd0) or frame[1]&~8 or frame[22]&15:return None
    out=bytearray(frame);out[1]&=~8;out[2:4]=b'\0\0';out[22:24]=b'\0\0';return bytes(out)

def service_mif(frame):
    if len(frame)<40 or frame[0]!=0xd0 or frame[30]!=3:return False
    at=40;types=[]
    while at<len(frame):
        if len(frame)-at<3:return False
        n=int.from_bytes(frame[at+1:at+3],'little')
        if n>len(frame)-at-3:return False
        types.append(frame[at]);at+=n+3
    return types.count(16)==1 and types.count(2)==3

def native_self(frame):
    at=40;found=0
    while at<len(frame):
        if len(frame)-at<3:return False
        n=int.from_bytes(frame[at+1:at+3],'little')
        if n>len(frame)-at-3:return False
        if frame[at]==24:
            if n!=40 or frame[at+3:at+9]!=frame[10:16] or frame[at+9:at+15]!=frame[10:16]:return False
            found+=1
        at+=n+3
    return found==1

def analyze(sender,capture,reference,diagnostic=False):
    state=sender['after'];native=sender.get('shared_native') or {};data=state.get('ManagementTx') or {}
    resources=sender['resources'];dma=(resources['DmaEpochHigh']<<32)|resources['DmaEpochLow']
    if (state['Action']!=14 or native.get('Generation')!=resources['Generation'] or native.get('Dma')!=dma or
            native.get('TicketSerial')!=data.get('Serial') or not native.get('TicketSerial') or
            native.get('Active')!=0 or native.get('Retired')!=1 or data.get('Pending') or
            any(state.get(k,1) for k in ('Busy','ProtectedResources','PowerLease','StationLease','TimeEventLease'))):
        raise ValueError('require matching actual native scope and complete retirement')
    if not diagnostic and state['Result']!=2:raise ValueError('native transaction did not pass')
    rows=[]
    for row in state['ControlSession']['Records']:
        rows.append(('qualification_control',row['Kind'],bytes.fromhex(row['Frame']['hex'])))
    if not data.get('DataPassed'):raise ValueError('shared data prerequisite did not pass')
    rows.append(('qualification_data',8,bytes.fromhex(data['DataWire']['hex'])))
    actual=0
    for row in native.get('Records',[]):
        if not row.get('SubmittedNs'):continue
        if row.get('CompletedNs',0)<row['SubmittedNs']:raise ValueError('incomplete submission')
        if not diagnostic and (row['Error'] or row['Status']&255 not in (1,2) or row.get('Reclaimed')!=1 or row.get('InWindow')!=1):
            raise ValueError('native submission lacks successful owned completion')
        rows.append(('native',row['Kind'],bytes.fromhex(row['Frame']['hex'])));actual+=1
    if not actual:raise ValueError('no real native submissions')
    if not diagnostic and (not native.get('BSDOpened') or not native.get('RoleConfirmed') or
            not any(label=='native' and service_mif(frame) for label,kind,frame in rows) or
            not any(label=='native' and kind==8 for label,kind,frame in rows)):
        raise ValueError('require real native service MIF and BSD data submissions')
    expected={};matches=[[] for _ in rows];local=rows[0][2][10:16]
    for index,(label,kind,frame) in enumerate(rows):
        key=normalize(frame)
        if key is None or key in expected or frame[10:16]!=local or frame[16:22]!=bytes.fromhex('002500ff9473'):
            raise ValueError('invalid/duplicate submission identity')
        if kind==8:
            if frame[0]!=8 or len(frame)<80 or frame[24:34]!=bytes.fromhex('aaaa030017f208000304') or frame[38:40]!=b'\x86\xdd':
                raise ValueError('invalid data envelope')
            if frame[40]>>4!=6 or len(frame)!=80+int.from_bytes(frame[44:46],'big'):raise ValueError('invalid IPv6 length')
        elif kind not in (0,3) or frame[0]!=0xd0 or len(frame)<40 or frame[30]!=kind:
            raise ValueError('invalid control envelope')
        elif label=='native' and not native_self(frame):raise ValueError('native local-master profile differs from execution')
        expected[key]=index
    for packet,timestamp,complete,raw in reference.air.packets(capture):
        if not complete:continue
        try:frame=reference.air.radio(raw,2437)
        except ValueError:continue
        index=expected.get(normalize(frame))
        if index is not None:matches[index].append({'packet':packet,'timestamp_ns':timestamp})
    return {'diagnostic_submissions_only':diagnostic,'content_match_pass':all(matches),
            'expected_frames':len(rows),'matched_frames':sum(bool(v) for v in matches),
            'capture_sha256':hashlib.sha256(capture).hexdigest(),
            'frames':[{'scope':label,'kind':kind,'bytes':len(frame),'matches':matches[i]} for i,(label,kind,frame) in enumerate(rows)],
            'scope':'Exact emitted bodies in an independent receiver capture; receiver channel metadata and empirical clock bounds apply. No peer acceptance or absolute airtime latency claim.'}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('sender','capture','transaction','window','request-evidence','output'):p.add_argument('--'+key,type=Path,required=True)
    p.add_argument('--reference',type=Path,default=Path(__file__).resolve().parents[3]/'tools/verify-shared-control-air-capture.py')
    p.add_argument('--diagnostic-submissions',action='store_true');a=p.parse_args()
    evidence=json.loads(a.request_evidence.read_text())
    if evidence.get('requested_action')!=14 or not evidence.get('native_scope_started') or not evidence.get('same_firmware_dma_epoch'):
        raise SystemExit('not a new matching native transaction')
    if not a.diagnostic_submissions and not evidence.get('passed'):raise SystemExit('native prerequisites did not pass')
    reference=load_reference(a.reference)
    window=reference.validate_window(json.loads(a.transaction.read_text()),json.loads(a.window.read_text()))
    if not window['capture_covers_trial']:raise SystemExit('capture does not cover transaction')
    result=analyze(json.loads(a.sender.read_text()),a.capture.read_bytes(),reference,a.diagnostic_submissions)
    with a.output.open('x') as stream:stream.write(json.dumps(result,indent=2)+'\n')
    print(json.dumps({'matched':result['matched_frames'],'expected':result['expected_frames'],'passed':result['content_match_pass']}))
if __name__=='__main__':main()
