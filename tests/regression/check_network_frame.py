#!/usr/bin/env python3
"""Build the network in isolation, then run semantic regression checks.
No graphical dependencies, installation, or privilege required.
Set SANITIZE=1 for ASan+UBSan, JOBS to change compiler concurrency.
"""

from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import os
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
compiler = os.environ.get('CXX', 'g++')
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
]
flags += shlex.split(os.environ.get('CXXFLAGS', ''))
if os.environ.get('SANITIZE') == '1':
    flags += [
        '-fsanitize=address,undefined',
        '-fno-omit-frame-pointer',
        '-fno-pie',
        '-no-pie',
    ]


def run(args):
    result = subprocess.run(args, capture_output=True, text=True)
    if result.returncode:
        raise RuntimeError(' '.join(args) + '\n' + result.stdout + result.stderr)
    return result.stdout


with tempfile.TemporaryDirectory(prefix='lapin-regression-') as temp:
    build = Path(temp)
    sources = [
        p
        for folder in ['descriptor', 'network', 'peer']
        for p in sorted((root / 'src/network' / folder).glob('*.cpp'))
        if p.name != 'Dump.cpp'
    ]
    sources += [
        root / 'src/network' / name
        for name in [
            'globals.cpp', 'write.cpp', 'open.cpp', 'poll.cpp', 'read.cpp',
            'close.cpp', 'inbox.cpp', 'outbox.cpp',
        ]
    ]

    def compile_one(source):
        obj = build / (source.relative_to(root).as_posix().replace('/', '_') + '.o')
        run([compiler, *flags, '-c', str(source), '-o', str(obj)])
        return obj

    with ThreadPoolExecutor(max_workers=int(os.environ.get('JOBS', '4'))) as pool:
        objects = list(pool.map(compile_one, sources))

    for test in ['network_regression', 'frame_regression']:
        binary = build / test
        extra = (
            [str(p) for p in objects] if test.startswith('network') else [
                str(root / 'misc/programs/toys/flashback/src/loop.cpp'),
                '-I' + str(root / 'misc/programs/toys/flashback/include'),
            ]
        )
        run([
            compiler, *flags, str(root / 'tests/regression' / f'{test}.cpp'),
            *extra, '-o', str(binary),
        ])
        print(run([str(binary)]), end='', flush=True)

    # Compile the remaining changed diagnostics against the same original headers.
    for folder in ['descriptor', 'network', 'peer']:
        run([
            compiler, *flags, '-fsyntax-only',
            str(root / 'src/network' / folder / 'Dump.cpp'),
        ])
    for name in ['display.cpp', 'key.cpp', 'main.cpp']:
        run([
            compiler, *flags, '-I' + str(root / 'misc/programs/toys/flashback/include'),
            '-fsyntax-only', str(root / 'misc/programs/toys/flashback/src' / name),
        ])
    print('PASS: network diagnostics and flashback sources compile')
