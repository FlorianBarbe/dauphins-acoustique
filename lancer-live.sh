#!/usr/bin/env bash
cd "$(dirname "$0")" || exit 1
exec ./build/dauphins-live --source pc=plughw:1,6@48000 --duration 60 --live \
  --live-width 1200 --live-height 300 --window-seconds 5 \
  --max-hz 12000 --fft 2048 --hop 256 \
  --detect-clicks --click-low-hz 5000 --click-high-hz 20000