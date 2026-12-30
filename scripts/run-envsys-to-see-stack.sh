#!/bin/bash

./emulator/build/alestelx --headless --ms 11000 -a output/LXDOS.DSK \
  --type "9500:ENVSYS|" --break 0x0020 --cmd "10800:r" --cmd "10800:bt" output/LX.ROM
