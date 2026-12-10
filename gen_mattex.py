#!/usr/bin/env python3
"""Genera src/mattex.h: per ogni materiale GLB, gli indici texture (o -1).
Raylib carica solo ALBEDO/EMISSION; qui registriamo l'indice della texture
GLB (0-17) per albedo, emissive e normal, cosí nel C usiamo i NOSTRI
Texture2D (le 18 PNG in assets/textures, convertite in RGB)."""
import struct, json

glb = open('C:/Progetti/A tempo perso/bmw m4/assets/bmw_m4.glb', 'rb').read()
off = 12
clen, ctype = struct.unpack('<I4s', glb[off:off+8])
js = json.loads(glb[off+8:off+8+clen].decode('utf-8'))

mats = js['materials']
lines = []
lines.append('// GENERATO DA gen_mattex.py - NON MODIFICARE A MANO')
lines.append('// Indici texture GLB (0-17) per albedo/emissive/normal di ogni materiale')
lines.append('#pragma once')
lines.append('')
lines.append('typedef struct { int texAlbedo, texEmissive, texNormal; } GTex;')
lines.append('')
lines.append('#define NTX 18')
lines.append('static const GTex GTEX[%d] = {' % len(mats))

for i, m in enumerate(mats):
    pbr = m.get('pbrMetallicRoughness') or {}
    def tidx(d):
        ref = d.get('index')
        return -1 if ref is None else int(ref)
    ta = tidx(pbr.get('baseColorTexture') or {})
    te = tidx(m.get('emissiveTexture') or {})
    tn = tidx(m.get('normalTexture') or {})
    lines.append('    { %d, %d, %d }, /* %s */' % (ta, te, tn, m.get('name','?')))
lines.append('};')

with open('C:/Progetti/A tempo perso/bmw m4/src/mattex.h', 'w') as f:
    f.write('\n'.join(lines) + '\n')
print('OK: %d materiali -> src/mattex.h' % len(mats))
