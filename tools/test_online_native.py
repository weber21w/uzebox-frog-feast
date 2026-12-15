#!/usr/bin/env python3
"""Run the released UZE in two real AVR cores with TLS/UDP and SPI RAM.

Uses Bone Shakers' working provisioning fixture. The Room's identity hook is
the only server substitution; the cartridge and firmware endpoint are unchanged.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import socket
import subprocess
import tempfile
import time
from package_rom import verify

ROOT = Path(__file__).resolve().parents[1]
SDL_STUB = '''#ifndef SDL_H_STUB
#define SDL_H_STUB
#include <stdint.h>
typedef uint32_t Uint32; typedef uint16_t Uint16; typedef uint8_t Uint8;
typedef int32_t Sint32; typedef int32_t SDL_JoystickID;
static inline Uint32 SDL_GetMouseState(int*x,int*y){if(x)*x=0;if(y)*y=0;return 0;}
typedef union SDL_Event{Uint32 type;unsigned char pad[64];}SDL_Event;
#define SDL_QUIT 0x100u
static inline int SDL_PushEvent(SDL_Event*e){(void)e;return 1;}
#endif
'''


def build(emulator, work):
    symbols = {}
    for line in subprocess.check_output(['avr-nm', '-S', str(ROOT/'default/FRGFEAST.elf')], text=True).splitlines():
        p = line.split()
        if len(p) >= 3:
            symbols[p[-1]] = int(p[0], 16)
    addresses = {'NET': 'net', 'GAME': 'game', 'REPLAY': 'frog_replaying', 'COSMETIC': 'cosmetic_rng'}
    # CUzeBox stores SRAM by the low 12 address bits; AVR's top SRAM page
    # (0x1000..0x10ff) wraps to offsets 0..255 in that host array.
    defines = [f'-DFROG_{key}_ADDR={symbols[name]&4095}' for key, name in addresses.items()]
    pcs = {'STEP': 'frog_network_step_done', 'RESTORE': 'FrogRestore',
           'END': 'UzeNet_EndRound', 'TITLE': 'frog_title_ready',
           'BEGIN': 'UzeNet_BeginRound', 'SCORE': 'frog_score_shown',
           'NAME': 'frog_name_input', 'BOARD': 'HighScoreScreen',
           'RESUME': 'UzeNet_ResumeRound', 'MENU': 'frog_round_menu'}
    defines += [f'-DFROG_{key}_PC={symbols[name]//2}' for key, name in pcs.items()]
    core = (emulator/'cu_avr.c').read_text()
    old = '#else\n  cu_avr_exec();'
    if core.count(old) != 1:
        raise RuntimeError('Unsupported emulator instruction loop')
    # An observer only: no game instructions or CPU execution semantics change.
    (work/'cu_avr.c').write_text(core.replace(old, '#else\n  if(execution_hook) execution_hook(cpu_state.pc & 0x7FFFU);\n  cu_avr_exec();'))
    (work/'include/SDL2').mkdir(parents=True)
    (work/'include/SDL2/SDL.h').write_text(SDL_STUB)
    vendor = emulator/'third_party/uzenet'
    sources = ['cu_avrc.c', 'cu_avrfg.c', 'cu_ctr.c', 'cu_multitap.c',
               'cu_vdev.c', 'cu_uart.c', 'cu_spi.c', 'cu_spir.c']
    exe = work/'frog-online'
    command = ['cc', '-std=gnu17', '-O2', '-ffunction-sections', '-fdata-sections',
               '-DHEADLESS=1', '-DFLAG_NOCONSOLE=1', '-DFLAG_SELFCONT=1',
               '-DENABLE_ESP=1', '-DENABLE_UZENET=1', '-DENABLE_OPENSSL=1',
               '-I'+str(work/'include'), '-I'+str(emulator), '-I'+str(vendor/'include')]
    command += defines + [str(ROOT/'tools/test_online_native.c'), str(work/'cu_avr.c')]
    command += [str(emulator/name) for name in sources]
    command += [str(p) for p in sorted((vendor/'src').glob('*.c'))]
    subprocess.run(command+['-Wl,--gc-sections', '-lssl', '-lcrypto', '-o', str(exe)], check=True)
    return exe


def cert(work, name):
    crt, key = work/(name+'.crt'), work/(name+'.key')
    subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes',
                    '-keyout', str(key), '-out', str(crt), '-days', '1', '-subj', '/CN='+name],
                   check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return crt, key


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--emulator-root', type=Path, required=True)
    parser.add_argument('--uzenet-root', type=Path, required=True)
    parser.add_argument('--quit-after', type=int, default=700, help='Zero plays the full round')
    parser.add_argument('--skew', action='store_true', help='Pause peer 2 to force prediction/repair')
    parser.add_argument('--output', type=Path)
    parser.add_argument('--cosmetic-skew', action='store_true', help='Use different cosmetic RNG seeds and sound preferences on the two consoles')
    parser.add_argument('--alias-noise', action='store_true', help='Hold lick while varying equivalent B/X and unused Select inputs')
    parser.add_argument('--round-flow', choices=('continue', 'quit'), help='Seed a short qualifying round to verify local name entry before rematch voting')
    args = parser.parse_args()
    assert args.quit_after == 0 or args.quit_after >= 100
    rom = ROOT/'default/FRGFEAST.uze'
    verify(rom)
    output = (args.output or ROOT/'build'/('native-online-'+time.strftime('%Y%m%d-%H%M%S')+f'-{time.time_ns()%1000000:06d}')).resolve()
    output.mkdir(parents=True, exist_ok=False)
    digest = hashlib.sha256(rom.read_bytes()).hexdigest()
    with tempfile.TemporaryDirectory(prefix='frog-online-') as folder:
        work = Path(folder)
        binary = work/'program.bin'
        subprocess.run(['avr-objcopy', '-O', 'binary', '-R', '.eeprom',
                        str(ROOT/'default/FRGFEAST.elf'), str(binary)], check=True)
        assert rom.read_bytes()[512:512+binary.stat().st_size] == binary.read_bytes(), 'Stale UZE/ELF'
        ca, key = cert(work, 'localhost')
        devices = [cert(work, 'console'+str(i)) for i in range(2)]
        with socket.socket() as probe:
            probe.bind(('127.0.0.1', 0)); port = probe.getsockname()[1]
        source = args.uzenet_root.resolve()
        room = work/'room'
        command = ['cc', '-std=gnu11', '-O2', '-pthread', f'-DPORT={port}', f'-DUDP_PORT={port}',
                   '-DUZENET_TEST_IDENTITY_UID=1', '-DUZENET_TEST_IDENTITY_PERMISSIONS=96',
                   f'-DCERT_FILE="{ca}"', f'-DKEY_FILE="{key}"', '-o', str(room),
                   str(source/'uzenet-room/uzenet-room-server.c'),
                   str(source/'uzenet-identity/uzenet-identity-client.c')]
        audit = source/'uzenet-audit/native.c'
        if audit.exists():
            command.append(str(audit))
        subprocess.run(command+['-lssl', '-lcrypto'], check=True)
        exe = build(args.emulator_root.resolve(), work)
        procs, logs = [], []
        with (output/'room.log').open('w') as roomlog:
            server = subprocess.Popen([str(room)], stdout=roomlog, stderr=roomlog,
                                      env=dict(os.environ, UZENET_UN_RELAY_IPV4='127.0.0.1'), cwd=work)
            try:
                time.sleep(.3)
                print(f'Testing {digest} in two AVR cores; evidence: {output}', flush=True)
                for i, (crt, private) in enumerate(devices):
                    log = (output/f'peer-{i}.log').open('w'); logs.append(log)
                    env = dict(os.environ, FROG_CA=str(ca), FROG_CERT=str(crt),
                               FROG_KEY=str(private), FROG_PORT=str(port),
                               FROG_OUTPUT=str(output),
                               FROG_ROUND_FLOW=args.round_flow or '',
                               FROG_ALIAS_NOISE=str(int(args.alias_noise)),
                               FROG_COSMETIC_SKEW=str((i+1)*int(args.cosmetic_skew)),
                               FROG_QUIT_AFTER=str(args.quit_after), FROG_SKEW=str(int(args.skew)))
                    procs.append(subprocess.Popen([str(exe), str(rom), str(i), str(output/f'peer-{i}.checkpoints')],
                                                  stdout=log, stderr=subprocess.STDOUT, env=env, cwd=work))
                codes = [p.wait(timeout=270) for p in procs]
            finally:
                for process in procs+[server]:
                    if process.poll() is None:
                        process.kill()
                    process.wait()
                for log in logs:
                    log.close()
        summaries, snapshots = [], []
        for i in range(2):
            text = (output/f'peer-{i}.log').read_text(); print(text, end='')
            matches = re.findall(r'^PASS (.*)$', text, re.M)
            assert len(matches) == 1, f'Peer {i} did not finish'
            summaries.append({k: v for k, v in re.findall(r'(\w+)=([^ ]+)', matches[0])})
            snapshots.append({int(line.split()[0]): line.split()[1]
                              for line in (output/f'peer-{i}.checkpoints').read_text().splitlines()})
        assert not any(codes), codes
        assert {int(s['slot']) for s in summaries} == {0, 1}
        shared = sorted(snapshots[0].keys() & snapshots[1].keys())
        assert len(shared) >= (60 if args.round_flow else args.quit_after-10 if args.quit_after else 5400), len(shared)
        for frame in shared:
            assert snapshots[0][frame] == snapshots[1][frame], ('Confirmed desync', frame)
        assert snapshots[0][shared[-1]][-2:] != '00', 'No confirmed terminal state'
        if args.skew and not args.alias_noise:
            assert sum(int(s['restores']) for s in summaries) > 0, 'No rollback exercised'
            assert sum(int(s['replays']) for s in summaries) > 0
        if not args.quit_after:
            assert any(int(n) for s in summaries for n in s['scores'].split(',')), 'No scoring gameplay'
        if args.round_flow:
            for s in summaries:
                assert s['flow']=='5' and s['names']=='1', s
                assert int(s['rematched']) == (args.round_flow=='continue'), s
        report = dict(passed=True, rom_sha256=digest, package_bytes=rom.stat().st_size,
                      matched_checkpoints=len(shared), last_confirmed_frame=shared[-1],
                      full_round=not args.quit_after and not args.round_flow, round_flow=args.round_flow, skew=args.skew, alias_noise=args.alias_noise, cosmetic_skew=args.cosmetic_skew, peers=summaries,
                      fixture='Bone Shakers TLS provisioning; actual AVR/UART-v4 endpoint/SPI RAM/Room UDP',
                      identity='Room test authorization hook; temporary mutual TLS certificates',
                      physical_hardware_tested=False, public_server_tested=False)
        (output/'result.json').write_text(json.dumps(report, indent=2)+'\n')
        print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
