#!/bin/bash

rm -f /tmp/dbg_ok.log /tmp/dbg_nmi.log /tmp/dbg_unmi.log && \
./emulator/build/alestelx --headless --ms 14000 -a output/LXDOS.DSK \
  --dbg-log /tmp/dbg_ok.log \
  --type "9500:NMITEST|" \
  --shot /tmp/final_test.ppm \
  output/LX.ROM && ./tools/screen-to-text-1pbb.py && \
echo "=== /tmp/dbg_ok.log ===" && cat /tmp/dbg_ok.log && \
./emulator/build/alestelx --headless --ms 14000 -a output/LXDOS.DSK \
  --dbg-log /tmp/dbg_nmi.log \
  --type "9500:NMITEST --NMI|" \
  --shot /tmp/final_test.ppm \
  output/LX.ROM && echo "=== NMI SCREEN (SUPERVISOR) ===" && ./tools/screen-to-text-1pbb.py && \
echo "=== /tmp/dbg_nmi.log ===" && cat /tmp/dbg_nmi.log