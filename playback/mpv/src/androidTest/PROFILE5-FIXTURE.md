# Dolby Vision colour fixture

`assets/profile5.mp4` contains eight seconds of a synthetic 64 × 64 solid
patch (10-bit sample values 450, 640, 550). The MP4 carries a Profile 5
configuration record and each HEVC frame carries the same RPU. Applying the
RPU gives a red-dominant patch. Reading the base layer as ordinary full-range
YUV gives a blue-dominant patch. The device test checks the displayed pixels
on both the initial Surface and its replacement.

`src/test/resources/profile5-uhd-loop.mp4` uses the same RPU with a moving 3840 × 2160
Main 10 HEVC pattern at 24 fps and B-frames. The fixture generator adds a 48 kHz AAC tone. The centre
patch varies in brightness so PixelCopy can distinguish a moving picture
from a repeated frame. The 18-second clip repeats a three-second test pattern.

The encoded image was generated with FFmpeg and x265. The RPU bytes come from
[dovi_tool's metadata fixture](https://github.com/quietvoid/dovi_tool/blob/41dae646193c12de152333ff5dbc33579cb9ef4a/assets/av1-rpu/p5-01-ref.bin).

MIT License

Copyright (c) 2026 quietvoid

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
