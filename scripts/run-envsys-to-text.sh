#!/bin/bash

./emulator/build/alestelx --headless --ms 16500 -a output/LXDOS.DSK \
  --type "9500:ENVSYS|" \
  --shot /tmp/final_test.ppm \
  output/LX.ROM && ./tools/screen-to-text-1pbb.py
