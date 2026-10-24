#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Krzysztof Myszkowski SP2KMO
# Part of OpenX6100 (github.com/OpenX6100)
#
# OpenVoiceCommand: the phrases of cmds[] in src/ovc_commands.c, one a line, to check them
# against the model with vosk_test (words it lacks show as NOT IN MODEL).
#
#   python3 tools/phrases.py src/ovc_commands.c > commands_voice.txt

import re
import sys

src = open(sys.argv[1], encoding='utf-8').read()
start = src.index('cmds[]')
end = src.index('};', start)
seen = []
for p in re.findall(r'\{\s*"([^"]+)"\s*,', src[start:end]):
    if p not in seen:
        seen.append(p)
print('# The phrases the GUI listens for (ovc_commands.c), to check them with vosk_test.')
print('# Words marked NOT IN MODEL: the phrases with them cannot be heard.')
print()
for p in seen:
    print(p)


def array(name):
    a = src.index(name + '[]')
    return re.findall(r'"([^"]+)"', src[a:src.index('};', a)])


# grammar_json() adds "power" with a value (watts with and without the unit)
for v in array('power_w'):
    print('power ' + v)
    print('power %s %s' % (v, 'watt' if v == 'one' else 'watts'))
for v in array('power_mw'):
    print('power ' + v)
# grammar_json() adds the words of "frequency seven one five five [point five]"
for p in ['frequency', 'point'] + array('digits'):
    print(p)
