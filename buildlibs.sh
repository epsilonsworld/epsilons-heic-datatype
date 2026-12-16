#!/bin/bash
# Builds libde265 1.0.15 and libheif 1.17.6 (with libheif-1.17.6-epm.patch applied) as static
# libraries for HEICDecode, WITHOUT -mlongcall: HEICDecode is small enough for direct branches,
# and calls through a register on every function call slowed decoding down.
#   buildlibs.sh <toolchain prefix> <cmake toolchain file> <libde265 source> <libheif source> <install prefix>
set -e
CROSS=$1; TC=$2; DE=$3; HE=$4; P=$5
export AMIGA_CROSS=$CROSS PATH=$CROSS/bin:$PATH
FL="-mcrt=clib4 -athread=native -Wno-ignored-attributes -I$CROSS/ppc-amigaos/SDK/local/common/include -I$CROSS/ppc-amigaos/SDK/local/clib4/include"
common=(-G Ninja -DCMAKE_TOOLCHAIN_FILE=$TC -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=$P
        -DBUILD_SHARED_LIBS=OFF -DCMAKE_POSITION_INDEPENDENT_CODE=OFF "-DCMAKE_C_FLAGS=$FL" "-DCMAKE_CXX_FLAGS=$FL")
B=$(mktemp -d)
cmake -S "$DE" -B $B/de "${common[@]}" -DENABLE_SDL=OFF -DENABLE_DECODER=OFF -DENABLE_ENCODER=OFF -DDISABLE_SSE=ON
ninja -C $B/de install
# libde265 copies overlapping memory with memcpy, which clib4's memcpy doesn't allow
ppc-amigaos-objcopy --redefine-sym memcpy=memmove $P/lib/libde265.a
cmake -S "$HE" -B $B/he "${common[@]}" -DWITH_LIBDE265=ON -DLIBDE265_INCLUDE_DIR=$P/include -DLIBDE265_LIBRARY=$P/lib/libde265.a \
  -DWITH_X265=OFF -DWITH_AOM_DECODER=OFF -DWITH_AOM_ENCODER=OFF -DWITH_DAV1D=OFF -DWITH_RAV1E=OFF -DWITH_SvtEnc=OFF \
  -DWITH_JPEG_DECODER=OFF -DWITH_JPEG_ENCODER=OFF -DWITH_OpenJPEG_DECODER=OFF -DWITH_OpenJPEG_ENCODER=OFF -DWITH_EXAMPLES=OFF \
  -DWITH_GDK_PIXBUF=OFF -DWITH_FFMPEG_DECODER=OFF -DBUILD_TESTING=OFF -DENABLE_PLUGIN_LOADING=OFF \
  -DWITH_UNCOMPRESSED_CODEC=OFF -DWITH_LIBSHARPYUV=OFF
ninja -C $B/he install
ppc-amigaos-objcopy --redefine-sym memcpy=memmove $P/lib/libheif.a
rm -rf $B
