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
codes={ch:ord(ch) for ch in text}
p=root/'headless/vulkan_hud.frag'
s=p.read_text()
line="if(row==0&&x>441.){ switch(i){"+''.join(f'case {k}:word={codes[ch]}u;break;' for k,ch in enumerate(text))+"} }"
def replace(s,pattern,value):
    r,n=re.subn(pattern,value,s)
    if n!=1:
        sys.exit("Menu shader layout changed. Review before updating.")
    return r
new=replace(s,r'if\(row==0&&x>441\.\)\{ switch\(i\)\{[^}]*\} \}',line)
new=replace(new,r'left=766\.-float\(\d+\)\*14\.;',f'left=766.-float({len(text)})*14.;')
if new!=s:
    if sys.argv[1:]!=['--write']:
        sys.exit("Stale menu version. Use --write and revalidate shader.")
    p.write_text(new)
print(text)
