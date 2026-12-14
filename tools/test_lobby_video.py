"""Check complete lobby frames while UART v4 connects to a private Room server."""
import hashlib,json,os,socket,subprocess,sys,time
from pathlib import Path
from PIL import Image
from emulator_api import Api
root=Path(__file__).resolve().parents[1]
sys.path.insert(0,sys.argv[2]+'/tools')
from network_services import LocalNetwork
old='--published' in sys.argv
out=root/'build'/('lobby-video-'+('published-' if old else 'current-')+time.strftime('%Y%m%d-%H%M%S'))
out.mkdir()
rom=root/('build/relocation-backup/mistaken-radio-copy/default/FRGFEAST.uze' if old else 'default/FRGFEAST.uze')
sym=json.loads((root/('build/published-symbols.json' if old else 'build/ui-symbols.json')).read_text())
local=LocalNetwork(root.parents[2]/'uzenet-master',out/'services',players=1)
a=p=None
try:
    local.start()
    with socket.socket() as s:s.bind(('127.0.0.1',0));port=s.getsockname()[1]
    (out/'config.cfg').write_text(local.identities[0]['config'].read_text()+f'\nApiServer=1\nApiServerPort={port}\nSystemMessages=0\nAudioMasterVolume=0\nFrameRateLimiter=0\n')
    log=(out/'emulator.log').open('w')
    p=subprocess.Popen([sys.argv[1],str(rom)],cwd=out,stdout=log,stderr=log,env={**os.environ,'SDL_VIDEODRIVER':'dummy','SDL_AUDIODRIVER':'dummy','SDL_RENDER_DRIVER':'software'})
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
    for _ in range(2):
        a.command('SET_INPUT 0 32 8');a.frames(8)
        a.command('SET_INPUT 0 0 8');a.frames(8)
    a.command('SET_INPUT 0 8 8');a.frames(8);a.command('SET_INPUT 0 0 1')
    a.command(f'BREAK SET {sym["FrogRestore"]//2}')
    frames=[];hashes=set()
    for i in range(90):
        a.frames(1)
        regs=a.command('READ_REGS')
        assert (regs['pc']&65535)!=sym['FrogRestore']//2
        row=dict(frame=i,cycle=regs['cycle'],lines=a.memory('SRAM',sym['render_lines_count'],1)[0],replay=a.memory('SRAM',sym['frog_replaying'],1)[0],net=a.memory('SRAM',sym['net'],64).hex())
        if i<12 or i%10==0:
            path=out/f'frame-{i:03}.png';a.screenshot(path)
            im=Image.open(path).convert('RGB')
            row['logo_hash']=hashlib.sha256(im.crop((8,40,630,130)).tobytes()).hexdigest()
            hashes.add(row['logo_hash'])
        frames.append(row)
    report=dict(rom_sha256=hashlib.sha256(rom.read_bytes()).hexdigest(),frames=frames,logo_variants=len(hashes),esp=a.command('ESP_STATUS'))
    (out/'result.json').write_text(json.dumps(report,indent=2))
    if not old:
        assert hashes and len(hashes)==1, 'Lobby logo changed during idle connection'
        assert all(f['lines']==200 and f['replay']==0 for f in frames)
        gaps=[(b['cycle']-a['cycle'])&0xffffffff for a,b in zip(frames,frames[1:])]
        assert all(475000<gap<478000 for gap in gaps), 'Malformed video frames'
    print(json.dumps(dict(output=str(out),logo_variants=len(hashes),lines=sorted(set(f['lines'] for f in frames)),phases=sorted(set(bytes.fromhex(f['net'])[58] for f in frames)))),flush=True)
finally:
    if a:a.close()
    if p:p.terminate();p.wait(timeout=10)
    local.stop()
