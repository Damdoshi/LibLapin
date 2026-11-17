"""Drive the actual flashback-network program in separate local processes."""

import os
import queue
import socket
import subprocess
import threading
import time


class Process:
    def __init__(self, command):
        self.process = subprocess.Popen(
            command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
            stderr=subprocess.PIPE, text=True, bufsize=1,
        )
        self.lines = []
        self.errors = []
        self.events = queue.Queue()

        def collect(stream, output, notify):
            for line in stream:
                output.append(line.rstrip())
                if notify:
                    self.events.put(line.rstrip())

        self.threads = [
            threading.Thread(
                target=collect, args=(self.process.stdout, self.lines, True),
                daemon=True,
            ),
            threading.Thread(
                target=collect, args=(self.process.stderr, self.errors, False),
                daemon=True,
            ),
        ]
        for thread in self.threads:
            thread.start()

    def send(self, line):
        self.process.stdin.write(line + '\n')
        self.process.stdin.flush()

    def wait(self, prefix, timeout=15):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            try:
                line = self.events.get(timeout=min(0.1, max(0.001, deadline - time.monotonic())))
            except queue.Empty:
                if self.process.poll() is not None:
                    raise RuntimeError(
                        f'Process exited {self.process.returncode}: {self.lines} {self.errors}'
                    )
                continue
            if line.startswith(prefix):
                return line
        raise RuntimeError(f'Timed out waiting for {prefix}: {self.lines} {self.errors}')

    def finish(self, server=False):
        if self.process.poll() is None:
            if server:
                self.process.terminate()
            else:
                self.send('quit')
        self.process.wait(timeout=15)
        for thread in self.threads:
            thread.join(timeout=1)
        if self.process.returncode:
            raise RuntimeError(f'Process exit {self.process.returncode}: {self.lines} {self.errors}')
        if any('Sanitizer' in line or 'runtime error:' in line for line in self.errors):
            raise RuntimeError(self.errors)


def check(binary):
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as temporary:
        temporary.bind(('127.0.0.1', 0))
        port = temporary.getsockname()[1]
    processes = []
    try:
        server = Process([str(binary), '--server', str(port)])
        processes.append(server)
        server.wait('SERVER ')
        members = ['alice', 'bob', 'carol', 'arbiter']
        clients = {}

        def connect(name):
            client = Process([str(binary), '--headless', name, '127.0.0.1', str(port)])
            processes.append(client)
            clients[name] = client
            client.wait('AUTH ' + name)
            if name in members:
                server.wait('READY ' + name)

        def state(name, command='state'):
            clients[name].send(command)
            return clients[name].wait('STATE ' + name + ' ').split()

        def submit(name, command):
            clients[name].send(command)
            deliveries = [
                clients[member].wait('EVENT ' + member + ' ').split()
                for member in members
            ]
            if (len({event[2] for event in deliveries}) != 1
                    or {event[3] for event in deliveries} != {participants[name]}):
                raise RuntimeError('Relay did not preserve a common event and sender: ' + str(deliveries))

        for name in ['alice', 'bob', 'arbiter', 'outsider']:
            connect(name)
        waiting = state('alice', 'spawn 0 111\nstep 10\nstate')
        if waiting[2] != '0' or any(
            line.startswith(('START ', 'SENT ')) for line in clients['alice'].lines
        ):
            raise RuntimeError('Alice acted before the game started: ' + str(clients['alice'].lines))
        connect('carol')
        participants = {}
        for name in members:
            participants[name] = server.wait('JOIN ' + name + ' ').split()[2]
            if clients[name].wait('START ' + name + ' ').split()[2] != '0':
                raise RuntimeError('Unexpected start tick')

        for name in members:
            initial = state(name)
            if initial[2] != '0' or initial[4:] != ['0', '0', '0', '0']:
                raise RuntimeError(initial)
        for name, count in [('alice', 10), ('bob', 25), ('carol', 40), ('arbiter', 60)]:
            state(name, 'step ' + str(count))
        submit('alice', 'spawn 0 111')
        submit('carol', 'spawn 8 333')
        submit('alice', 'wall 0 7')
        outside = state('outsider', 'wall 0 0\nstep 1\nstate')
        if outside[2] != '0':
            raise RuntimeError('Outsider started a simulation: ' + str(outside))

        # Arbiter is authenticated and receives the shared scenario, but cannot emit.
        clients['arbiter'].send('wall 0 0')
        line = clients['arbiter'].wait('RESULT arbiter ')
        if int(line.split()[4]) != 1:
            raise RuntimeError('Arbiter emission was not rejected: ' + line)

        # Alice reaches tick 70 before Bob submits his creation at his current tick.
        before = state('alice', 'step 60')
        if before[2] != '70' or before[4:] != ['7', '32', '0', '32']:
            raise RuntimeError(before)
        submit('bob', 'spawn 25 18364758544493064720')
        after = state('alice')
        if after[2] != '70' or after[4:] != ['7', '32', '32', '32'] or before[3] == after[3]:
            raise RuntimeError(after)
        for name, count in [('bob', 45), ('carol', 30), ('arbiter', 10)]:
            peer = state(name, 'step ' + str(count))
            if peer[2:] != after[2:]:
                raise RuntimeError('Replay diverged: ' + str([after, peer]))

        submit('bob', 'toggle 5 2')
        submit('carol', 'toggle 5 3')
        states = [state(name, 'step 30') for name in members]
        if not all(world[2] == '100' and world[4:] == ['1', '32', '32', '32'] for world in states):
            raise RuntimeError(states)
        if len({world[3] for world in states}) != 1:
            raise RuntimeError('State checksums diverged: ' + str(states))

        # Reproduces the one-tick skew that made F8 fail after the history filled.
        for name in members:
            state(name, 'step ' + ('999' if name == 'alice' else '1000'))
        submit('alice', 'rewind-walls')
        rewound = [state(name, 'step 1' if name == 'alice' else 'state') for name in members]
        if not all(
            world[2:] == rewound[0][2:] and world[2] == '1100' and world[4] == '0'
            for world in rewound
        ):
            raise RuntimeError('Deep rewind did not converge: ' + str(rewound))

        for name in clients:
            clients[name].finish()
        if any(line.startswith(('START ', 'SENT ', 'EVENT ')) for line in clients['outsider'].lines):
            raise RuntimeError('Outside member joined the game')
        for name in members:
            if sum(line.startswith('EVENT ') for line in clients[name].lines) != 7:
                raise RuntimeError('Duplicate/missing scenario event')
        server.finish(server=True)
        print(
            'PASS: separate server, three players and arbiter agree after late birth and wall edits; '
            'outsider excluded'
        )
        print('STATE tick=70 checksum=' + after[3] + ' green=0->32 at Alice')
        print('STATE tick=100 checksum=' + states[0][3] + ' both wall toggles applied')
        print(
            'STATE tick=1100 checksum=' + rewound[0][3]
            + ' deep rewind after a one-tick skew (four copies)'
        )
    finally:
        for process in reversed(processes):
            if process.process.poll() is None:
                process.process.kill()
                process.process.wait(timeout=5)
