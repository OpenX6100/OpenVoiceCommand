#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Krzysztof Myszkowski SP2KMO
# Part of OpenX6100 (github.com/OpenX6100)
#
# Builds OpenVoiceCommand for the X6100 (ARM, glibc): runtime/bin/ovcd,
# and copies the C and C++ libraries it runs with into runtime/lib. The
# Buildroot package then only installs runtime/ (the radio's own C library
# is not glibc). The test tools (vosk_test, run.sh, info.sh and the phrase
# list) go to build/, to copy to the radio by hand.
#
# Needs, on Ubuntu 24.04:
#   apt install gcc-arm-linux-gnueabihf g++-arm-linux-gnueabihf python3
# libvosk.so is in runtime/lib already (Vosk 0.3.45, the armv7 PyPI wheel);
# to take it from a wheel again, give the wheel as $1:
#   pip download vosk==0.3.45 --no-deps --platform linux_armv7l --only-binary=:all:
#
#   sh tools/build.sh [VOSK_WHEEL]

set -e
D=$(cd "$(dirname "$0")/.." && pwd)
OUT=$D/runtime
SYS=/usr/arm-linux-gnueabihf/lib
CC=arm-linux-gnueabihf-gcc

mkdir -p "$OUT/bin" "$OUT/lib"
if [ -n "$1" ]; then
    python3 -c "import zipfile,sys; open(sys.argv[2],'wb').write(zipfile.ZipFile(sys.argv[1]).read('vosk/libvosk.so'))" \
        "$1" "$OUT/lib/libvosk.so"
fi

$CC -O2 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -I"$D/src" "$D/src/ovcd.c" "$D/src/ovc_commands.c" \
    -L"$OUT/lib" -lvosk -lm -s -o "$OUT/bin/ovcd"
mkdir -p "$D/build/bin"
$CC -O2 -Wall -I"$D/src" -I"$D/tools" "$D/tools/vosk_test.c" -L"$OUT/lib" -lvosk -lm -s \
    -o "$D/build/bin/vosk_test"

for f in ld-linux-armhf.so.3 libc.so.6 libm.so.6 libdl.so.2 libpthread.so.0 \
         libstdc++.so.6 libgcc_s.so.1 libatomic.so.1; do
    cp -L "$SYS/$f" "$OUT/lib/"
done

cp "$D/tools/run.sh" "$D/tools/info.sh" "$D/build/"
python3 "$D/tools/phrases.py" "$D/src/ovc_commands.c" > "$D/build/commands_voice.txt"
echo "built: runtime/bin/ovcd, build/bin/vosk_test"
