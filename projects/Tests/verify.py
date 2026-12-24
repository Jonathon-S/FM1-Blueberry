"""Exercise the archive pipeline with emulator saves, no device access."""
from pathlib import Path
import os, hashlib, json, subprocess, tempfile, wave, zlib

build = Path('build')
def digest(data):
    return hashlib.sha256(data).hexdigest()

def archive(data, dest, *, mock=False, pair=True, error=None, audio="wet"):
    dest.mkdir()
    src = dest/'FM-1.bin'
    src.write_bytes(data)
    if mock:
        # Use the actual sidecar written by the standalone Rust reader.
        folder = Path(os.environ['BLUEBERRY_TEST_ARCHIVE'])/dest.name.split('-')[-1]
        binfile, = folder.glob('*.bin')
        assert binfile.read_bytes()==data
        src.with_suffix('.json').write_bytes(binfile.with_suffix('.json').read_bytes())
    elif pair:
        src.with_suffix('.json').write_text(json.dumps({'sha256':digest(data) if pair is True else pair}))
    result = subprocess.run([build/'Runner',src,dest/'sessions',*([mock] if mock else [])],
                            capture_output=True, text=True,env=dict(os.environ,TEST_AUDIO=audio))
    assert src.read_bytes() == data
    if error:
        assert result.returncode == 1 and error in result.stderr, result.stderr
    else:
        assert result.returncode == 0, result.stderr
    session, = (dest/'sessions').iterdir()
    if (session/'Library.json').exists():
        assert (session/'Backup/FM-1.bin').read_bytes() == data
        assert (session/'Backup/SHA256.txt').read_text().split()[0] == digest(data)
        assert (session/'Backup/FM-1.json').is_file() == bool(pair)
    return session

def validate(session, data, version, multi):
    lib = json.loads((session/'Library.json').read_text())
    assert lib['format']==version and lib['directoryOK'] and lib['failed']==0
    slots = [0] if multi else [0,1]
    assert [p['slot'] for p in lib['projects']] == slots
    for slot in slots:
        directory, = session.glob(f'{slot:02}  *')
        manifest = json.loads((directory/'Project.json').read_text())
        raw, = directory.glob('*.blueberry')
        payload = raw.read_bytes()
        assert payload in data and digest(payload)==manifest['sha256']
        assert zlib.crc32(payload)==manifest['project']['crc']
        assert manifest['project']['bars']==(2 if multi else 1)
        files = manifest['audio']
        sections = manifest['project']['sections']
        assert len(sections)==11 and len(list((directory/'Sections').iterdir()))==(2 if multi else 1)
        assert sum(s['events'] for s in sections)==manifest['project']['events']
        tracks = [f for f in files if not f['name'].startswith('Sections/')]
        assert len(tracks)==(9 if multi else 2)
        assert len(files)==len(tracks)*(3 if multi else 2)
        assert all(t['peak']>0 for t in files)
        for item in files:
            with wave.open(str(directory/item['name']),'rb') as wav:
                assert wav.getparams()[:3]==(2,2,44100)
                assert item['frames']==wav.getnframes()
                if item in tracks: assert item['frames']==(387672 if multi else 382200)
        if multi:
            assert len({digest((directory/t['name']).read_bytes()) for t in tracks})==9
            for section in sections[:2]:
                stems = directory/'Sections'/('Section '+section['section'])/'Stems'
                for i, (kind,preset) in enumerate(zip(section['instruments'],section['tracks']),1):
                    assert (stems/f'{i:02} - {kind} - {preset}.wav').exists()
            assert sections[0]['tracks']!=sections[1]['tracks']
        else:
            assert tracks[1]['name']==f"Stems/01 - {sections[0]['instruments'][0]} - {sections[0]['tracks'][0]}.wav"
            assert (directory/tracks[0]['name']).read_bytes()==(directory/tracks[1]['name']).read_bytes()
            assert (directory/'Sections/Section A'/tracks[1]['name']).read_bytes()==(directory/tracks[1]['name']).read_bytes()
    return directory

with tempfile.TemporaryDirectory(dir=build) as tmp:
    root = Path(tmp)
    for fixture, version in [('test35-PUYA',35),('test35-UCUN',35),('test36-PUYA',36),('jump8',36)]:
        data = (build/(fixture+'.bin')).read_bytes()
        session = archive(data,root/fixture,mock={'test35-PUYA':'mock','test35-UCUN':'booted'}.get(fixture))
        last = validate(session,data,version,fixture=='jump8')
        print(fixture,'OK',flush=True)
        if fixture=='test35-PUYA':
            baseline = data
            named = next(last.glob('*.blueberry')).read_bytes()
            dry = root/'dry.wav'
            subprocess.run([build/'Dry', 'audio', session/'Backup/FM-1.bin','1',dry,'1','6'],check=True)
            wet = next((last/'Stems').glob('01*.wav')).read_bytes()
            assert len(wet)==dry.stat().st_size and wet!=dry.read_bytes(), 'Expected audible sends'
    archive(b'wrong size',root/'short',error='full 1 MB')
    archive(baseline,root/'sha',pair='bad',error='checksum mismatch')
    blank=archive(bytes([255])*(1<<20),root/'empty',error='No readable')
    assert (blank/'Backup/FM-1.bin').is_file()
    for label,offset in [('named',baseline.index(named)),('working',0xc2100)]:
        broken = bytearray(baseline)
        broken[offset+8] ^= 1
        result=archive(broken,root/label,error='failed verification')
        assert len(list(result.glob('*/*.blueberry')))==1 and (result/'Review.txt').is_file()
    archive(baseline,root/'single',pair=False,error='No matching backup JSON')
    print('Wet stem, checksum, bad saves, partial recovery, missing sidecar OK')

    hidden = (build/'disabled.bin').read_bytes()
    def section(mode):
        folder = archive(hidden,root/('hidden-'+mode),audio=mode)/'00  Working song'
        assert not (folder/'Stems').exists()
        result=folder/'Sections/Section A (disabled)'
        manifest=json.loads((folder/'Project.json').read_text())
        assert manifest['project']['sections'][0]['mutedTracks']==[1]
        assert len({item['frames'] for item in manifest['audio'] if 'Section A' in item['name']})==1
        with wave.open(str(result/'Stereo mix.wav'),'rb') as mix:
            assert not any(mix.readframes(mix.getnframes()))
        return result
    wet, dry, solo = (section(mode) for mode in ['wet','dry','reverb'])
    name,=(wet/'Stems').glob('01 - *.wav')
    name=name.relative_to(wet)
    assert (wet/name).read_bytes()!=(dry/name).read_bytes()
    assert not (solo/'Stems').exists() and not (wet/'Send FX').exists()
    assert [p.name for p in (solo/'Send FX').iterdir()]==['Reverb.wav']
    assert (solo/'Send FX/Reverb.wav').read_bytes()==(dry/'Send FX/Reverb.wav').read_bytes()
    returns=[(dry/'Send FX'/(effect+'.wav')).read_bytes() for effect in ['Chorus','Delay','Reverb']]
    assert len(set(returns))==3 and all(any(x[44:]) for x in returns)
    assert len({(r/'Stereo mix.wav').read_bytes() for r in [wet,dry,solo]})==1
    print('Disabled section, muted mix, sparse track names, dry/wet and isolated sends OK')

    for mode, item in [('data', None), ('sends', Path('Send FX/Reverb.wav')), ('stems', name)]:
        session = archive(hidden,root/('only-'+mode),audio=mode)
        folder = session/'00  Working song'
        manifest = json.loads((folder/'Project.json').read_text())
        assert manifest['options']['stereo'] is False and manifest['tailSeconds'] == 6
        assert list(folder.glob('*.blueberry')) and not list(session.rglob('Stereo mix.wav'))
        if item:
            rendered = folder/'Sections/Section A (disabled)'/item
            assert rendered.read_bytes() == (dry/item).read_bytes()
            assert all(path.name == item.name for path in folder.rglob('*.wav'))
        else:
            assert not manifest['audio'] and not list(session.rglob('*.wav'))
    print('Project-only, isolated returns and dry stems without stereo mix OK')
