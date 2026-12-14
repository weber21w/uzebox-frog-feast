"""Install the test-only UDP probe into an isolated CUzeBox source copy.

Never run against the shared emulator checkout. Rebuild cu_esp_uzenet.o after
installation. Parameters and reports are set by test_rollback_emulator.py.
"""
import argparse
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('private_source',type=Path)
args=p.parse_args()
root=args.private_source.resolve()
assert str(root).startswith('/tmp/'), 'Use an isolated /tmp emulator copy'
path=root/'cu_esp_uzenet_net.inc'
s=path.read_text()
if '#include "frog_network_probe.inc"' not in s:
    marker='static void un_net_poll(void) {'
    assert s.count(marker)==1
    s=s.replace(marker,'#include "frog_network_probe.inc"\n'+marker)
    old='if(!memcmp(address,un_client.endpoint,6))(void)uc_receive(&un_client,packet,(size_t)n,now);\n            else (void)ud_receive(&un_client,packet,(size_t)n,address,now);'
    assert s.count(old)==1
    s=s.replace(old,'probe_receive(packet,(unsigned)n,address,now);')
    s=s.replace('    ue_tick(&un_endpoint,&un_client,now);','    probe_release(now);\n    ue_tick(&un_endpoint,&un_client,now);')
    path.write_text(s)
(root/'frog_network_probe.inc').write_text(Path(__file__).with_name('network_probe.inc').read_text())
(root/'cu_esp_uzenet.c').touch()
print('Installed UDP probe in',root)
