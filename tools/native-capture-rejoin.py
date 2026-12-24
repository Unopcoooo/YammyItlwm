#!/usr/bin/env python3
"""Credential input validation and canonical entry for GUI-authorized capture recovery."""
from pathlib import Path
import ipaddress,json,runpy

def read_config(stream):
    line=stream.readline(8193)
    if len(line)>8192 or not line.endswith('\n'):raise ValueError('invalid input length')
    c=json.loads(line)
    if not isinstance(c,dict) or any(not isinstance(c.get(k),str) or not c[k] or '\n' in c[k] or '\r' in c[k] for k in ['ssid','password','gateway']):raise ValueError('missing network input')
    if len(c['ssid'].encode())>32:raise ValueError('invalid SSID length')
    c['gateway']=str(ipaddress.IPv4Address(c['gateway']));return c


if __name__=='__main__':
    runpy.run_path(str(Path(__file__).with_name('native-gui-capture-rejoin.py')),run_name='__main__')
