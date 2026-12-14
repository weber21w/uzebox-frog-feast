"""Check the published title's video and replay state without controller input."""
import hashlib,io,json,os,socket,subprocess,sys,time
from pathlib import Path
from PIL import Image
from emulator_api import Api
root=Path(__file__).resolve().parents[1]
out=root/'build/idle-title';out.mkdir(exist_ok=True)
sym=json.loads((root/'build/published-symbols.json').read_text())
rom=root/'build/relocation-backup/mistaken-radio-copy/default/FRGFEAST.uze'
assert hashlib.sha256(rom.read_bytes()).hexdigest()=='5a52c270ef566e4a327300771f0ab41a0bb42a5b53d268f080e89b2516aabe74'
with socket.socket() as s:s.bind(('127.0.0.1',0));port=s.getsockname()[1]
(out/'config.cfg').write_text(f'ApiServer=1\nApiServerPort={port}\nSystemMessages=0\nAudioMasterVolume=0\nFrameRateLimiter=0\n')
log=(out/'emulator.log').open('w')
p=subprocess.Popen([sys.argv[1],str(rom)],cwd=out,stdout=log,stderr=log,env={**os.environ,'SDL_VIDEODRIVER':'dummy','SDL_AUDIODRIVER':'dummy','SDL_RENDER_DRIVER':'software'})
a=None
try:
    for _ in range(150):
        try:a=Api(port,False);break
        except OSError:time.sleep(.1)
    assert a
    a.command('LOAD_ROM WAIT '+str(rom))
    title=sym['frog_title_ready']//2;a.command(f'BREAK SET {title}')
    for _ in range(30):
        a.frames(60)
        if a.command('READ_REGS')['pc']==title:break
    else:raise AssertionError('No title')
    a.command('BREAK CLEAR ALL');a.command('STEP_INTO');a.wait();a.frames(70)
    a.command(f'BREAK SET {sym["FrogRestore"]//2}')
    hashes=set();lines=set();replay=set()
    for i in range(180):
        a.frames(1)
        assert a.command('READ_REGS')['pc']!=sym['FrogRestore']//2
        lines.add(a.memory('SRAM',sym['render_lines_count'],1)[0])
        replay.add(a.memory('SRAM',sym['frog_replaying'],1)[0])
        a.screenshot(out/'frame.png')
        im=Image.open(out/'frame.png').convert('RGB')
        hashes.add(hashlib.sha256(im.crop((8,40,630,130)).tobytes()).hexdigest())
    report=dict(frames=180,visible_lines=sorted(lines),replay_flags=sorted(replay),logo_variants=len(hashes))
    (out/'result.json').write_text(json.dumps(report,indent=2));print(json.dumps(report))
    assert lines=={208} and replay=={0}
finally:
    if a:a.close()
    p.terminate();p.wait(timeout=10);log.close()
