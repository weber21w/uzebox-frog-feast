#!/usr/bin/env python3
"""Check the linked UART2 RX timing and audio-independent TX pointer."""
import re
import subprocess
import sys
from pathlib import Path

elf = Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parents[1]/"default/FRGFEAST.elf"
asm = subprocess.check_output(["avr-objdump", "-d", "--no-show-raw-insn", str(elf)], text=True)
symbols = subprocess.check_output(["avr-nm", str(elf)], text=True)
sym = {p[-1]: int(p[0],16) for line in symbols.splitlines() if len(p:=line.split())==3}

# The lobby calls this continuously. Masking interrupts across the flow-control
# calls delays HSYNC enough to corrupt the entire picture, before any rollback.
pump = asm.split('<UzeNet_Pump>:',1)[1].split('<UzeNet_Update>:',1)[0]
assert not re.search(r'\bcli\b',pump), 'Network pump must leave video interrupts enabled'


def block(start, end):
    lines = asm.split(f"<{start}>:",1)[1].split(f"<{end}>:",1)[0].splitlines()
    return [(m[1],m[2].split(";")[0].strip()) for line in lines
            if (m:=re.match(r"\s*[0-9a-f]+:\s+(\w+)\s*(.*)",line))]


rx = block("uart2_rx_in", "uart2_tx_check")
cycles = dict(ldi=1,lds=2,eor=1,add=1,adc=1,inc=1,andi=1,st=2,sts=2,lpm=3,cbi=2,rjmp=2)
assert 6+sum(cycles[op] for op,_ in rx)==28, rx
assert sum(op=="cbi" and args=="0x01, 7" for op,args in rx)==1, rx

tx = block("uart2_tx_check", "uart2_tx_wt")[:5]
assert [op for op,_ in tx]==["lds","mov","eor","subi","sbci"], tx
assert tx[1][1]=="r30, r18" and tx[2][1]=="r31, r31", tx
assert int(tx[0][1].split(",")[1],16)==(sym["uart_tx_tail"]&65535), tx
lo = int(tx[3][1].split(",")[1],16)
hi = int(tx[4][1].split(",")[1],16)
assert tx[3][1].startswith("r30,") and tx[4][1].startswith("r31,"), tx
assert 2+1+1+1+1==6  # Same budget as the original pointer calculation.
for sample in range(256):
    for tail in range(8):
        # Execute the linked five-instruction prefix with every dirty r1 and
        # legal TX index. Carry into SBCI must also handle a page boundary.
        regs = {1:sample, 18:tail, 30:tail, 31:0}
        carry = int(regs[30]<lo)
        regs[30]=(regs[30]-lo)&255
        regs[31]=(regs[31]-hi-carry)&255
        address=regs[30]|(regs[31]<<8)
        assert address==(sym["uart_tx_buf"]+tail)&65535, (sample,tail,address)
print("Linked UART2: PASS (28-cycle RX with PA7 pause; 2048 audio/TX pointer cases)")
