import plistlib
import struct
import zipfile
from pathlib import Path

app = Path("Payload/KPlayer.app")
info = plistlib.loads(Path("../Info.plist").read_bytes())
info.update(CFBundleSupportedPlatforms=["iPhoneOS"], DTPlatformName="iphoneos",
            DTSDKName="iphoneos16.5", CFBundleShortVersionString="0.3.0", CFBundleVersion="4")
(app / "Info.plist").write_bytes(plistlib.dumps(info))
binary = (app / info["CFBundleExecutable"]).read_bytes()
magic, cpu, subtype, kind, count, size = struct.unpack_from("<6I", binary)
assert (magic, cpu, kind) == (0xfeedfacf, 0x100000c, 2)
pos = 32
commands = []
for _ in range(count):
    cmd, length = struct.unpack_from("<2I", binary, pos)
    assert length >= 8 and pos + length <= len(binary)
    commands.append(cmd)
    if cmd == 0x32:
        assert struct.unpack_from("<3I", binary, pos + 8) == (2, 0x100000, 0x100500)
    if cmd == 0xc:
        dylib = binary[pos+24:pos+length].split(b"\0")[0].decode()
        print(dylib)
        assert dylib.startswith(("/usr/lib/", "/System/Library/Frameworks/"))
    pos += length
assert pos == 32 + size and 0x32 in commands and 0x80000028 in commands and 0x1d not in commands
assert (app / "Icon60@3x.png").exists()
ipa = "KPlayer-iOS-0.3.0-preview.ipa"
with zipfile.ZipFile(ipa, "w", zipfile.ZIP_DEFLATED) as z:
    for p in sorted(app.iterdir()):
        z.write(p)
with zipfile.ZipFile(ipa) as z:
    assert z.testzip() is None
    assert (z.getinfo("Payload/KPlayer.app/KPlayer").external_attr >> 16) & 0o111
    assert "Payload/KPlayer.app/Info.plist" in z.namelist()
    assert not any("_CodeSignature" in n or "mobileprovision" in n for n in z.namelist())
print("PASS: executable arm64, iOS 16.0, device SDK 16.5, unsigned, IPA layout and CRC")
