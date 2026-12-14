"""Exercise the packaged ROM's credits/title fades and cropped HUD in CUzeBox."""
import json,os,socket,subprocess,sys,time
from pathlib import Path
from emulator_api import Api
root=Path(__file__).resolve().parents[1]
out=root/'build/ui-emulator';out.mkdir(exist_ok=True)
symbols=subprocess.check_output(['avr-nm','-S',str(root/'default/FRGFEAST.elf')],text=True)
sym={p[-1]:int(p[0],16) for line in symbols.splitlines() if len(p:=line.split()) in (3,4)}
with socket.socket() as sock: sock.bind(('127.0.0.1',0));port=sock.getsockname()[1]
config=out/'config.cfg';config.write_text(f'SystemMessages=0\nAudioMasterVolume=0\nFrameRateLimiter=0\nApiServer=1\nApiServerPort={port}\n')
log=(out/'emulator.log').open('w')
p=subprocess.Popen([sys.argv[1],str(root/'default/FRGFEAST.uze')],
    cwd=out,stdout=log,stderr=log,env={**os.environ,'SDL_VIDEODRIVER':'dummy','SDL_AUDIODRIVER':'dummy','SDL_RENDER_DRIVER':'software'})
a=None
try:
    for _ in range(150):
        try:a=Api(port,False);break
        except OSError:time.sleep(.1)
    assert a is not None
    a.command('LOAD_ROM WAIT '+str(root/'default/FRGFEAST.uze'))
    title=sym['frog_title_ready']//2
    a.command(f'BREAK SET {title}')
    a.frames(90);a.screenshot(out/'credits.png')
    assert a.command('READ_REGS')['pc']!=title
    for _ in range(8):
        a.frames(60)
        if a.command('READ_REGS')['pc']==title:break
    else:raise AssertionError('Intro did not reach title')
    # The next screen is drawn only after the credits fade has completed.
    a.command(f'BREAK CLEAR {title}');a.command('STEP_INTO');a.wait();a.frames(70)
    a.screenshot(out/'title.png')
    assert a.memory('SRAM',sym['render_lines_count'],1)==bytes([200])
    assert a.memory('SRAM',sym['fadeActive'],1)==b'\0'
    a.command('SET_INPUT 0 8 4');a.frames(4);a.command('SET_INPUT 0 0 1');a.frames(120)
    a.screenshot(out/'game.png')
    assert a.memory('SRAM',sym['render_lines_count'],1)==bytes([200])
    top=a.memory('SRAM',sym['vram'],30)
    assert not any(39+189<=v<=39+198 for v in top),'HUD still overwrites leaves'
    bottom=a.memory('SRAM',sym['vram']+24*30,30)
    assert all(39+189<=bottom[x]<=39+198 for x in (2,28,14,16,17)),bottom
    assert bottom[15]==39+188,bottom
    for _ in range(10):
        a.frames(30)
        assert a.memory('SRAM',sym['render_lines_count'],1)==bytes([200])
    a.command('SET_INPUT 0 8 4');a.frames(4);a.command('SET_INPUT 0 0 1');a.frames(60)
    a.screenshot(out/'pause.png')
    tiles=a.memory('SRAM',sym['vram'],30*26)
    assert [tiles[y*30+x] for x,y in ((10,12),(20,12),(10,20),(20,20))]==[18,19,20,21]
    print('PASS: pause border, timed credits intro, asynchronous title fade, 200 scanlines, bottom-row HUD, local play')
finally:
    if a:a.close()
    p.terminate();p.wait(timeout=10);log.close()
