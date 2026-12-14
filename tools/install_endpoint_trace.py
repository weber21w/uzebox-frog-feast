"""Install bounded, metadata-only endpoint diagnostics in a private emulator."""
import argparse
from pathlib import Path

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('private_source', type=Path)
root = p.parse_args().private_source.resolve()
assert str(root).startswith('/tmp/'), 'Use a private emulator copy'
path = root / 'cu_esp_uzenet_net.inc'
s = path.read_text()
if 'FROG_ENDPOINT_TRACE' not in s:
    s = '''/* FROG_ENDPOINT_TRACE: no keys, certificates or packet payloads. */
#include <stdio.h>
static unsigned frog_trace_lines;
#define FT(...) do { if(frog_trace_lines++ < 2048) { fprintf(stderr,"FT ms=%u ",un_now()); fprintf(stderr,__VA_ARGS__); fputc('\\n',stderr); fflush(stderr); } } while(0)
''' + s
    replacements = {
        'uint8_t ue_start(const uint8_t p[19],uint32_t now) {':
        'uint8_t ue_start(const uint8_t p[19],uint32_t now) {\n    FT("start transparent=%u capture=%u inject=%u client=%u",un_transparent,un_capture,un_inject_count,un_client.state);',
        '    ue_command(&un_endpoint,&un_game,&un_client,p,n,un_now());return 1;':
        '    FT("command tag=%u op=%u length=%u client=%u frame=%u",n?p[0]:0,n>1?p[1]:0,n,un_client.state,un_endpoint.frame);\n    ue_command(&un_endpoint,&un_game,&un_client,p,n,un_now());\n    FT("command result awaiting=%u reply=%u length=%u",un_endpoint.awaiting,un_endpoint.reply[1],un_endpoint.reply_n);return 1;',
        'static void un_net_poll(void) {':
        'static void un_net_poll(void) {\n    static unsigned previous=~0u;\n    unsigned current=un_client.state | ((unsigned)un_client.error<<8) | ((unsigned)un_endpoint.awaiting<<16);\n    if(current!=previous){previous=current;FT("state client=%u error=%u awaiting=%u frame=%u",un_client.state,un_client.error,un_endpoint.awaiting,un_endpoint.frame);}',
        '        un_ticket_pending=false;':
        '        FT("ticket kind=%u status=%u client=%u",un_control[3],un_control[5],un_client.state);\n        un_ticket_pending=false;',
        '        if(sent>0 && sent<=un_inject_count){':
        '        FT("control send requested=%u sent=%d",un_inject_count,(int)sent);\n        if(sent>0 && sent<=un_inject_count){',
    }
    for old, new in replacements.items():
        assert s.count(old) == 1, old
        s = s.replace(old, new)
    path.write_text(s)
(root / 'cu_esp_uzenet.c').touch()
print('Installed bounded endpoint trace in', root)
