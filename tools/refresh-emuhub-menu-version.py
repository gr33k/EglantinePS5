#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the pause header, or regenerate with --write on a provider upgrade."""
import json, re, sys
from pathlib import Path
root=Path(__file__).resolve().parents[1]
version=json.loads((root/'sce_sys/param.json').read_text())['contentVersion']
if not re.fullmatch(r'[0-9]{2}\.[0-9]{3}\.[0-9]{3}',version):
    sys.exit("Unrecognised version format")
text='EGLANTINE '+version.removeprefix('0')
codes={'E': 1041284159, 'G': 1025279038, 'L': 1041269793, 'A': 589284910, 'N': 589092465, 'T': 138547359, 'I': 474091662, ' ': 0, '0': 4026531888, '1': 4026531889, '2': 4026531890, '3': 4026531891, '4': 4026531892, '5': 4026531893, '6': 4026531894, '7': 4026531895, '8': 4026531896, '9': 4026531897, '.': 4026531886}
p=root/'headless/vulkan_hud.frag'
s=p.read_text()
line="if(rightSide){ switch(i){"+''.join(f'case {k}:word={codes[ch]}u;break;' for k,ch in enumerate(text))+"} }"
def replace(s,pattern,value):
    r,n=re.subn(pattern,value,s)
    if n!=1:
        sys.exit("Menu shader layout changed. Review before updating.")
    return r
new=replace(s,r'if\(rightSide\)\{ switch\(i\)\{[^}]*\} \}',line)
new=replace(new,r'start=764\.-float\(\d+\)\*16\.;',f'start=764.-float({len(text)})*16.;')
if new!=s:
    if sys.argv[1:]!=['--write']:
        sys.exit("Stale menu version. Use --write and revalidate shader.")
    p.write_text(new)
print(text)
