#!/bin/sh
set -eu
cd "$(dirname "$0")"
exec make -j4 re
