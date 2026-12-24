#!/usr/bin/env python3
"""Correlate one actual action11 with passive AWDL neighbor snapshots.
An absent neighbor is not a peer rejection or proof that no frame arrived.
"""
import argparse,importlib.util,ipaddress,json
from datetime import datetime
from pathlib import Path

s=importlib.util.spec_from_file_location('listener_trial',Path(__file__).with_name('run-listener-context-trial.py'))
trial=importlib.util.module_from_spec(s);s.loader.exec_module(trial)

def mac(value):
    fields=value.split(':')
    if len(fields)!=6:raise ValueError('six MAC bytes required')
    return bytes(int(x,16) for x in fields)

def neighbor_matches(line,address):
    fields=line.split()
    if len(fields)<4 or '%awdl0' not in fields[0] or fields[2]!='awdl0' or 'permanent' not in fields[3:]:return False
    try:
        raw=bytearray(address);raw[0]^=2
        expected=ipaddress.IPv6Address(bytes.fromhex('fe80000000000000')+raw[:3]+b'\xff\xfe'+raw[3:])
        return mac(fields[1])==address and ipaddress.IPv6Address(fields[0].split('%')[0])==expected
    except (ValueError,OverflowError):return False

def analyze(before,transaction,receivers,bsd_mac=None):
    sender=json.loads(transaction['stdout'])
    evidence=trial.transaction_evidence(before,sender,11,transaction['exit'])
    result=dict(transaction=evidence,formal_frames=0,completed=0,peer_acceptance='not_proven',peer_rejection='not_proven',receivers={})
    if not evidence['control_session_started']:
        result['verdict']='not_tested_no_new_control_session';return result
    state=sender['after'];control=state['ControlSession'];records=control['Records']
    if control['Frames']!=len(records) or not records:
        result['verdict']='no_formal_transmission';return result
    addresses=[]
    for row in records:
        frame=bytes.fromhex(row['Frame']['hex'])
        if len(frame)<40 or len(frame)!=row['Frame']['bytes'] or frame[0]!=0xd0 or frame[30]!=row['Kind']:raise ValueError('invalid frame metadata')
        addresses.append(frame[10:16])
        if row['SubmittedNs']<state['ReceiveObservation']['StartedNs'] or row['CompletedNs']<row['SubmittedNs']:raise ValueError('stale submission timestamps')
    if any(x!=addresses[0] for x in addresses):raise ValueError('mixed sender identities')
    if evidence['passed'] and (control['Completed']!=len(records) or any(r['Error'] or r['Status']&255 not in (1,2) for r in records)):raise ValueError('contradictory successful completion')
    address=addresses[0];result.update(formal_frames=len(records),completed=control['Completed'],source_mac=address.hex(':'),sender_passed=evidence['passed'])
    if bsd_mac is not None:result['bsd_identity_matches']=mac(bsd_mac)==address
    start=int(datetime.fromisoformat(transaction['started_utc']).timestamp()*1e9)
    end=int(datetime.fromisoformat(transaction['ended_utc']).timestamp()*1e9)
    for name,receiver in receivers.items():
        samples=receiver['samples'];low,high=receiver.get('remote_minus_local_bounds_ns',(0,0));intervals=[]
        for row in samples:
            if 'local_before_ns' in row:a,b=row['local_before_ns'],row['local_after_ns']
            else:a,b=row['before_ns']-high,row['after_ns']-low
            if b<a:raise ValueError('inverted sample interval')
            hit=any(neighbor_matches(line,address) for line in row['awdl_lines'])
            intervals.append((a,b,hit,row['exit']))
        covered=bool(intervals and intervals[0][1]<=start and intervals[-1][0]>=end and all(x[3]==0 for x in intervals))
        baseline=any(hit for a,b,hit,_ in intervals if b<start)
        observed=any(hit for a,b,hit,_ in intervals if b>=start)
        new=covered and not baseline and observed
        result['receivers'][name]=dict(samples=len(samples),transaction_bracketed=covered,baseline_mapping=baseline,mapping_observed=observed,new_mapping_observed=new)
    if evidence['passed'] and any(x['new_mapping_observed'] for x in result['receivers'].values()):result['peer_acceptance']='new_neighbor_mapping_only'
    result['verdict']='mapping_observed' if result['peer_acceptance']!='not_proven' else 'no_mapping_proof'
    result['scope']='Permanent AWDL neighbor mapping only; missing mapping does not establish rejection, and mapping does not verify AirDrop service or file transfer.'
    return result

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--trial',type=Path,required=True);p.add_argument('--output',type=Path,required=True);p.add_argument('--bsd-mac');a=p.parse_args()
    before=json.loads(json.loads((a.trial/'sender-trial/before.json').read_text())['stdout'])
    transaction=json.loads((a.trial/'sender-trial/transaction.json').read_text());receivers={}
    for name,file in [('native','neighbors.jsonl'),('ipad','ipad-neighbors.jsonl')]:
        path=a.trial/file
        if path.exists():receivers[name]=dict(samples=[json.loads(x) for x in path.read_text().splitlines()])
    if 'native' in receivers:
        clocks=json.loads((a.trial/'clock-pre.json').read_text())+json.loads((a.trial/'clock-post.json').read_text())
        receivers['native']['remote_minus_local_bounds_ns']=(min(x['remote_ns']-x['local_after_ns'] for x in clocks),max(x['remote_ns']-x['local_before_ns'] for x in clocks))
    value=analyze(before,transaction,receivers,a.bsd_mac);a.output.write_text(json.dumps(value,indent=2)+'\n');print(json.dumps(value,indent=2))
if __name__=='__main__':main()
