#!/bin/bash
# Cross-builds heic.datatype and HEICDecode for AmigaOS 4.1 FE.
# Set these first:
#   CROSS      classic toolchain prefix (AmigaLabs adtools, GCC 11, clib4)  e.g. /opt/adtools
#   SPECROSS   SPE toolchain prefix for the A1222 (GCC 8.5 e500/SPE, clib4 built SPE=yes); optional
#   SPECS      GCC specs file linking clib4epm.library (see below)
#   SPESPECS   the same for clib4epmspe.library; optional
#   ZLIB       a zlib source directory (for HEICIcon, built with newlib)
#   HEIF       prefix where libheif 1.17.6 (with the EPM patch) and libde265 1.0.15 are
#              installed for the classic toolchain (include/, lib/)
#   SPEHEIF    the same for the SPE toolchain
# Build both with buildlibs.sh (no -mlongcall): every call stays a direct
# branch, which makes decoding noticeably faster.
set -e
mkdir -p build
# plain C, no C library; not stripped with -s: AmigaOS needs the relocation sections
NOLIBC="-mcrt=newlib -O2 -msoft-float -fno-builtin -Wall -nostartfiles -nostdlib"
"$CROSS/bin/ppc-amigaos-gcc" $NOLIBC -o build/heic.datatype src/heic_dt.c -lgcc
"$CROSS/bin/ppc-amigaos-gcc" $NOLIBC -o build/CPUCheck src/cpucheck.c -lgcc
"$CROSS/bin/ppc-amigaos-gcc" $NOLIBC -o build/DefIconsHEIC src/deficonsheic.c -lgcc
# HEICIcon: newlib (always present on OS4), zlib compiled in; integer only, runs on every CPU
"$CROSS/bin/ppc-amigaos-gcc" -mcrt=newlib -O2 -I"$ZLIB" -o build/HEICIcon src/heicicon.c \
    "$ZLIB"/adler32.c "$ZLIB"/compress.c "$ZLIB"/crc32.c "$ZLIB"/deflate.c "$ZLIB"/inflate.c \
    "$ZLIB"/inffast.c "$ZLIB"/inftrees.c "$ZLIB"/trees.c "$ZLIB"/uncompr.c "$ZLIB"/zutil.c
"$CROSS/bin/ppc-amigaos-g++" -mcrt=clib4 -athread=native -O2 -I"$HEIF/include" -x c src/heicdecode.c -x none \
    -o build/HEICDecode ${SPECS:+-specs=$SPECS} "$HEIF/lib/libheif.a" "$HEIF/lib/libde265.a" -lpthread
"$CROSS/bin/ppc-amigaos-strip" build/HEICDecode
if [ -n "$SPECROSS" ]; then
    "$SPECROSS/bin/ppc-amigaos-g++" -mcrt=clib4 -athread=native -O2 -I"$SPEHEIF/include" -x c src/heicdecode.c -x none \
        -o build/HEICDecode.spe ${SPESPECS:+-specs=$SPESPECS} "$SPEHEIF/lib/libheif.a" "$SPEHEIF/lib/libde265.a" -lpthread
    "$SPECROSS/bin/ppc-amigaos-strip" build/HEICDecode.spe
fi
(cd build && python3 ../descriptors/mkdesc.py)
python3 installer/mkos4icon.py install build/Install.info
python3 installer/mkos4icon.py drawer build/EpsilonsHEICDatatype.info
python3 installer/mkos4icon.py readme build/ReadMe.info
ls -l build
