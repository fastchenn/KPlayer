#!/bin/bash
set -euo pipefail
cd ios/Portable
cc -Wall -O2 test.c -o /tmp/kptest -lavformat -lavcodec -lavutil -lm
ffmpeg -v error -f lavfi -i testsrc2=size=200x120:rate=12 -f lavfi -i anullsrc -t 12 -c:v libx264 -g 12 -c:a aac -movflags faststart -y /tmp/kp.mp4
ffmpeg -v error -i /tmp/kp.mp4 -c copy -y /tmp/kp.mkv
/tmp/kptest /tmp/kp.mp4 /tmp/kp.mkv
