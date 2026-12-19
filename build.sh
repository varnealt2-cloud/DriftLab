#!/bin/sh
set -eu
cd "$(dirname "$0")"
zig cc -target x86_64-windows-gnu -O2 -std=c11 -Wall -Wextra -fno-builtin -fno-math-errno -c src/app.c -o DriftLab.obj
zig cc -target x86_64-windows-gnu -nostdlib -Wl,--subsystem,windows -Wl,--entry,entry -s DriftLab.obj -lkernel32 -luser32 -lgdi32 -lhid -lsetupapi -lcomdlg32 -lcfgmgr32 -lshell32 -ladvapi32 -o DriftLab.exe
rm -f DriftLab.obj
