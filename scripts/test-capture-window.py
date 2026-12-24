import importlib.util
from pathlib import Path
s=importlib.util.spec_from_file_location('window',Path(__file__).with_name('capture-window.py'))
m=importlib.util.module_from_spec(s);s.loader.exec_module(m)
t={'started_utc':'2026-11-13T07:36:32.255173+00:00','ended_utc':'2026-11-13T07:36:33.029047+00:00'}
r={'ready_utc':'2026-11-13T07:36:30+00:00','stop_utc':'2026-11-13T07:36:40+00:00','remote_minus_local_bounds_s':[-1,1],'clock_bounds_cover_capture':True}
assert m.validate_window(t,r)['capture_covers_trial']
r['ready_utc']='2026-11-13T07:36:35.108665+00:00'
assert not m.validate_window(t,r)['capture_covers_trial']
r['ready_utc']='2026-11-13T07:36:32+00:00'
assert not m.validate_window(t,r)['capture_covers_trial']
r['ready_utc']='2026-11-13T07:36:30+00:00';r['clock_bounds_cover_capture']=False
assert not m.validate_window(t,r)['capture_covers_trial']
assert not m.validate_window(t,{})['capture_covers_trial']
print('PASS valid coverage, actual late capture, clock uncertainty and missing proof')

r['clock_bounds_cover_capture']=True
r['ready_utc']='2026-11-13T07:36:30.000Z';r['stop_utc']='2026-11-13T07:36:40.000Z'
assert m.validate_window(t,r)['capture_covers_trial']
r['ready_utc']='2026-11-13T07:36:30'
assert not m.validate_window(t,r)['capture_covers_trial']
print('PASS native ISO8601 Z timestamps on Python3.9; naive timestamps remain rejected')
