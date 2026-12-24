#!/usr/bin/env python3
"""Read numeric resource diagnostics only; never invoke a user client or radio command."""
import argparse
import datetime
import json
import plistlib
import subprocess


def extract(tree):
    found = []
    def visit(node):
        if not isinstance(node, dict):
            return
        snapshot = node.get('AWDLRxProbe', {}).get('CoexistenceResources')
        if snapshot is not None:
            if not isinstance(snapshot, dict) or not snapshot:
                raise ValueError('invalid resource snapshot')
            if any(type(v) is not int or not -(1 << 31) <= v <= 0xffffffff for v in snapshot.values()):
                raise ValueError('resource snapshot must contain 32-bit integer values')
            # ioreg serializes OSNumber(32) values with bit 31 set as signed XML integers.
            snapshot = {k: v & 0xffffffff for k, v in snapshot.items()}
            if snapshot.get('Version') != 1:
                raise ValueError('unsupported resource snapshot version')
            found.append(snapshot)
        for child in node.get('IORegistryEntryChildren', []):
            visit(child)
    for root in tree:
        visit(root)
    if len(found) > 1:
        raise ValueError('multiple controllers; select a controller before interpreting resources')
    return found[0] if found else None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--input-plist', help='Read an archived IORegistry plist instead of the system')
    args = parser.parse_args()
    if args.input_plist:
        with open(args.input_plist, 'rb') as stream:
            raw = stream.read()
    else:
        raw = subprocess.check_output(['/usr/sbin/ioreg', '-a', '-r', '-c',
                                       'AirportItlwm', '-l', '-w', '0'], timeout=15)
    snapshot = extract(plistlib.loads(raw))
    print(json.dumps({'at': datetime.datetime.now(datetime.timezone.utc).isoformat(),
                     'available': snapshot is not None, 'resources': snapshot,
                     'allocation_authorized': False,
                     'note': 'Observation only; unknown is not free. No RF commands issued.'}, indent=2))


if __name__ == '__main__':
    main()
