#!/bin/sh
set -eu
cd "$(dirname "$0")"
find ../../../../src/network -name '*-dbg.o' -delete
make -j4 -C ../../../.. -W src/events/network_event.cpp debug
exec make -j4 re
