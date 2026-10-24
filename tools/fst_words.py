#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Krzysztof Myszkowski SP2KMO
# Part of OpenX6100 (github.com/OpenX6100)
#
# OpenVoiceCommand: write the word list stored inside a Vosk/Kaldi Gr.fst as words.txt,
# so the model loads without Gr.fst (only the command grammar is used).
#
#   python3 fst_words.py graph/Gr.fst.off graph/words.txt
#
# Reads only the OpenFst header and its symbol tables, not the graph.

import struct
import sys

FST_MAGIC = 2125659606
SYMTAB_MAGIC = 2125658996
HAS_ISYMBOLS = 0x1
HAS_OSYMBOLS = 0x2


def i32(f):
    return struct.unpack('<i', f.read(4))[0]


def i64(f):
    return struct.unpack('<q', f.read(8))[0]


def string(f):
    n = i32(f)
    if n < 0 or n > 1 << 20:
        raise ValueError('bad string length %d' % n)
    return f.read(n).decode('utf-8')


def symbols(f):
    if i32(f) != SYMTAB_MAGIC:
        raise ValueError('no symbol table here')
    name = string(f)
    i64(f)                      # available key
    size = i64(f)
    table = []
    for _ in range(size):
        sym = string(f)
        key = i64(f)
        table.append((key, sym))
    return name, table


def main():
    if len(sys.argv) != 3:
        sys.exit('usage: fst_words.py Gr.fst words.txt')
    with open(sys.argv[1], 'rb') as f:
        if i32(f) != FST_MAGIC:
            sys.exit('not an OpenFst file: ' + sys.argv[1])
        fst_type = string(f)
        arc_type = string(f)
        i32(f)                  # version
        flags = i32(f)
        f.read(8)               # properties
        i64(f)                  # start state
        states = i64(f)
        i64(f)                  # arcs
        print('%s %s, %d states' % (fst_type, arc_type, states))
        isyms = osyms = None
        if flags & HAS_ISYMBOLS:
            isyms = symbols(f)
        if flags & HAS_OSYMBOLS:
            osyms = symbols(f)
    table = (osyms or isyms)
    if table is None:
        sys.exit('this Gr.fst carries no word list')
    name, words = table
    words.sort()
    if not words or words[0] != (0, '<eps>'):
        sys.exit('unexpected word list: first entry %r' % (words[:1],))
    with open(sys.argv[2], 'w', encoding='utf-8') as out:
        for key, sym in words:
            out.write('%s %d\n' % (sym, key))
    print('%d words written to %s (%s ... %s)' % (len(words), sys.argv[2],
                                                 words[1][1], words[-1][1]))


if __name__ == '__main__':
    main()
