import copy,importlib.util,json,unittest
from pathlib import Path

s=importlib.util.spec_from_file_location('peer',Path(__file__).with_name('analyze-native-peer-observation.py'));m=importlib.util.module_from_spec(s);s.loader.exec_module(m)
class Evidence(unittest.TestCase):
 def inputs(self):
  resources=dict(Generation=5,DmaEpochHigh=0,DmaEpochLow=6)
  old=dict(Action=11,Attempt=5,ReceiveObservation=dict(StartedNs=1))
  records=[]
  for kind in (0,3):
   wire=bytearray(40);wire[0]=0xd0;wire[10:16]=bytes.fromhex('020000000001');wire[30]=kind
   records.append(dict(Frame=dict(bytes=40,hex=wire.hex()),Kind=kind,SubmittedNs=3,CompletedNs=4,Error=0,Status=513))
  c=dict(Generation=5,Dma=6,Frames=2,Completed=2,Records=records)
  after=dict(Action=11,Attempt=6,Result=2,ControlSession=c,ReceiveObservation=dict(StartedNs=2))
  before=dict(after=old,resources=resources)
  transaction=dict(exit=0,started_utc='1970-01-01T00:01:40+00:00',ended_utc='1970-01-01T00:01:41+00:00',stdout=json.dumps(dict(before=old,after=after,resources=resources,ior_return=0)))
  samples=[dict(local_before_ns=99_000_000_000,local_after_ns=99_100_000_000,awdl_lines=[],exit=0),dict(local_before_ns=101_500_000_000,local_after_ns=101_600_000_000,awdl_lines=[],exit=0)]
  return before,transaction,dict(native=dict(samples=samples))
 def test_stale_control_is_not_a_new_transmission(self):
  b,t,r=self.inputs();value=json.loads(t['stdout']);value['after']['ReceiveObservation']=copy.deepcopy(b['after']['ReceiveObservation']);value['after']['Result']=4;t['stdout']=json.dumps(value);t['exit']=1
  out=m.analyze(b,t,r);self.assertEqual(out['formal_frames'],0);self.assertEqual(out['verdict'],'not_tested_no_new_control_session')
 def test_no_mapping_does_not_mean_rejected(self):
  b,t,r=self.inputs();out=m.analyze(b,t,r,'02:00:00:00:00:02')
  self.assertEqual(out['formal_frames'],2);self.assertEqual(out['peer_rejection'],'not_proven');self.assertFalse(out['bsd_identity_matches'])
 def test_new_mapping_is_only_neighbor_evidence(self):
  b,t,r=self.inputs();r['native']['samples'][-1]['awdl_lines']=['fe80::ff:fe00:1%awdl0 2:0:0:0:0:1 awdl0 permanent R']
  out=m.analyze(b,t,r);self.assertEqual(out['peer_acceptance'],'new_neighbor_mapping_only');self.assertEqual(out['peer_rejection'],'not_proven')
 def test_wrong_ipv6_mapping_does_not_match(self):
  self.assertFalse(m.neighbor_matches('fe80::bad%awdl0 2:0:0:0:0:1 awdl0 permanent R',bytes.fromhex('020000000001')))
 def test_preexisting_mapping_is_not_new_acceptance(self):
  b,t,r=self.inputs()
  for row in r['native']['samples']:row['awdl_lines']=['fe80::ff:fe00:1%awdl0 2:0:0:0:0:1 awdl0 permanent R']
  self.assertEqual(m.analyze(b,t,r)['peer_acceptance'],'not_proven')
if __name__=='__main__':unittest.main()
