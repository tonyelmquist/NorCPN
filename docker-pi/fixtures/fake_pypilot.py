#!/usr/bin/env python3
"""A stand-in pypilot server for screenshots and manual testing.

Speaks pypilot's line protocol on port 23322 (`name=<json>` lines, `watch=`
subscriptions) and simulates a boat: the heading wanders in standby and
steers to the command when engaged, the rudder follows, tacks take a few
seconds. No sensors or motor needed.

    python3 fake_pypilot.py [port]
"""

import json
import math
import random
import selectors
import socket
import sys
import time

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 23322

values = {
    'ap.version': 'pypilot 0.60 (simulated)',
    'ap.enabled': False,
    'ap.mode': 'compass',
    'ap.modes': ['compass', 'gps', 'nav', 'wind', 'true wind'],
    'ap.heading': 123.0,
    'ap.heading_command': 123.0,
    'ap.tack.state': 'none',
    'ap.tack.direction': 'port',
    'ap.tack.timeout': 0,
    'rudder.angle': 0.0,
    'rudder.source': 'sensor',
    'rudder.range': 30,
    'servo.voltage': 12.6,
    'servo.controller': 'arduino',
    'servo.flags': 'SYNC',
    'servo.engaged': False,
    'imu.error': '',
    'imu.warning': '',
    'imu.heading_offset': 0,
    'ap.pilot': 'basic',
    'ap.pilot.basic.P': 0.003,
    'ap.pilot.basic.I': 0.0,
    'ap.pilot.basic.D': 0.09,
    'servo.max_current': 7.0,
    'servo.amp_hours': 1.42,
    'profile': 'default',
}

# The catalogue pypilot sends for `watch={"values": ...}`: type and limits of
# each value. Clients (e.g. the web UI) build their settings pages from it.
INFO = {name: {'type': 'Value'} for name in values}
INFO.update({
    'ap.enabled': {'type': 'BooleanProperty', 'writable': True},
    'ap.mode': {'type': 'EnumProperty', 'writable': True,
                'choices': values['ap.modes']},
    'ap.heading_command': {'type': 'RangeProperty', 'min': -180, 'max': 360,
                           'writable': True},
    'ap.pilot': {'type': 'EnumProperty', 'writable': True,
                 'choices': ['basic', 'learning']},
    'ap.pilot.basic.P': {'type': 'RangeProperty', 'AutopilotGain': True,
                         'min': 0, 'max': 0.025, 'writable': True},
    'ap.pilot.basic.I': {'type': 'RangeProperty', 'AutopilotGain': True,
                         'min': 0, 'max': 0.05, 'writable': True},
    'ap.pilot.basic.D': {'type': 'RangeProperty', 'AutopilotGain': True,
                         'min': 0, 'max': 0.2, 'writable': True},
    'servo.max_current': {'type': 'RangeSetting', 'min': 0, 'max': 60,
                          'units': 'amps', 'writable': True},
    'profile': {'type': 'Value', 'writable': True},
})


class Conn:
    def __init__(self, sock):
        self.sock = sock
        self.buf = b''
        self.watch = {}   # name -> period (0 = every change)
        self.sent = {}    # name -> (time, value)

    def send(self, name):
        line = name + '=' + json.dumps(values[name]) + '\n'
        try:
            self.sock.sendall(line.encode())
        except OSError:
            pass
        self.sent[name] = (time.monotonic(), values[name])


def wrap(h):
    return h % 360


def angle_diff(a, b):
    return (a - b + 180) % 360 - 180


def setval(name, value):
    if name == 'ap.heading_command_delta':
        values['ap.heading_command'] = wrap(values['ap.heading_command'] + value)
    elif name == 'ap.tack.state' and value == 'begin':
        values['ap.tack.state'] = 'waiting'
        values['ap.tack.timeout'] = 3
    elif name in values:
        values[name] = value
        if name == 'ap.enabled':
            values['servo.engaged'] = bool(value)


def step(dt):
    v = values
    if v['ap.tack.state'] == 'waiting':
        v['ap.tack.timeout'] = max(0, v['ap.tack.timeout'] - dt)
        if v['ap.tack.timeout'] == 0:
            v['ap.tack.state'] = 'tacking'
            turn = -100 if v['ap.tack.direction'] == 'port' else 100
            v['ap.heading_command'] = wrap(v['ap.heading_command'] + turn)
    if v['ap.enabled']:
        err = angle_diff(v['ap.heading_command'], v['ap.heading'])
        v['rudder.angle'] = max(-30, min(30, err * 0.8))
        v['ap.heading'] = wrap(v['ap.heading'] + max(-6, min(6, err)) * dt * 0.9
                               + random.uniform(-0.3, 0.3))
        if v['ap.tack.state'] == 'tacking' and abs(err) < 5:
            v['ap.tack.state'] = 'none'
    else:
        v['rudder.angle'] *= 0.9
        v['ap.heading'] = wrap(v['ap.heading'] + random.uniform(-0.4, 0.4))
    v['servo.voltage'] = round(12.6 + random.uniform(-0.05, 0.05), 2)


def main():
    sel = selectors.DefaultSelector()
    server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    server.bind(('0.0.0.0', PORT))
    server.listen()
    server.setblocking(False)
    sel.register(server, selectors.EVENT_READ)
    conns = {}
    last = time.monotonic()
    print('fake pypilot on port', PORT, flush=True)
    while True:
        for key, _ in sel.select(timeout=0.1):
            if key.fileobj is server:
                s, _ = server.accept()
                s.setblocking(False)
                conns[s] = Conn(s)
                sel.register(s, selectors.EVENT_READ)
                continue
            c = conns[key.fileobj]
            try:
                data = key.fileobj.recv(4096)
            except OSError:
                data = b''
            if not data:
                sel.unregister(key.fileobj)
                del conns[key.fileobj]
                continue
            c.buf += data
            while b'\n' in c.buf:
                line, c.buf = c.buf.split(b'\n', 1)
                if b'=' not in line:
                    continue
                name, raw = line.decode().split('=', 1)
                try:
                    value = json.loads(raw)
                except ValueError:
                    continue
                if name == 'watch':
                    for n, period in value.items():
                        if n == 'values' and period is not False:
                            line = 'values=' + json.dumps(INFO) + '\n'
                            key.fileobj.sendall(line.encode())
                            continue
                        if period is False:
                            c.watch.pop(n, None)
                        elif n in values:
                            c.watch[n] = 0 if period is True else period
                            c.send(n)
                else:
                    setval(name, value)
        now = time.monotonic()
        step(now - last)
        last = now
        for c in list(conns.values()):
            for n, period in c.watch.items():
                t, old = c.sent.get(n, (0, None))
                if values[n] != old and now - t >= period:
                    c.send(n)


if __name__ == '__main__':
    main()
