"""Translate the signed-in user's system AirDrop setting to a shared IWM session."""
import json
import os
from pathlib import Path
import select
import signal
import subprocess
import time

BASE = Path(__file__).resolve().parent
quit_requested = False


def stop_service(*_):
    global quit_requested
    quit_requested = True


def status():
    try:
        data = subprocess.check_output([BASE / 'listener-context-trial', '--system-status'], timeout=4)
        current = json.loads(data)
        if isinstance(current, dict) and all(isinstance(current.get(k), int) for k in ('active','managed','epoch','qualified')):
            return current
    except (OSError, ValueError, subprocess.SubprocessError):
        pass
    return None


def start(operation):
    return subprocess.Popen([BASE / 'listener-context-trial', operation],
                            stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL)


def stop_epoch(epoch):
    subprocess.run([BASE / 'native-search-probe', '--native-stop', str(epoch)],
                   check=True, timeout=4, stdout=subprocess.DEVNULL)


def wants_receive(uid, mode):
    return uid >= 501 and mode in (1, 2)


def cold_receive_sample(previous):
    snapshot = json.loads(subprocess.check_output([BASE / 'listener-context-trial', '--status'], timeout=4))
    native, discovery = snapshot['shared_native'], snapshot['discovery']
    if native.get('Epoch', 0) > 1 or discovery.get('RxAddressedLocal', 0) > 0:
        return 'done', None
    if not (native.get('Active') and native.get('SystemManaged') and native.get('Epoch') == 1
            and discovery.get('Epoch') == 1 and discovery.get('Open')):
        return 'wait', None
    first = native.get('ColdSynFirstNs', 0)
    last = native.get('ColdSynLastNs', 0)
    if first and last - first >= 10_000_000_000 and 0 <= time.monotonic_ns() - last <= 10_000_000_000:
        return 'recover', None
    if not discovery.get('RxAddressedGroup'):
        return 'wait', None
    completed = discovery.get('UnicastCompleted', 0)
    if not completed:
        return 'wait', None
    sockets = subprocess.check_output(['/usr/sbin/netstat', '-anl', '-f', 'inet6', '-p', 'tcp'],
                                      timeout=4, text=True)
    pending = set()
    for line in sockets.splitlines():
        fields = line.split()
        if len(fields) >= 6 and fields[0] == 'tcp6' and fields[4].endswith('%awdl0.8770'):
            if fields[5] == 'ESTABLISHED':
                return 'done', None
            if fields[5] == 'SYN_SENT':
                pending.add(fields[4])
    if previous and pending.intersection(previous[0]) and completed > previous[1]:
        return 'recover', None
    return 'wait', (pending, completed) if pending else None


def main():
    # launchd retries after a restart. Never dispatch the new selector to an older driver.
    uuid = (BASE / 'driver-uuid').read_text().strip()
    loaded = subprocess.check_output(['/usr/bin/kmutil', 'showloaded', '--list-only'], text=True)
    if not uuid or uuid not in loaded.split():
        return 1
    observer = job = None
    uid = None
    wanted = stopping = False
    stage = None
    next_try = 0
    delay = 1
    last_stop = None
    idle_check = 0
    stream = b''
    health_due = 0
    health_sample = None
    # Adopt an interrupted daemon's running scope so an initial Off can retire it.
    current = status()
    if current and current['active'] and current['managed']:
        stage = 'adopted'
    while True:
        user = os.stat('/dev/console').st_uid
        if user != uid or (observer and observer.poll() is not None) or quit_requested:
            if observer:
                observer.terminate()
                observer.wait(timeout=3)
            observer = None
            if stage and (uid is not None or user < 501 or quit_requested):
                stopping = True
            wanted = False
            uid = user
            stream = b''
            if uid >= 501 and not quit_requested:
                observer = subprocess.Popen(['/bin/launchctl','asuser',str(uid),
                    '/usr/bin/sudo','-n','-u','#'+str(uid),str(BASE / 'system-mode-watch')],
                    stdout=subprocess.PIPE)
        if observer:
            if select.select([observer.stdout], [], [], .3)[0]:
                stream += os.read(observer.stdout.fileno(), 1024)
                lines = stream.split(b'\n')
                stream = lines.pop()
                for line in lines:
                    new = wants_receive(uid, int(line))
                    if not new and stage:
                        stopping = True
                    if new != wanted:
                        next_try = 0
                        delay = 1
                    wanted = new
        else:
            time.sleep(.25)
        now = time.monotonic()
        if stage and job and job.poll() is not None:
            failed = job.returncode != 0 or (stage == '--separate' and not (status() or {}).get('qualified'))
            job.wait()
            if failed and wanted and not stopping:
                next_try = now + delay
                delay = min(30, 2 * delay)
            stage = job = last_stop = None
            stopping = False
        if not wanted or stopping or stage not in ('--system-receive', 'adopted'):
            health_sample = None
        elif now >= health_due:
            # Compare across two observed five-second sharingd discovery deadlines.
            health_due = now + 10
            try:
                action, health_sample = cold_receive_sample(health_sample)
            except (OSError, ValueError, KeyError, subprocess.SubprocessError):
                action, health_sample = 'wait', None
            if action == 'done':
                health_due = float('inf')
            elif action == 'recover':
                current = status()
                if current and current['active'] and current['managed'] and current['epoch'] == 1:
                    try:
                        stop_epoch(1)
                    except (OSError, subprocess.SubprocessError):
                        health_sample = None
                    else:
                        last_stop = 1
                        health_due = float('inf')
        if stage and (stopping or stage == 'adopted'):
            current = status()
            if current and current['active'] and current['managed']:
                epoch = current['epoch']
                if stopping and epoch != last_stop:
                    try:
                        stop_epoch(epoch)
                    except (OSError, subprocess.SubprocessError):
                        continue
                    last_stop = epoch
            elif current and stage == 'adopted':
                stage = last_stop = None
                stopping = False
        if quit_requested and not stage:
            return 0
        if not wanted and not stage and now >= idle_check:
            # A predecessor can die during admission, before its epoch is published.
            idle_check = now + 3
            current = status()
            if current and current['managed'] and current['active']:
                stage = 'adopted'
                stopping = True
        if wanted and not stage and now >= next_try:
            current = status()
            if current is None:
                next_try = now + 1
                continue
            if current['active']:
                if current['managed']:
                    stage = 'adopted'
                else:
                    next_try = now + 1
                continue
            stage = '--system-receive' if current['qualified'] else '--separate'
            job = start(stage)


if __name__ == '__main__':
    signal.signal(signal.SIGTERM, stop_service)
    signal.signal(signal.SIGINT, stop_service)
    raise SystemExit(main())
