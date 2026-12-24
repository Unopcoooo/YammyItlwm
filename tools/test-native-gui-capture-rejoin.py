import importlib.util,json,tempfile,unittest
from pathlib import Path
from unittest.mock import patch
import subprocess

s=importlib.util.spec_from_file_location('gui',Path(__file__).with_name('native-gui-capture-rejoin.py'));m=importlib.util.module_from_spec(s);s.loader.exec_module(m)
class TestGUIRecovery(unittest.TestCase):
 def test_authorization_error_aborts_wait(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d)/'status';p.write_text(json.dumps(dict(error='location_not_authorized')))
   with self.assertRaisesRegex(RuntimeError,'location_not_authorized'):m.wait_status(p,{'ready'},1)
 def test_absent_ready_cannot_qualify(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d)/'status';p.write_text(json.dumps(dict(phase='authorization')))
   with self.assertRaises(TimeoutError):m.wait_status(p,{'ready'},0)
 def test_ready_requires_target_identity_from_app(self):
  with tempfile.TemporaryDirectory() as d:
   p=Path(d)/'status';p.write_text(json.dumps(dict(phase='ready',network_identity_verified=True,channel=36)))
   self.assertEqual(m.wait_status(p,{'ready'},1)['channel'],36)
 def test_gateway_is_bound_and_old_lease_is_insufficient(self):
  calls=[]
  def run(args,**kw):
   calls.append(args)
   return subprocess.CompletedProcess(args,1 if args[0]=='/sbin/ping' else 0,'192.0.2.5','')
  with patch.object(m.subprocess,'run',side_effect=run),patch.object(m.time,'sleep'):
   self.assertFalse(m.gateway(dict(gateway='192.0.2.1')))
  self.assertIn(['/sbin/ping','-n','-b','en0','-S','192.0.2.5','-c','1','-W','1000','192.0.2.1'],calls)
if __name__=='__main__':unittest.main()
