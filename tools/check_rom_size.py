"""Never publish packrom's silently truncated >60 KiB image."""
import subprocess
import sys
sizes=subprocess.check_output(['avr-size',sys.argv[1]],text=True).splitlines()[1].split()
used=int(sizes[0])+int(sizes[1])
if used>61440:
    raise SystemExit(f'ROM uses {used} bytes, {used-61440} over the bootloader limit')
