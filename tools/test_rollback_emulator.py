#!/usr/bin/env python3
"""Run two shipped FrogFeast ROMs against private real Room/Identity services.

Linux/WSL: python3 tools/test_room_emulator.py EMULATOR EMULATOR_SOURCE
Use --quit-after 1100 for a shorter coordinated-exit test; default plays a round.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import time
from emulator_api import Api

ROOT = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("emulator", type=Path)
parser.add_argument("emulator_source", type=Path)
parser.add_argument("--firmware", type=Path, default=ROOT.parents[2] / "uzenet-master")
parser.add_argument("--quit-after", type=int, default=0)
parser.add_argument("--measure", action="store_true")
parser.add_argument("--skew", action="store_true", help="Pause peer 2 periodically to force prediction and repair")
parser.add_argument("--native-config", action="store_true", help="Use config.cfg for emulators without command-line debug options")
parser.add_argument("--symbols", type=Path, help="Pre-exported ELF symbols (for hosts without avr-nm)")
parser.add_argument("--diagnostics", action="store_true", help="Record repair and completed-frame intervals without modifying the ROM")
parser.add_argument("--balanced", action="store_true", help="Advance the peer with less elapsed emulated time first")
parser.add_argument("--delay-ms", type=int, default=0, help="Incoming UDP one-way delay; requires the private network probe")
parser.add_argument("--jitter-ms", type=int, default=0)
parser.add_argument("--loss-per-mille", type=int, default=0)
parser.add_argument("--network-seed", type=int, default=12345)
parser.add_argument("--expect-sprite-repair", action="store_true", help="Require sprite-only suppression and replay during the video wait")
parser.add_argument("--measure-video", action="store_true", help="Measure background scanout cycles inside repairs using debugger breakpoints")
parser.add_argument('--round-menu', choices=('continue','quit'), help='Shorten first round at initial snapshot, then exercise independent menu votes')
args = parser.parse_args()
if args.measure_video: args.measure = True
assert 0<=args.delay_ms<=1000 and 0<=args.jitter_ms<=1000 and 0<=args.loss_per_mille<=1000
impaired=bool(args.delay_ms or args.jitter_ms or args.loss_per_mille)
if impaired:assert args.balanced, 'Use balanced emulated clocks for network impairment tests'
diagnostics=args.diagnostics or args.measure or impaired or args.expect_sprite_repair
sys.path.insert(0, str(args.emulator_source.resolve() / "tools"))
from test_uzenet_room import port
from network_services import LocalNetwork

OUT = ROOT / "build/network-room" / (time.strftime("%Y%m%d-%H%M%S")+f'-{time.time_ns()%1000000:06d}')
OUT.mkdir(parents=True)
if args.symbols:
    sym = json.loads(args.symbols.read_text())
else:
    symbols = subprocess.check_output(["avr-nm", "-S", str(ROOT / "default/FRGFEAST.elf")], text=True)
    sym = {p[-1]: int(p[0], 16) for line in symbols.splitlines() if len(p := line.split()) in (3, 4)}
rom = (ROOT / "default/FRGFEAST.uze").read_bytes()
binary = OUT / "flash.bin"
if args.symbols:
    binary.write_bytes((ROOT / 'build/ui-flash.bin').read_bytes())
else:
    subprocess.run(["avr-objcopy", "-O", "binary", "-R", ".eeprom", str(ROOT / "default/FRGFEAST.elf"), str(binary)], check=True)
assert rom[512:512+binary.stat().st_size] == binary.read_bytes(), "Stale ROM"
local = LocalNetwork(args.firmware, OUT / "services")
apis, processes, logs = [], [], []
steps, seen, slots = [0, 0], [{}, {}], [None, None]
records = [0, 0]
stride = 1 if args.quit_after or diagnostics or args.round_menu else 64
step_pc = sym["frog_network_step_done" if stride==1 else "FrogNetworkHash"]//2
logic_pc=sym["FrogStep"]//2
logic_done=sym["frog_logic_done"]//2
restore_pc=sym["FrogRestore"]//2
replay_done=sym.get("frog_replay_done",0)//2
repair_start=[None,None]
repair_video_cycles=[0,0]
repair_video_calls=[0,0]
video_pc=sym['sub_video_mode3']//2 if args.measure_video else -1
repair_timings=[]
restore_timings=[]
completion_start=[None,None]
completion_timings=[]
repairs=[[],[]]
timing_start=[None,None]
timings=[]
replay_steps=[0,0]
confirmed=[-1,-1]
end_pc = sym["UzeNet_EndRound"]//2
round_complete = [False, False]
matched = 0
max_scores = [0, 0]
last_tick, video_ticks = [None, None], [0, 0]
local_x = [40, 192]
phases = [0, 0]
clock_origin=[]
clock_elapsed=[0,0]
completed_at=[None,None]
frame_intervals=[[],[]]
forward_tick=[None,None]
repairs_during_wait=0
startup_events=[[],[]]
startup_last=[None,None]
menu_seen=[False,False]
rematched=[False,False]
intro_seen=[False,False]
init_pc=sym['UzeNet_BeginRound']//2
names_pc=sym['GameLoop']//2


def read(i, name, size=1):
    return apis[i].memory("SRAM", sym[name], size)


def controls(i, offset=0):
    if phases[i] < 4: return 0  # Do not send lick/B while the lobby can cancel.
    f = steps[i] + offset
    if args.round_menu:
        state=read(i,'game',64)
        if menu_seen[i] and state[63]==0:rematched[i]=True
        if rematched[i]:return 12 if f>=400 and i==0 else 0
        if state[63]>=6:
            if not menu_seen[i]:
                apis[i].screenshot(OUT/f'player-{i+1}-round-menu.png')
                menu_seen[i]=True
            if f in (170,230):
                # Capture after complete video fields, rather than mid-scanline
                # at the instruction breakpoint used for state comparison.
                apis[i].command(f'BREAK CLEAR {step_pc}')
                apis[i].frames(2)
                apis[i].screenshot(OUT/f'player-{i+1}-menu-{f}.png')
                apis[i].command(f'BREAK SET {step_pc}')
                if f==230:
                    assert state[63]==6 and state[11]==1 and state[30]==0, ('Must wait for second vote',state.hex())
            if f>=240:return 8
            if f>=180 and i==0:return 8
            if args.round_menu=='quit' and i==1 and f>=200:return 32
        return 0
    if args.quit_after and f >= args.quit_after:
        return 12 if i == 0 else 0  # START+SELECT, agreed through EXCHANGE.
    if not args.quit_after and read(i,'game',64)[63]>=6:return 40 if i==0 else 0
    seat = i if slots[i] is None else slots[i]
    target = 70 if seat == 0 else 166
    direction = 128 if local_x[i] < target-6 else 64 if local_x[i] > target+6 else 0
    t = (f+i*17) % 90
    return direction | (256 if t < 30 else 0) | (1 if f%12 < 4 else 0)


def snapshot(i, advance=None):
    global matched
    net=read(i,"net",64)
    tick=int.from_bytes(read(i,"vsync_counter",2),"little")
    if last_tick[i] is not None:video_ticks[i]+=(tick-last_tick[i])&65535
    last_tick[i]=tick
    frame=int.from_bytes(net[62:64],"little")
    steps[i]=frame
    slots[i]=net[59]
    state=read(i,"game",64)
    local_x[i]=state[slots[i]*19]
    for p in range(2):max_scores[p]=max(max_scores[p],state[p*19+17])
    if read(i,"frog_replaying")[0]:
        replay_steps[i]+=1
        return
    if args.expect_sprite_repair and advance:
        assert forward_tick[i]!=tick,('Multiple live steps in one video field',i,tick)
        forward_tick[i]=tick
    if frame<6:return
    index=frame-5  # Saved state AFTER completed frame index-1, now confirmed.
    if index<=confirmed[i]:return
    confirmed[i]=index
    state=bytearray(apis[i].memory("SPIRAM",(index&7)*64,64))
    state[62]&=0xe0
    seen[i][index]=bytes(state)
    if index in seen[i^1]:
        other=seen[i^1].pop(index)
        assert seen[i].pop(index)==other,("Confirmed desync",index,state.hex(),other.hex())
        matched+=1
    records[i]+=1


try:
    local.start()
    for i in range(2):
        folder = OUT / f"player-{i+1}"
        folder.mkdir()
        (folder / "FRGFEAST.uze").write_bytes(rom)
        config = local.identities[i]["config"]
        with config.open("a") as f: f.write("AudioMasterVolume=0\n")
        api_port = port()
        log = (folder / "emulator.log").open("w"); logs.append(log)
        command = [str(args.emulator.resolve()), "--headless", "--paused",
                         "--config", str(config), "--api-port", str(api_port), str(folder / "FRGFEAST.uze")]
        if args.native_config:
            (folder / 'config.cfg').write_text(config.read_text()+f'\nApiServer=1\nApiServerPort={api_port}\nSystemMessages=0\nFrameRateLimiter=0\n')
            command = [str(args.emulator.resolve()), str(folder / 'FRGFEAST.uze')]
        probe_env=dict(FROG_DELAY_MS=str(args.delay_ms),FROG_JITTER_MS=str(args.jitter_ms),
                       FROG_LOSS_PER_MILLE=str(args.loss_per_mille),FROG_NETWORK_SEED=str(args.network_seed+i),
                       FROG_NETWORK_REPORT=str(folder/'network-probe.json'))
        processes.append(subprocess.Popen(command,
                         cwd=folder, stdout=log, stderr=log,
                         env=dict(os.environ, **probe_env, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", SDL_RENDER_DRIVER="software")))
        for _ in range(150):
            try:
                a = Api(api_port, False)
                a.sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                break
            except OSError: time.sleep(.1)
        else: raise RuntimeError("Emulator startup failed")
        apis.append(a)
        if args.native_config:a.command('LOAD_ROM WAIT '+str(folder / 'FRGFEAST.uze'))
        title_pc = sym["frog_title_ready"]//2
        a.command(f"BREAK SET {title_pc}")
        for _ in range(30):
            a.frames(60)
            if a.command("READ_REGS")["pc"] == title_pc: break
        else: raise AssertionError(("Title did not start", i, a.command("READ_REGS")))
        a.command(f"BREAK CLEAR {title_pc}"); a.command("STEP_INTO"); a.wait()
        guard = sym["__bss_end"] & 4095
        a.command(f"WATCH SET 0 SRAM W {guard} {guard+15}")
        a.frames(20 + i*40)  # Deliberately different title/PRNG histories.
        a.screenshot(OUT / f"player-{i+1}-title.png")
        for _ in range(2):
            a.command("SET_INPUT 0 32 8"); a.frames(8)
            a.command("SET_INPUT 0 0 8"); a.frames(8)
        a.command(f'BREAK SET {step_pc}')
        a.command(f'BREAK SET {end_pc}')
        if args.round_menu:
            a.command(f'BREAK SET {init_pc}');a.command(f'BREAK SET {names_pc}')
        if diagnostics or args.skew:a.command(f'BREAK SET {restore_pc}')
        if diagnostics and replay_done:a.command(f'BREAK SET {replay_done}')
        if args.measure:
            a.command(f'BREAK SET {logic_pc}')
            a.command(f'BREAK SET {logic_done}')
            if replay_done:a.command(f'BREAK SET {replay_done}')
        a.command("SET_INPUT 0 8 8"); a.frames(8)
        a.command("SET_INPUT 0 0 8")
        if args.native_config:
            # The native ESP handshake uses wall time. Finish it before
            # pausing this machine to boot the other player's intro.
            for _ in range(150):
                time.sleep(1/60)
                a.frames(1)
                phase=read(i,"net",64)[58]
                if phase!=1:break
            assert phase!=13,("Bootstrap failed",i)
    clock_origin=[a.command('READ_REGS')['cycle'] for a in apis]
    print("Evidence:", OUT, flush=True)
    ended = [False, False]
    started = time.monotonic()
    for field in range(50000):
        active=[0] if args.skew and steps[0]>20 and field%128<24 else [0,1]
        if args.balanced and len(active)==2:
            active=[0 if clock_elapsed[0]<=clock_elapsed[1] else 1]
        for i, a in enumerate(apis):
            if i not in active:continue
            if stride==1:
                a.commands([f"SET_INPUT 0 {controls(i)} 10", "RUN_FRAMES 1"])
            else:
                # Preserve button edges inside the 64-frame debugger batch.
                # Holding one mask for the whole batch misses airborne licks.
                segments=[]
                for offset in range(stride):
                    mask=controls(i,offset)
                    if segments and segments[-1][0]==mask: segments[-1][1]+=1
                    else: segments.append([mask,1])
                program=" ".join(f"{mask} {count}" for mask,count in segments)
                a.commands(["CLEAR_INPUT 0", f"QUEUE_INPUT 0 {program}", f"RUN_FRAMES {stride}"])
        for i, a in enumerate(apis):
            if i not in active:continue
            a.wait()
            hit = a.command("WATCH HIT")
            assert not hit.get("hit"), ("Stack reached static-data guard", i, hit)
            # CUzebox may expose its internal CALL marker in bit 16 at a
            # function-entry breakpoint; BREAK addresses are AVR word PCs.
            pc = a.command("READ_REGS")["pc"] & 0xffff
            clock_elapsed[i]=(a.command('READ_REGS')['cycle']-clock_origin[i])&0xffffffff
            if args.round_menu and pc in (names_pc,init_pc):
                if pc==names_pc:
                    a.screenshot(OUT/f'player-{i+1}-names.png');intro_seen[i]=True
                else:
                    a.command(f"WRITE_MEM SRAM {(sym['game']+60)&4095} 1")
                a.command(f'BREAK CLEAR {pc}');a.command('STEP_INTO');a.wait()
            elif args.measure_video and pc==video_pc:
                cycle=a.command('READ_REGS')['cycle']
                a.command(f'BREAK CLEAR {pc}')
                if a.command('READ_REGS')['pc']&0x10000:
                    a.command('STEP_INTO');a.wait()
                a.command('STEP_OUT');a.wait()
                repair_video_cycles[i]+=(a.command('READ_REGS')['cycle']-cycle)&0xffffffff
                repair_video_calls[i]+=1
                a.command(f'BREAK SET {pc}')
            elif pc==restore_pc:
                net=read(i,"net",64)
                waiting=not (read(i,'sync_flags')[0]&1)
                repairs_during_wait+=int(waiting)
                repairs[i].append(dict(frame=int.from_bytes(net[62:64],"little"),count=net[60],during_video_wait=waiting))
                if args.expect_sprite_repair:
                    assert read(i,'sprites_on')[0]==0 and read(i,'render_lines_count')[0]==200
                repair_start[i]=(a.command("READ_REGS")["cycle"],net[60])
                repair_video_cycles[i]=repair_video_calls[i]=0
                if args.measure_video:a.command(f'BREAK SET {video_pc}')
                a.command(f"BREAK CLEAR {pc}")
                if args.measure:
                    cpu=a.command("READ_REGS")
                    if cpu["pc"]&0x10000:
                        a.command("STEP_INTO");a.wait()
                    cycle=a.command("READ_REGS")["cycle"]
                    a.command("STEP_OUT");a.wait()
                    restore_timings.append((a.command("READ_REGS")["cycle"]-cycle)&0xffffffff)
                else:
                    a.command("STEP_INTO");a.wait()
                a.command(f"BREAK SET {pc}")
            elif diagnostics and pc==replay_done:
                if repair_start[i]:
                    cycle,count=repair_start[i]
                    repair_timings.append(dict(player=i,count=count,cycles=(a.command("READ_REGS")["cycle"]-cycle)&0xffffffff,
                                               video_cycles=repair_video_cycles[i] if args.measure_video else None,
                                               video_calls=repair_video_calls[i] if args.measure_video else None))
                    repair_start[i]=None
                if args.measure_video:a.command(f'BREAK CLEAR {video_pc}')
                a.command(f"BREAK CLEAR {pc}");a.command("STEP_INTO");a.wait();a.command(f"BREAK SET {pc}")
            elif args.measure and pc in (logic_pc,logic_done):
                cpu=a.command("READ_REGS")
                if pc==logic_pc:
                    timing_start[i]=(cpu["cycle"],bool(read(i,"frog_replaying")[0]),read(i,"render_lines_count")[0])
                elif timing_start[i] is not None:
                    start_cycle,replay,lines=timing_start[i]
                    timings.append(dict(player=i,cycles=(cpu["cycle"]-start_cycle)&0xffffffff,replay=replay,lines=lines))
                    timing_start[i]=None
                    completion_start[i]=(cpu["cycle"],replay)
                a.command(f"BREAK CLEAR {pc}");a.command("STEP_INTO");a.wait();a.command(f"BREAK SET {pc}")
            elif pc == step_pc:
                if not read(i,'frog_replaying')[0]:
                    cycle=a.command('READ_REGS')['cycle']
                    if completed_at[i] is not None:frame_intervals[i].append((cycle-completed_at[i])&0xffffffff)
                    completed_at[i]=cycle
                if completion_start[i]:
                    cycle,replay=completion_start[i]
                    completion_timings.append(dict(cycles=(a.command("READ_REGS")["cycle"]-cycle)&0xffffffff,replay=replay))
                    completion_start[i]=None
                snapshot(i,advance=True)
                a.command(f"BREAK CLEAR {pc}"); a.command("STEP_INTO"); a.wait()
                a.command(f"BREAK SET {pc}")
            elif pc==end_pc:
                snapshot(i)
                state=read(i,"game",64)
                assert state[63]==12, state.hex()
                if not args.quit_after and args.round_menu!='continue':assert state[60]==0 and not (state[61]&63)
                round_complete[i]=True
                a.command(f"BREAK CLEAR {pc}");a.command("STEP_INTO");a.wait()
            network=read(i,"net",64)
            phases[i]=network[58]
            if steps[i]==0:
                state=(network[58],network[34],network[39],network[40],network[61])
                if state!=startup_last[i] and len(startup_events[i])<256:
                    startup_last[i]=state
                    startup_events[i].append(dict(field=field,cycle=a.command('READ_REGS')['cycle'],
                        phase=state[0],serial_phase=state[1],pending=state[2],tx_remaining=state[3],error=state[4]))
            if phases[i]==13:
                raise AssertionError(("Network fault",i,network.hex(),a.command("ESP_STATUS")))
            ended[i]|=bool(round_complete[i] and phases[i] in (0,12))
        if field % (200 if args.quit_after else 10) == 0:
            print("Fields", field, "steps", steps, "phases", [read(i,"net",64)[58] for i in range(2)], flush=True)
        if all(ended): break
        if field==200 and not any(steps) and all(read(i,"net",64)[58]==0 for i in range(2)):
            raise AssertionError("Menu input did not enter Uzenet")
        if time.monotonic()-started > 1200: raise AssertionError("Twenty minute limit")
    assert all(ended) and steps[0]==steps[1] and matched>0,(ended,steps,matched)
    assert steps[0] >= (240 if args.round_menu else args.quit_after or 5400), steps
    if args.round_menu:
        assert all(menu_seen) and all(intro_seen)
        assert all(rematched) if args.round_menu=='continue' else not any(rematched)
    assert all(round_complete)
    assert sorted(slots) == [0, 1], slots
    if not args.quit_after and not args.round_menu: assert any(max_scores), "No scoring gameplay exercised"
    status = json.loads((local.work / "room-status.json").read_text())
    authenticated = sorted(c["uid"] for c in status["clients"] if c["certificate"])
    assert authenticated == [1001, 1002], authenticated
    for i, a in enumerate(apis):
        a.command("BREAK CLEAR ALL"); a.command("SET_INPUT 0 0 1"); a.frames(1)
        a.screenshot(OUT / f"player-{i+1}-ended.png")
        esp = a.command("ESP_STATUS")
        assert not esp["uart_overrun"] and not esp["uart_rx_error_flags"], esp
    if args.skew:assert any(repairs), "No real firmware repair exercised"
    if args.expect_sprite_repair:assert repairs_during_wait, 'No repair began during the video wait'
    probe_reports=[]
    has_probe=all((OUT/f'player-{i+1}/network-probe.json').exists() for i in range(2))
    if impaired:assert has_probe, 'Selected emulator does not contain the UDP impairment probe'
    if has_probe:
        for a in apis:a.command('QUIT')
        for p in processes:p.wait(timeout=10)
        for i in range(2):
            probe=json.loads((OUT/f'player-{i+1}/network-probe.json').read_text())
            assert probe['seen']>0 and probe['overflow']==0,probe
            assert probe['delay_ms']==args.delay_ms and probe['loss_per_mille']==args.loss_per_mille
            probe_reports.append(probe)
        if args.loss_per_mille:assert sum(p['dropped'] for p in probe_reports)>0
    report = dict(passed=True, repairs=repairs, repair_timings=repair_timings, restore_cycles=restore_timings, completion_timings=completion_timings, replay_steps=replay_steps, timings=timings, matched_checkpoints=matched, checkpoint_interval=stride,
                  steps=steps, slots=slots, full_round=not (args.quit_after or args.round_menu), menu_test=args.round_menu, rematched=rematched,
                  max_scores=max_scores, ended=ended, quit_after=args.quit_after,
                  authenticated_uids=authenticated, rom_sha256=hashlib.sha256(rom).hexdigest(),
                  stack_guard_bytes=16, uart_errors=0,
                  video_ticks=video_ticks,
                  balanced_clocks=args.balanced,frame_intervals=frame_intervals,network_probe=probe_reports,
                  network_seed=args.network_seed,
                  repairs_during_video_wait=repairs_during_wait,
                  emulator_sha256=hashlib.sha256(args.emulator.read_bytes()).hexdigest(),
                  transport="Room mutual TLS + authenticated UDP + UART v4 + PA7", hardware_tested=False)
    (OUT / "result.json").write_text(json.dumps(report, indent=2)+"\n")
    print(json.dumps({k:v for k,v in report.items() if k not in ("timings","completion_timings","frame_intervals")}, indent=2), flush=True)
except Exception as error:
    (OUT / "failure.txt").write_text(repr(error)+"\n")
    (OUT / "failure.json").write_text(json.dumps(dict(error=repr(error),
        rom_sha256=hashlib.sha256(rom).hexdigest(),
        emulator_sha256=hashlib.sha256(args.emulator.read_bytes()).hexdigest(),
        phases=phases,steps=steps,matched_checkpoints=matched),indent=2)+'\n')
    for i, a in enumerate(apis):
        try:
            a.screenshot(OUT / f"player-{i+1}-failure.png")
            (OUT / f"player-{i+1}-status.json").write_text(json.dumps(dict(
                esp=a.command("ESP_STATUS"), cpu=a.command("GET_STATE"),
                net=read(i,"net",64).hex()), indent=2))
        except Exception: pass
    raise
finally:
    (OUT/'startup-events.json').write_text(json.dumps(startup_events,indent=2)+'\n')
    for a in apis:
        try: a.command("QUIT"); a.close()
        except Exception: pass
    for p in processes:
        if p.poll() is None: p.terminate(); p.wait(timeout=10)
    for log in logs: log.close()
    local.stop()

