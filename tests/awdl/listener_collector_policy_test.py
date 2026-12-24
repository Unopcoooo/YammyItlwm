#!/usr/bin/env python3
"""No hardware calls: validate the collector's current-inventory admission."""
from pathlib import Path
import runpy
f=runpy.run_path(str(Path(__file__).resolve().parents[2]/'scripts/run-listener-context-trial.py'))['inventory_ready']
r={'InitialInventoryPolicy':1,'ImageStartupWitnessed':1,'MacUnknownMask':0,'BindingUnknownMask':0,
   'BindingKnownMask':7,'MacRole0':5,'MacTsf0':0,'ResourcePreflightResult':0,
   'MacPresentMask':1,'MacAbsentMask':14,'MacAuthoritativeMask':1,'PhyAuthoritativeMask':7}
assert f(r)
r['ResourcePreflightResult']=1;assert f(r)
for key,value in [('ResourcePreflightResult',2),('MacUnknownMask',2),('BindingUnknownMask',1),
                  ('MacAbsentMask',12),('MacAuthoritativeMask',0),('InitialInventoryPolicy',0),('MacRole0',2)]:
    q=dict(r);q[key]=value;assert not f(q),(key,value)
assert not f(None) and not f({})
print('PASS collector: skipped preflight is diagnostic; failed preflight/unknown or unqualified inventory refuses')
