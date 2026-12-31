#!/bin/bash
# Makes web/toolchain/ and web/tools/ on Ubuntu 24.04: web/src/toolchain.sh WORKFOLDER. Takes about an hour with four processor cores. Only needed to change the compiler itself.
# apt install git gcc g++ make bison flex texinfo xz-utils python3-pip gcc-sh-elf gcc-m68k-linux-gnu, with deb-src lines switched on
set -e; HERE=$(cd "$(dirname "$0")/.." && pwd); mkdir -p "$1"; cd "$1"; W=$PWD; P=$W/lib; mkdir -p $P/include $P/lib
git clone --depth 1 https://github.com/emscripten-core/emsdk; ./emsdk/emsdk install 7.0.5; ./emsdk/emsdk activate 7.0.5; . emsdk/emsdk_env.sh
for v in 13.2.0 13.3.0; do git clone --depth 1 -b releases/gcc-$v https://github.com/gcc-mirror/gcc gcc-$v; done
apt-get source --download-only gmp mpfr4 mpclib3; apt-get download binutils-source; dpkg-deb -x binutils-source_2.42*.deb b; tar xf b/usr/src/binutils/binutils-2.42.tar.xz
tar xf gmp_6.3.0+dfsg.orig.tar.xz; tar xf mpfr4_4.2.1.orig.tar.xz; tar xf mpclib3_1.3.1.orig.tar.gz
B="--build=x86_64-linux-gnu"; H="--host=wasm32-unknown-emscripten"; export CFLAGS=-O2 CC_FOR_BUILD=gcc CXX_FOR_BUILD=g++
mkdir -p gmp-6.3.0+dfsg/doc; echo 'all install:' > gmp-6.3.0+dfsg/doc/Makefile.in
(cd gmp-6.3.0+dfsg; emconfigure ./configure --host=none $B --disable-shared --disable-assembly --prefix=$P; emmake make -j4; emmake make install)
(cd mpfr-4.2.1; emconfigure ./configure $H $B --disable-shared --with-gmp=$P --prefix=$P; emmake make -j4 -C src install)
(cd mpc-1.3.1; emconfigure ./configure $H $B --disable-shared --with-gmp=$P --with-mpfr=$P --prefix=$P; emmake make -j4 -C src install; cp src/mpc.h $P/include/)
export ac_cv_func_psignal=yes ac_cv_func_strsignal=yes ac_cv_have_decl_basename=yes libiberty_cv_var_sys_siglist=no
F="-O2 -sMODULARIZE -sEXPORT_NAME=Tool -sINVOKE_RUN=0 -sEXPORTED_RUNTIME_METHODS=FS,callMain -sENVIRONMENT=web,worker,node -sALLOW_MEMORY_GROWTH -sFORCE_FILESYSTEM"
for t in "sh sh-elf 13.2.0" "m68k m68k-linux-gnu 13.3.0"; do set -- $t
  mkdir -p gcc-$1 bin-$1 out
  (cd gcc-$1; export CXXFLAGS="-O2 -fno-exceptions -fno-rtti" LDFLAGS="-sALLOW_MEMORY_GROWTH -sMAXIMUM_MEMORY=4GB -sSTACK_SIZE=64MB -sINITIAL_MEMORY=256MB"
   emconfigure ../gcc-$3/configure $B $H --target=$2 --disable-nls --disable-lto --disable-plugin --disable-libcc1 --disable-werror --disable-bootstrap --enable-checking=release --enable-languages=c \
    --without-isl --without-zstd --with-newlib --without-headers --disable-shared --with-stage1-ldflags= --with-stage1-libs= --with-gcc-major-version-only --with-gmp=$P --with-mpfr=$P --with-mpc=$P
   emmake make -j4 all-gcc || true; emmake make -C gcc -j4 cc1 | tee cc1.log)                  # gcov-tool does not link here, and is not needed
  # the same link again, as a module that a page can load
  python3 - gcc-$1/cc1.log "$F -sMAXIMUM_MEMORY=4GB -sSTACK_SIZE=64MB -sINITIAL_MEMORY=256MB" $W/out/$1-cc1.js > out/$1-cc1.sh <<'P'
import re, sys
l = [x for x in open(sys.argv[1]).read().replace("\\\n", " ").split("\n") if " -o cc1 " in x and "em++" in x][-1]
print(re.sub(r"-s[A-Z_]+(=\S+)?", "", l).replace(" -o cc1 ", f" {sys.argv[2]} -o {sys.argv[3]} "))
P
  (cd gcc-$1/gcc; bash $W/out/$1-cc1.sh)
  (cd bin-$1; LDFLAGS="-sALLOW_MEMORY_GROWTH -sSTACK_SIZE=8MB" emconfigure ../binutils-2.42/configure $B $H --target=$2 --disable-nls --disable-werror --disable-gdb --disable-gprof --disable-gprofng --disable-gold \
    --disable-plugins --disable-shared --without-zstd --disable-sim --disable-readline --disable-libdecnumber; emmake make -j4 all-gas all-ld
   for q in "gas as-new as" "ld ld-new ld"; do set -- $q $1; (cd $1; rm -f $2; emmake make $2 V=1 -n | grep -- "-o $2" | tail -1 | sed "s# -o $2 # $F -sSTACK_SIZE=8MB -o $W/out/$4-$3.js #; s/^libtool: link: //" > $W/out/$4-$3.sh; bash $W/out/$4-$3.sh); done)
done
for f in out/*.wasm; do n=$(basename $f); gzip -9nc $f > $HERE/toolchain/$n.gz; cp ${f%.wasm}.js $HERE/toolchain/; done
cp $(sh-elf-gcc -m2 -mb -print-libgcc-file-name) $HERE/toolchain/sh-libgcc.a; cp $(m68k-linux-gnu-gcc -m68000 -print-libgcc-file-name) $HERE/toolchain/m68k-libgcc.a

# the disassemblers and the packer
pip download --no-binary :all: --no-deps capstone==5.0.9 z80==1.2.0; tar xzf capstone-5.0.9.tar.gz; tar xzf z80-1.2.0.tar.gz; C=capstone-5.0.9/src; mkdir -p small
G="-O2 -DCAPSTONE_HAS_M68K -DCAPSTONE_USE_SYS_DYN_MEM -I$C/include -Iz80-1.2.0"
for f in $C/{cs,utils,Mapping,SStream,MCInst,MCInstrDesc,MCRegisterInfo}.c $C/arch/M68K/*.c; do emcc $G -c $f -o small/$(basename $f).o; done
em++ -std=c++17 $G $HERE/src/small.cpp small/*.o -o $HERE/tools/small.js -sMODULARIZE -sEXPORT_NAME=Small -sALLOW_MEMORY_GROWTH -sENVIRONMENT=web,worker,node -sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAP32,UTF8ToString -sEXPORTED_FUNCTIONS=_malloc,_free
