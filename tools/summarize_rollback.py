#!/usr/bin/env python3
"""Collect reproducible rollback evidence without confusing older ROM builds."""
import hashlib
import json
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
settings = (ROOT/'default/.frogfeast-build-config').read_text()
assert '-DFF_INPUT_DELAY=2' in settings and '-DFF_ROLLBACK_BLANK=1' in settings, 'Build defaults before summarizing the release'
digest = hashlib.sha256((ROOT / 'default/FRGFEAST.uze').read_bytes()).hexdigest()
reports = []
for path in sorted((ROOT / 'build/network-room').glob('*/result.json')):
    result = json.loads(path.read_text())
    if result.get('passed') and 'repairs' in result:
        reports.append((path, result))
release = [(p, r) for p, r in reports if r['rom_sha256'] == digest]
assert release, 'No successful emulator evidence for the packaged ROM'
full = [(p, r) for p, r in reports if r['full_round'] and not r['quit_after']]
assert full, 'No complete rollback match tested'
sizes = subprocess.check_output(['avr-size', str(ROOT/'default/FRGFEAST.elf')], text=True).splitlines()[1].split()

def reference(pair):
    p, r = pair
    return dict(path=str(p.relative_to(ROOT)), rom_sha256=r['rom_sha256'],
                steps=r['steps'], matched_checkpoints=r['matched_checkpoints'],
                repairs=r['repairs'], repair_timings=r['repair_timings'],
                restore_cycles=r['restore_cycles'], max_scores=r['max_scores'],
                uart_errors=r['uart_errors'], stack_guard_bytes=r['stack_guard_bytes'])

report = dict(rom_sha256=digest, flash_bytes=int(sizes[0])+int(sizes[1]),
              static_sram_bytes=int(sizes[1])+int(sizes[2]), snapshot_bytes=64,
              spi_ring_bytes=512, rollback_window=4, input_delay=2,
              blank_scanlines=True, release_tests=[reference(x) for x in release],
              latest_full_match=reference(full[-1]), hardware_tested=False,
              note='Full-match evidence may precede the final teardown-only retry fix; '
                   'the packaged ROM is separately exercised through forced repair and termination.')
(ROOT/'build/rollback-validation.json').write_text(json.dumps(report, indent=2)+'\n')
print(json.dumps(report, indent=2))
