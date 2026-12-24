#!/usr/bin/env python3
import importlib.util
from pathlib import Path

root = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('collector', root / 'scripts/collect-coexistence-resources.py')
collector = importlib.util.module_from_spec(spec)
spec.loader.exec_module(collector)
node = lambda v: {'AWDLRxProbe': {'CoexistenceResources': v}}
assert collector.extract([{}]) is None
value = {'Version': 1, 'Generation': 7, 'MacUnknownMask': 15, 'MacRole0': 0xffffffff}
assert collector.extract([{'IORegistryEntryChildren': [node(value)]}]) == value
assert collector.extract([node({'Version': 1, 'MacRole0': -1, 'DmaEpochLow': -(1 << 31)})]) == {'Version': 1, 'MacRole0': 0xffffffff, 'DmaEpochLow': 0x80000000}
for tree in [[node(value), node(value)], [node({})], [node({'Version': 2})],
             [node({'Version': 1, 'Generation': True})],
             [node({'Version': 1, 'MacRole0': -(1 << 31) - 1})],
             [node({'Version': 1, 'Generation': 2**32})],
             [node({'Version': 1, 'Pointer': 'unexpected string'})]]:
    try:
        collector.extract(tree)
    except ValueError:
        pass
    else:
        raise AssertionError(tree)
print('PASS readonly collector: absent, nested, duplicate, version and numeric bounds')
