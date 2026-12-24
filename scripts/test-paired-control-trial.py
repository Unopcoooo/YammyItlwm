#!/usr/bin/env python3
"""Offline orchestration contracts; never SSH, capture or invoke a driver."""
import argparse, importlib.util, io, json, shlex, subprocess, tempfile, types, unittest
from pathlib import Path
from unittest.mock import patch
R=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('paired',R/'scripts/run-paired-control-trial.py');m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)

class Contracts(unittest.TestCase):
    def args(self,out):
        return argparse.Namespace(output=out,tool=Path('/trial'),expected_uuid='0FB2BED2-A296-3FFB-A984-0D16739036AE',interface='en3',peer='tester@192.0.2.16',host_key_alias='192.0.2.113',socket='/tmp/master',remote_output='/Users/tester/capture with spaces',remote_capture='/capture',remote_clock='/clock.py',remote_rejoin='/rejoin.py',ssid='test',gateway='10.0.0.1',network_input={'ssid':'test','password':'ephemeral-wifi','gateway':'10.0.0.1'})
    def test_shared_native_dispatch(self):
        a=self.args(Path('/new'));a.shared_native=True
        cmd=m.runner_command(a)
        self.assertEqual(cmd.count('--shared-native'),1)
        self.assertNotIn('--shared-data',cmd)
        self.assertNotIn('--p2p-control-session',cmd)
    def test_shared_data_dispatch(self):
        a=self.args(Path('/new'));a.shared_data=True
        cmd=m.runner_command(a)
        self.assertEqual(cmd.count('--shared-data'),1)
        self.assertNotIn('--p2p-control-session',cmd)
        self.assertNotIn('--p2p-probe',cmd)
    def test_exact_cli_and_shell(self):
        a=self.args(Path('/new'));cmd=m.runner_command(a)
        self.assertEqual(cmd.count('--p2p-control-session'),1);self.assertNotIn('--separate',cmd)
        p=subprocess.run(cmd+['--help'],capture_output=True,text=True);self.assertEqual(p.returncode,0)
        script=m.remote_script(a)
        self.assertEqual(script.count('subprocess.Popen'),2)
        self.assertNotIn('capture_pid=$!',script);self.assertIn('test ! -e',script)
        self.assertNotIn('sudo -v',script);self.assertNotIn('CAPTURE_READY',script)
        self.assertEqual(subprocess.run(['/bin/sh','-n'],input=script,text=True).returncode,0)
    def test_credential_line_has_real_newline(self):
        a=self.args(Path('/new'));line=m.remote_script(a).splitlines()[-2]
        prefix=line.split(' | /usr/bin/python3 -c ',1)[0]
        result=subprocess.run(['/bin/sh','-c',prefix],capture_output=True,text=True,check=True)
        self.assertTrue(result.stdout.endswith('\n'))
        self.assertEqual(json.loads(result.stdout),a.network_input)

    def test_one_sender_or_none(self):
        for launch_failed,runner_exit in [(False,0),(False,1),(True,0)]:
            with tempfile.TemporaryDirectory() as tmp:
                out=Path(tmp)/'result';a=self.args(out);calls=[]
                def run(cmd,**kwargs):
                    calls.append(cmd);return subprocess.CompletedProcess(cmd,runner_exit if '--p2p-control-session' in cmd and '--help' not in cmd else 0)
                with patch.object(m.argparse.ArgumentParser,'parse_args',return_value=a),patch.object(m,'preflight',return_value={}),patch.object(m.getpass,'getpass',return_value='temporary-secret'),patch.object(m,'clock_probe'),patch.object(m,'witness'),patch.object(m,'launch',side_effect=RuntimeError('no ack') if launch_failed else None),patch.object(m.subprocess,'run',side_effect=run),patch.object(m.time,'sleep'):
                    if launch_failed:
                        with self.assertRaises(RuntimeError):m.main()
                    elif runner_exit:
                        with self.assertRaises(SystemExit):m.main()
                    else:m.main()
                record=json.loads((out/'orchestration.json').read_text());actual=[x for x in calls if '--p2p-control-session' in x and '--help' not in x]
                self.assertEqual(len(actual),0 if launch_failed else 1)
                self.assertEqual(record['sender_invocations'],len(actual));self.assertFalse(record['capture_ready_claim'])
                for p in out.iterdir():self.assertNotIn('temporary-secret',p.read_text())
    def test_real_pipe_prompt_and_ack(self):
        with tempfile.TemporaryDirectory() as tmp:
            shim=Path(tmp)/'ssh'
            shim.write_text('#!/usr/bin/env python3\nimport sys\nassert "-tt" in sys.argv\nassert "stty -echo" in sys.argv[-1] and "-icanon min 1 time 0" in sys.argv[-1] and "/bin/sh +i -s" in sys.argv[-1]\nprint("PAIRED_AUTH:",end="",flush=True)\nassert sys.stdin.readline().strip()=="ephemeral"\nprint("ROOT_READY",end="",flush=True)\nscript=""\nfor line in sys.stdin:\n script+=line\n if line.strip()=="exit":break\nassert "CAPTURE_LAUNCHED" in script\nprint("CAPTURE_LAUNCHED",flush=True)\n')
            shim.chmod(0o700)
            m.launch(self.args(Path(tmp)/'out'),[str(shim),'peer'],'ephemeral')

    def test_recovery_readiness_precedes_clock_and_ack(self):
        for allowed in (False,True):
            with tempfile.TemporaryDirectory() as tmp:
                a=self.args(Path(tmp)/'out');a.remote_output=str(Path(tmp)/'capture')
                a.remote_clock=str(Path(tmp)/'clock.py')
                code=shlex.split(m.remote_script(a).splitlines()[-2])[-1]
                calls=[];stdout=io.StringIO()
                def spawn(cmd,**kw):
                    calls.append(cmd)
                    if len(calls)==1:
                        Path(a.remote_output+'.association.json').write_text(json.dumps(dict(phase='ready',network_identity_verified=True) if allowed else dict(error='application_keychain_unavailable')))
                    return types.SimpleNamespace(stdin=io.BytesIO())
                with patch.object(m.subprocess,'Popen',side_effect=spawn),patch.object(m.sys,'stdin',types.SimpleNamespace(buffer=io.BytesIO(b'{}\n'))),patch.object(m.sys,'stdout',stdout):
                    if allowed:exec(compile(code,'remote-launcher','exec'),{})
                    else:
                        with self.assertRaisesRegex(RuntimeError,'application_keychain_unavailable'):exec(compile(code,'remote-launcher','exec'),{})
                self.assertEqual(len(calls),2 if allowed else 1)
                self.assertEqual('CAPTURE_LAUNCHED' in stdout.getvalue(),allowed)

    def test_reject_bad_inputs_before_rf(self):
        a=self.args(Path('/new'));a.tool=Path('/definitely-missing')
        with self.assertRaises(ValueError):m.preflight(a)

if __name__=='__main__':unittest.main()
