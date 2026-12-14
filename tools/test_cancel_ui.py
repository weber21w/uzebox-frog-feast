"""Verify delayed cancellation feedback and stable title animation after START borrows frog RAM."""
import json,os,socket,subprocess,sys,time
from pathlib import Path
from emulator_api import Api
root=Path(__file__).resolve().parents[1]
out=root/'build/cancel-ui';out.mkdir(exist_ok=True)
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
    # Force a responsive local UI with a nonresponding UART peer: cancel
    # must acknowledge immediately even through the full cleanup timeout.
    net=sym['net']&4095
    a.command(f'WRITE_MEM SRAM {net+34} 6')
    a.command(f'WRITE_MEM SRAM {net+39} 0 0 0')
    a.command(f"WRITE_MEM SRAM {(sym['game']+1)&4095} 83")
    a.command('SET_INPUT 0 1 8');a.frames(12)
    a.screenshot(out/'canceling.png')
    titlemap='12PLAYERSOIGNMCHDTBUQZXVW:'
    tiles=a.memory('SRAM',sym['vram']+19*30+3,9)
    assert tiles==bytes(9+titlemap.index(c) for c in 'CANCELING'),tiles
    a.command('SET_INPUT 0 0 1');a.frames(300)
    ys=[];states=[]
    for _ in range(90):
        a.frames(1);g=a.memory('SRAM',sym['game'],19)
        ys.append(g[1]);states.append(int.from_bytes(g[14:16],'little'))
    assert set(ys)=={136},set(ys)
    assert set(states)=={0},set(states)
    returned=a.memory('SRAM',sym['vram'],30*26)
    for y in range(25):
        assert returned[y*30+13:y*30+30]==original[y*30+13:y*30+30],('Title art changed',y)
    a.screenshot(out/'returned-title.png')
    print('PASS: immediate CANCELING feedback during bounded cleanup; title Y remains 136 for 90 frames')

finally:
    if a:a.close()
    p.terminate();p.wait(timeout=10);log.close()
