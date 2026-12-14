"""Check the UzeNet waiting text leaves the title frog artwork intact."""
import json,os,socket,subprocess,sys,time
from pathlib import Path
from emulator_api import Api
root=Path(__file__).resolve().parents[1]
out=root/'build/lobby-layout';out.mkdir(exist_ok=True)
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
    original=a.memory('SRAM',sym['vram'],30*26)
    for _ in range(2):
        a.command('SET_INPUT 0 32 8');a.frames(8)
        a.command('SET_INPUT 0 0 8');a.frames(8)
    a.command('SET_INPUT 0 8 8');a.frames(8);a.command('SET_INPUT 0 0 1')
    a.command(f"WRITE_MEM SRAM {(sym['net']+58)&4095} 2");a.frames(2)
    a.screenshot(out/'waiting.png')
    waiting=a.memory('SRAM',sym['vram'],30*26)
    for y in range(16,25):
        assert waiting[y*30+13:y*30+30]==original[y*30+13:y*30+30],('Frog artwork overwritten',y)
    print('PASS: waiting lobby leaves right-hand frog artwork unchanged')

finally:
    if a:a.close()
    p.terminate();p.wait(timeout=10);log.close()
