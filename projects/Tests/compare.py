"""Compare browser archives with the native renderer, including dry tracks and sends."""
from pathlib import Path
import hashlib
import json
import os
import subprocess
import tempfile
import zipfile

build = Path('build')
for name, fixture, audio in [('control35','control35','wet'), ('control36','control36','wet'),
                             ('web35','test35-PUYA','wet'), ('web36','test36-PUYA','wet'),
                             ('webDry','disabled','dry'), ('webData','test35-PUYA','data')]:
    with tempfile.TemporaryDirectory(dir=build) as tmp, zipfile.ZipFile(build/(name+'.zip')) as web:
        assert web.testzip() is None
        source = Path(tmp)/'backup.bin'
        data = (build/(fixture+'.bin')).read_bytes()
        source.write_bytes(data)
        source.with_suffix('.json').write_text(json.dumps({'sha256':hashlib.sha256(data).hexdigest()}))
        dest = Path(tmp)/'export'
        subprocess.run([build/'Runner', source, dest], check=True, env=dict(os.environ,TEST_AUDIO=audio))
        root, = dest.iterdir()
        assert json.loads(web.read('Library.json')) == json.loads((root/'Library.json').read_bytes())
        if name.startswith('control'):
            assert not any(p.startswith('Backup/') for p in web.namelist())
        else:
            assert web.read(next(p for p in web.namelist() if p.endswith('.bin'))) == data
        expected = {str(p.relative_to(root)) for p in root.rglob('*') if p.is_file()
                    and p.parent.name != 'Backup' and not (name=='webData' and p.relative_to(root).parts[0].startswith('00 '))}
        assert expected == {p for p in web.namelist() if not p.startswith('Backup/')}
        for path in expected:
            local = (root/path).read_bytes()
            browser = web.read(path)
            if path.endswith('.json'):
                assert json.loads(browser) == json.loads(local), path
            else:
                assert browser == local, path
        print(name,'OK',len(expected),'files')

for n in [35,36]:
    with zipfile.ZipFile(build/f'usb{n}.zip') as usb, zipfile.ZipFile(build/f'web{n}.zip') as full:
        assert set(usb.namelist()) == {p for p in full.namelist() if not p.startswith('Backup/')}
        for path in usb.namelist():
            assert usb.read(path) == full.read(path), path
        print('USB',n,'matches full backup export without a recovery image')
