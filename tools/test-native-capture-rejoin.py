import importlib.util,io,json,unittest
from pathlib import Path
s=importlib.util.spec_from_file_location('r',Path(__file__).with_name('native-capture-rejoin.py'));r=importlib.util.module_from_spec(s);s.loader.exec_module(r)
class InputBoundary(unittest.TestCase):
 def test_valid_unicode_ssid(self):
  config=dict(ssid='示例WiFi',password='console-keychain',gateway='192.0.2.1')
  self.assertEqual(r.read_config(io.StringIO(json.dumps(config)+'\n')),config)
 def test_reject_incomplete_or_multiline_input(self):
  for line in ['{}\n','{}','{"ssid":"a","password":"x\\n","gateway":"10.0.0.1"}\n']:
   with self.assertRaises(ValueError):r.read_config(io.StringIO(line))
 def test_utf8_ssid_byte_limit(self):
  for ssid in ('x'*33,'羊'*11):
   with self.assertRaises(ValueError):r.read_config(io.StringIO(json.dumps(dict(ssid=ssid,password='x',gateway='10.0.0.1'))+'\n'))
 def test_router_must_be_ipv4(self):
  with self.assertRaises(ValueError):r.read_config(io.StringIO(json.dumps(dict(ssid='a',password='x',gateway='router.local'))+'\n'))
if __name__=='__main__':unittest.main()
