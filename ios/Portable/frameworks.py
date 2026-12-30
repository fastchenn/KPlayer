"""Extract only the pinned static iOS device slices from MPVKit 1.1.1."""
import concurrent.futures
import hashlib
from pathlib import Path

import subprocess
import zipfile

root = Path('ios/build/native')
root.mkdir(parents=True, exist_ok=True)
def extract(line):
    name, url, sha = line.split()
    archive = root / (name + '.zip')
    if not archive.exists():
        subprocess.run(['curl','--retry','4','-fsSL','--proto','=https',url,'-o',archive],check=True)
    with archive.open('rb') as f:
        if hashlib.file_digest(f,'sha256').hexdigest() != sha:
            raise ValueError(name)
    out = root / (name + '.a')
    with zipfile.ZipFile(archive) as z:
        matches = [i for i in z.namelist() if '/ios-arm64/' in i and (i.endswith('/'+name+'.framework/'+name) or i.endswith('.a'))]
        if len(matches)!=1:
            raise ValueError((name,[i for i in z.namelist() if 'ios-arm' in i][:10]))
        prefix = matches[0].rsplit('/',1)[0]+'/Headers/'
        with out.open('wb') as f:
            f.write(z.read(matches[0]))
        for p in z.namelist():
            if p.startswith(prefix) and p.endswith('.h'):
                path=root/'include'/name.lower()/p[len(prefix):]
                assert path.resolve().is_relative_to(root.resolve())
                path.parent.mkdir(parents=True,exist_ok=True)
                path.write_bytes(z.read(p))
    print(subprocess.check_output(['file',out],text=True).strip(),flush=True)
    return str(out)
with concurrent.futures.ThreadPoolExecutor(max_workers=5) as pool:
    parts = list(pool.map(extract,Path('ios/Portable/frameworks.lock').read_text().splitlines()))
print([str(p) for p in (root/"include").rglob("avformat.h")])
for header in (root/'include').rglob('stream_cb.h'):
    print('stream API:',header)
(root/'link.rsp').write_text('\n'.join(parts)+'\n')

