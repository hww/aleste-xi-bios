#!/bin/bash

./emulator/build/alestelx --headless --ms 35000 -a output/LXDOS.DSK \
  --type "9500:ENVSYS|" --type "28000:SCHDTST|" --type "32000:VER|" \
  --shot /tmp/final_test.ppm output/LX.ROM && \
./tools/scripts/screen-to-text-1pbb.py 
