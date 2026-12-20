#!/bin/sh
# Recompiles all SPU programs of the v1.00 EBOOT into port/generated/spu.
here=$(cd "$(dirname "$0")" && (pwd -W 2>/dev/null || pwd))
python "$here/spurecomp.py" "$here/../../../BCES00081/USRDIR/EBOOT.elf" "$here/../../generated/spu" "$@"
