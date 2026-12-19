#!/usr/bin/env python3
"""Embed a Lua file into a C header as a string (run by the build)."""
import sys
src, dst = sys.argv[1], sys.argv[2]
name = sys.argv[3] if len(sys.argv) > 3 else 'plugin_bootstrap_lua'
data = open(src, 'rb').read()
lines = ['/* generated from %s by tools/embed_lua.py - do not edit */' % src.split('/')[-1],
         'static const char %s[] = {' % name]
for i in range(0, len(data), 16):
    lines.append('    ' + ', '.join('0x%02x' % b for b in data[i:i + 16]) + ',')
lines.append('    0x00};')
open(dst, 'w').write('\n'.join(lines) + '\n')
