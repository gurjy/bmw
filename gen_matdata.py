#!/usr/bin/env python3
"""Genera src/matdata.h: tabella C con i parametri PBR glTF di tutti i materiali della M4.
Leggi dal GLB (JSON chunk) i valori esatti: metallic/roughness/clearcoat/specular/emissive/alpha."""
import struct, json

glb = open('C:/Progetti/A tempo perso/bmw m4/assets/bmw_m4.glb', 'rb').read()
off = 12
clen, ctype = struct.unpack('<I4s', glb[off:off+8])
js = json.loads(glb[off+8:off+8+clen].decode('utf-8'))

mats = js['materials']
lines = []
lines.append('// GENERATO DA gen_matdata.py - NON MODIFICARE A MANO')
lines.append('// Parametri PBR glTF estratti da assets/bmw_m4.glb (57 materiali)')
lines.append('#pragma once')
lines.append('')
lines.append('typedef struct {')
lines.append('    float metallic, roughness;')
lines.append('    float clearcoat, clearcoatRough;')
lines.append('    float specFactor, emStrength;')
lines.append('    float emR, emG, emB;')
lines.append('    float baseR, baseG, baseB, baseA;   // baseColorFactor (default 1,1,1,1)')
lines.append('    int   blend;                        // 0=opaco, 1=blend (alphaMode BLEND)')
lines.append('} GMat;')
lines.append('')
lines.append('#define NMAT_GLB %d' % len(mats))
lines.append('static const GMat GLBMAT[%d] = {' % len(mats))

for i, m in enumerate(mats):
    pbr = m.get('pbrMetallicRoughness') or {}
    ext = m.get('extensions') or {}
    cc = ext.get('KHR_materials_clearcoat') or {}
    sp = ext.get('KHR_materials_specular') or {}
    es = ext.get('KHR_materials_emissive_strength') or {}

    metallic = pbr.get('metallicFactor', 1.0)     # default glTF: 1.0
    rough    = pbr.get('roughnessFactor', 1.0)    # default glTF: 1.0
    bcf      = pbr.get('baseColorFactor') or [1.0, 1.0, 1.0, 1.0]
    ccF      = cc.get('clearcoatFactor', 0.0)
    ccR      = cc.get('clearcoatRoughnessFactor', 0.0)
    spF      = sp.get('specularFactor', 1.0)
    scf      = sp.get('specularColorFactor') or [1, 1, 1]
    emf      = m.get('emissiveFactor') or [0, 0, 0]
    emS      = es.get('emissiveStrength', 1.0)
    blend    = 1 if m.get('alphaMode') == 'BLEND' else 0

    lines.append('    { %.6f, %.6f, %.6f, %.6f, %.6f, %.6f, %.6f, %.6f, %.6f, '
                 '%.6f, %.6f, %.6f, %.6f, %d }, /* %s */' % (
                 metallic, rough, ccF, ccR, spF, emS,
                 emf[0], emf[1], emf[2],
                 bcf[0], bcf[1], bcf[2], bcf[3], blend, m.get('name', '?')))

lines.append('};')

with open('C:/Progetti/A tempo perso/bmw m4/src/matdata.h', 'w') as f:
    f.write('\n'.join(lines) + '\n')

print('OK: %d materiali -> src/matdata.h' % len(mats))
