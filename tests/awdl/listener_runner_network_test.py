from pathlib import Path
import runpy, subprocess
from unittest.mock import patch

module=runpy.run_path(str(Path(__file__).resolve().parents[2]/'scripts/run-listener-context-trial.py'))
with patch.object(subprocess,'check_output',side_effect=['10.0.0.2\n','10.0.0.1\n']) as call:
    command,network=module['wifi_probe']('en3')
    assert command==['/sbin/ping','-n','-b','en3','-S','10.0.0.2']
    assert network=={'interface':'en3','source':'10.0.0.2','gateway':'10.0.0.1'}
    assert [c.args[0] for c in call.call_args_list]==[
        ['/usr/sbin/ipconfig','getifaddr','en3'],['/usr/sbin/ipconfig','getoption','en3','router']]
with patch.object(subprocess,'check_output') as call:
    try:module['wifi_probe']('default');assert False
    except ValueError:pass
    call.assert_not_called()
with patch.object(subprocess,'check_output',return_value=''):
    try:module['wifi_probe']('en3');assert False
    except ValueError:pass
print('PASS explicit Wi-Fi binding, source/router selection and missing-interface fail closed')
