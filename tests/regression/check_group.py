#!/usr/bin/env python3
"""Build real relay/transport/authentication sources, without graphics."""

from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import os
import shlex
import subprocess
import tempfile
import sys

sys.dont_write_bytecode = True
root = Path(__file__).resolve().parents[2]
cxx = os.environ.get('CXX', 'g++')
flags = [
    '-std=gnu++23',
    '-O1',
    '-g',
    '-Wall',
    '-Wextra',
    '-D_GLIBCXX_ASSERTIONS',
    '-DBUNNY_ALLOCATOR_DEACTIVATED',
    '-I' + str(root / 'tests/regression/network_private'),
    '-I' + str(root / 'include'),
    '-I' + str(root / 'misc/programs/toys/flashback/include'),
]
flags += shlex.split(os.environ.get('CXXFLAGS', ''))
if os.environ.get('SANITIZE') == '1':
    flags += [
        '-fsanitize=address,undefined',
        '-fno-omit-frame-pointer',
        '-fno-pie',
        '-no-pie',
    ]
sources = [
    p
    for folder in ['descriptor', 'network', 'peer']
    for p in sorted((root / 'src/network' / folder).glob('*.cpp'))
    if p.name != 'Dump.cpp'
]
sources += [
    root / 'src/network' / name
    for name in ['group.cpp', 'handle_standard_command.cpp', 'cipher_standard_command.cpp']
]
sources += [
    root / 'misc/programs/toys/flashback/src' / name
    for name in ['scenario.cpp', 'loop.cpp']
]
sources += [root / 'src/hash' / name for name in ['hash.cpp', 'wide_hash.cpp']]
sources += [
    root / 'src/security' / name
    for name in [
        'cipher_data.cpp', 'uncipher_data.cpp', 'globals.cpp', 'xor.cpp',
        'caesar.cpp', 'shaker.cpp', 'switch.cpp', 'bytbit.cpp',
        'bitshake.cpp', 'bitrotate.cpp',
    ]
]


def run(command):
    r = subprocess.run(command, text=True, capture_output=True)
    if r.returncode:
        raise RuntimeError(' '.join(command) + '\n' + r.stdout + r.stderr)
    return r.stdout


with tempfile.TemporaryDirectory(prefix='lapin-group-check-') as temp:
    build = Path(temp)

    def compile_one(source):
        obj = build / (source.relative_to(root).as_posix().replace('/', '_') + '.o')
        run([cxx, *flags, '-c', str(source), '-o', str(obj)])
        return str(obj)

    with ThreadPoolExecutor(max_workers=int(os.environ.get('JOBS', '4'))) as pool:
        objects = list(pool.map(compile_one, sources))

    binary = build / 'group_regression'
    run([
        cxx, *flags, str(root / 'tests/regression/group_regression.cpp'),
        *objects, '-o', str(binary),
    ])
    print(run([str(binary)]), end='', flush=True)

    # Also compile the GUI entry point, even on a host without graphical libraries.
    run([
        cxx, *flags, '-fsyntax-only',
        str(root / 'misc/programs/toys/flashback/src/network_main.cpp'),
    ])

    # Run the same program through its public C API in several OS processes.
    wrappers = [
        root / 'src/network' / name
        for name in [
            'globals.cpp', 'open.cpp', 'write.cpp', 'poll.cpp', 'read.cpp',
            'inbox.cpp', 'outbox.cpp', 'close.cpp', 'infocmp.cpp',
        ]
    ]
    wrappers += [root / 'src/asynclock/get_time.cpp', root / 'tests/regression/headless_clock.cpp']
    with ThreadPoolExecutor(max_workers=int(os.environ.get('JOBS', '4'))) as pool:
        api_objects = list(pool.map(compile_one, wrappers))

    demo = build / 'flashback-network-headless'
    run([
        cxx, *flags, '-DFLASHBACK_HEADLESS_ONLY',
        str(root / 'misc/programs/toys/flashback/src/network_main.cpp'),
        *objects, *api_objects, '-o', str(demo),
    ])
    from check_group_processes import check

    check(demo)
