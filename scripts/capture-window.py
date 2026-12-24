#!/usr/bin/env python3
"""Require bounded receiver timestamps before interpreting a paired capture."""
from datetime import datetime

def validate_window(transaction, receiver):
    try:
        def stamp(value):
            if isinstance(value,str) and value.endswith("Z"):value=value[:-1]+"+00:00"
            t=datetime.fromisoformat(value)
            if t.tzinfo is None:raise ValueError('timezone required')
            return t.timestamp()
        start,stop=stamp(transaction['started_utc']),stamp(transaction['ended_utc'])
        ready,end=stamp(receiver['ready_utc']),stamp(receiver['stop_utc'])
        low,high=receiver['remote_minus_local_bounds_s']
        if not all(type(x) in (int,float) for x in (low,high)) or low>high:raise ValueError('clock bounds')
        if receiver['clock_bounds_cover_capture'] is not True:raise ValueError('unproven clock bounds')
        # remote=local+offset; use the latest possible ready and earliest stop.
        covered=start<=stop and ready<=end and ready-low<=start and end-high>=stop
    except (KeyError,TypeError,ValueError,OverflowError):covered=False
    return {'capture_covers_trial':covered,'classification':'covered' if covered else 'invalid_capture_window'}
