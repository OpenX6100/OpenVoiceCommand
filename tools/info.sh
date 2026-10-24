#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Krzysztof Myszkowski SP2KMO
# Part of OpenX6100 (github.com/OpenX6100)
#
# OpenVoiceCommand: what the radio has for a speech recogniser: memory,
# space, CPU.
echo "== memory";  free -m
echo "== space";   df -h /mnt / /tmp
echo "== mount";   mount | grep -E " /mnt | / "
echo "== kernel";  uname -r
echo "== cpu";     grep -c ^processor /proc/cpuinfo; grep -m1 -E "model name|Processor" /proc/cpuinfo
echo "== load";    cat /proc/loadavg
echo "== gui";     ps | grep -v grep | grep -E "x6100_gui|pulseaudio" 
echo "== libc";    ls /lib/ld-* /lib/libc.so* 2>/dev/null
echo "== msg";     ls -l /mnt/msg 2>/dev/null | tail -20
