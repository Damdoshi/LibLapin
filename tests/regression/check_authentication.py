#!/usr/bin/env python3
"""Exercise the real authentication/cipher sources without graphical dependencies."""

from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import os
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
cxx = os.environ.get('CXX', 'g++')
flags = [
    '-std=gnu++23',
    '-O1',
    '-g',
    '-Wall',
    '-Wextra',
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
sources = [
    'src/network/handle_standard_command.cpp',
    'src/network/cipher_standard_command.cpp',
    'src/hash/hash.cpp',
    'src/hash/wide_hash.cpp',
    'src/security/cipher_data.cpp',
    'src/security/uncipher_data.cpp',
    'src/security/globals.cpp',
    'src/security/xor.cpp',
    'src/security/caesar.cpp',
    'src/security/shaker.cpp',
    'src/security/switch.cpp',
    'src/security/bytbit.cpp',
    'src/security/bitshake.cpp',
    'src/security/bitrotate.cpp',
]


def run(command):
    r = subprocess.run(command, text=True, capture_output=True)
    if r.returncode:
        raise RuntimeError(' '.join(command) + '\n' + r.stdout + r.stderr)
    return r.stdout


with tempfile.TemporaryDirectory(prefix='lapin-auth-check-') as temp:
    build = Path(temp)

    def compile_one(name):
        obj = build / (name.replace('/', '_') + '.o')
        run([cxx, *flags, '-c', str(root / name), '-o', str(obj)])
        return str(obj)

    with ThreadPoolExecutor(max_workers=int(os.environ.get('JOBS', '4'))) as pool:
        objects = list(pool.map(compile_one, sources))

    binary = build / 'authentication_regression'
    run([
        cxx, *flags, str(root / 'tests/regression/authentication_regression.cpp'),
        *objects, '-o', str(binary),
    ])
    print(run([str(binary)]), end='')

    for name in ['challenge.c', 'challenge_refusal.c', 'standard_command_ciphering.c']:
        run([
            os.environ.get('CC', 'gcc'), '-std=gnu11', '-I' + str(root / 'include'),
            '-fsyntax-only', str(root / 'tests/src' / name),
        ])
    print('PASS: C authentication examples compile')
