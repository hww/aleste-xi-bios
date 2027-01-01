./emulator/build/alestelx --headless --ms 16000 -a output/LXDOS.DSK \
  --type "9500:SCHDTST|" \
  --shot /tmp/final_test.ppm \
  output/LX.ROM && ./tools/screen-to-text-1pbb.py
