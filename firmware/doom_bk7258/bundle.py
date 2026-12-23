"""Collect verified private artifacts only, without raw dumps or board identifiers."""
from pathlib import Path
import hashlib,shutil,sys,zipfile
base=Path(__file__).resolve().parent
work=Path(sys.argv[1]).resolve()
candidate='--candidate' in sys.argv[2:]
version='R3.3-candidate' if candidate else 'R3.3'
out=base/'release'/version
out.mkdir(exist_ok=True,parents=True)
hashof=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
products={'game-ap.bin':('game33',0x165000,0x286000),'assets.bin':('assets',0x400000,0x640000),
          'tables.bin':('tables',0x640000,0x7fa000)}
lines=[]
for f,(label,addr,limit) in products.items():
    p=work/f
    payload=p.read_bytes()
    assert len(payload)+addr<=limit
    if candidate and f=='game-ap.bin':
        assert payload==(work/'build/package/all-app.bin').read_bytes()[addr:]
        lines.append('AP candidate only. Host tests passed. No device readback for this AP.')
    else:
        verified=max(work.glob(label+'-verify_*.bin'),key=lambda p:p.stat().st_mtime).read_bytes()
        assert verified[:len(payload)]==payload
    shutil.copyfile(p,out/f)
    lines.append(f'0x{addr:06x}   {len(payload):8d}   {hashof(p)}   {f}')
(out/'manifest.txt').write_text('\n'.join(lines)+'\n')
target=out/f'RoboMon-BK7258-PicoCalc-DOOM-{version}.zip'
with zipfile.ZipFile(target,'w',compression=zipfile.ZIP_DEFLATED) as z:
    for f in [*products,'manifest.txt']:
        z.write(out/f,'flash/'+f)
    z.write(base/'README.md','README.md')
    for p in base.iterdir():
        if p.suffix in ('.c','.h','.py','.md'):z.write(p,'firmware/doom_bk7258/'+p.name)
    hw=base.parent/'picocalc_bk7258'
    for p in [hw/'prepare.py',hw/'build_windows.py',*list((hw/'ap').glob('*.*'))]:
        z.write(p,'firmware/'+str(p.relative_to(base.parent)).replace('\\','/'))
    for file in ['PureDOOM.h','LICENSE','README.md']:
        z.write(work/'engine'/file,'engine/'+file)
    host=(work/'test-r3.log').read_text(encoding='utf8').splitlines()
    assert any('PASS DEMO1 twice + E1M1 input' in s for s in host)
    assert 'PASS 9 music tracks, pistol and mute' in host
    assert 'PASS J9 110250 source samples to 480000 frames + mute' in host
    z.writestr('test/host.txt','\n'.join(s for s in host if s.startswith(('PASS','MUS ')))+'\n')
    logs=['play2','movement2','boot32','play32','keys32']
    if not candidate:
        from checklogs import check
        z.writestr('test/summary.txt',check(work))
        logs+=['boot33','play33','check33']
    for name in logs:
        f=work/(name+'.log')
        clean='\n'.join(t[t.index('PicoCalc:I('):] for t in f.read_text(encoding='utf8').splitlines() if 'PicoCalc:I(' in t)
        z.writestr('test/'+name+'.txt',clean+'\n')
with zipfile.ZipFile(target) as z:
    assert z.testzip() is None
print(target,hashof(target))
