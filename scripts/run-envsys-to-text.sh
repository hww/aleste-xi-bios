#!/bin/bash

./emulator/build/alestelx --headless --ms 25000 -a output/LXDOS.DSK \
  --type "9500:ENVSYS|" \
  --cmd "24500:r" \
  --shot /tmp/envsys_ok.ppm \
  output/LX.ROM && ./tools/screen-to-text-1pbb.py /tmp/envsys_ok.ppm
