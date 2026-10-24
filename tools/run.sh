#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Krzysztof Myszkowski SP2KMO
# Part of OpenX6100 (github.com/OpenX6100)
#
# OpenVoiceCommand: vosk_test with its own C library (the radio's system uses a different
# one): the loader in lib/ starts the program and looks only in lib/.
D=$(cd "$(dirname "$0")" && pwd)
exec "$D/lib/ld-linux-armhf.so.3" --library-path "$D/lib" "$D/bin/vosk_test" "$@"
