#!/bin/bash
set -euo pipefail
cd ios/Portable
cc -Wall -Werror -O2 stream_test.c -o /tmp/kp-stream
/tmp/kp-stream
cc -Wall -Werror geometry_test.c -o /tmp/kp-layout -lm
/tmp/kp-layout
cc -Wall -O2 test.c -o /tmp/kptest -lavformat -lavcodec -lavutil -lm
ffmpeg -v error -f lavfi -i testsrc2=size=200x120:rate=12 -f lavfi -i anullsrc -t 12 -c:v libx264 -g 12 -c:a aac -movflags faststart -y /tmp/kp.mp4
ffmpeg -v error -i /tmp/kp.mp4 -c copy -y /tmp/kp.mkv
/tmp/kptest /tmp/kp.mp4 /tmp/kp.mkv
cc -O2 -Wall playback_test.c -o /tmp/kp-play -lmpv -lm
printf '1\n00:00:00,000 --> 00:00:11,000\nKPlayer字幕\n\n' >/tmp/kp.srt
printf 'WEBVTT\n\n00:00:00.000 --> 00:00:11.000\nKPlayer字幕\n\n' >/tmp/kp.vtt
ffmpeg -loglevel error -i /tmp/kp.srt -y /tmp/kp.ass
cat >/tmp/kp.ssa <<'SUB'
[Script Info]
ScriptType: v4.00
[Events]
Format: Marked, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text
Dialogue: Marked=0,0:00:00.00,0:00:11.00,Default,,0,0,0,,KPlayer字幕
SUB
for film in /tmp/kp.mkv /tmp/kp.mp4; do
    for ext in srt ass ssa vtt; do
        timeout 35 /tmp/kp-play "$film" "/tmp/kp.$ext" KPlayer字幕
    done
done
