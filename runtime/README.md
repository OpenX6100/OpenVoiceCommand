# OpenVoiceCommand runtime

What the Buildroot package `openvoicecommand` installs to
`/usr/share/openvoicecommand` (a package in `/mnt/openvoicecommand` on the
card is used instead when present). The GUI starts `bin/ovcd` through
`lib/ld-linux-armhf.so.3` with `--library-path lib`, since the radio's own
C library is not glibc and Vosk needs glibc.

| Path | What | Licence |
|---|---|---|
| `bin/ovcd` | OpenVoiceCommand, built from `src/` by `tools/build.sh` | GPL-3.0-or-later, `COPYING` |
| `lib/libvosk.so` | Vosk 0.3.45 (PyPI wheel, linux_armv7l) | Apache-2.0, `licenses/Apache-2.0` |
| `lib/ld-linux-armhf.so.3`, `libc.so.6`, `libm.so.6`, `libdl.so.2`, `libpthread.so.0` | GNU C Library 2.39 (Ubuntu 24.04, libc6-armhf-cross 2.39-0ubuntu8cross1) | LGPL-2.1+, `licenses/glibc.copyright` |
| `lib/libstdc++.so.6`, `libgcc_s.so.1`, `libatomic.so.1` | GCC runtime (Ubuntu 24.04 cross toolchain) | GPL-3.0 with the GCC Runtime Library Exception, `licenses/*.copyright` |
| `model/` | vosk-model-small-en-us-0.15 (alphacephei.com/vosk/models), without `graph/Gr.fst`; `graph/words.txt` written by `tools/fst_words.py` | Apache-2.0 |

The sources of glibc and the GCC runtime are those of the Ubuntu 24.04
packages `cross-toolchain-base` and `gcc-14-cross`
(https://launchpad.net/ubuntu/+source/cross-toolchain-base,
https://launchpad.net/ubuntu/+source/gcc-14-cross).

Rebuild `bin/` and `lib/` with `tools/build.sh`.
