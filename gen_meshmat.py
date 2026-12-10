#!/usr/bin/env python3
"""Genera src/meshmat.h: per ogni primitiva GLB (in ordine), l'indice materiale.
Raylib crea 1 Mesh per primitiva GLB (nell'ordine in cui compaiono)."""
import struct, json

glb = open('C:/Progetti/A tempo perso/bmw m4/assets/bmw_m4.glb', 'rb').read()
off = 12
clen, ctype = struct.unpack('<I4s', glb[off:off+8])
js = json.loads(glb[off+8:off+8+clen].decode('utf-8'))

# Flatten primitives in glTF order; each primitive -> 1 raylib Mesh
mat_of_prim = []
mesh_names = []
node2mesh = {}
for mi, msh in enumerate(js.get('meshes', [])):
    for p in msh.get('primitives', []):
        mat_of_prim.append(p.get('material', 0))
        mesh_names.append(msh.get('name', f'mesh{mi}'))

# glTF render order: actually primitives are traversed per mesh, but nodes can
# reference meshes in any order. raylib loads model.meshes by iterating
# nodes->meshes->primitives. To be safe we follow NODE order.
node_to_mesh = []
for n in js.get('nodes', []):
    midx = n.get('mesh')
    if midx is not None:
        node_to_mesh.append(midx)

# build ordered list by nodes
mat_of_raylib_mesh = []
for nmidx in node_to_mesh:
    m = js['meshes'][nmidx]
    for p in m.get('primitives', []):
        mat_of_raylib_mesh.append(p.get('material', 0))

print('# MESH -> GLB material (in raylib load order, 1 Mesh per primitiva)')
print('# NMESH_GLB =', len(mat_of_raylib_mesh), '   NMESH_FLAT =', len(mat_of_prim))
hdr = 'static const int MESHMAT_GLB[%d] = {' % len(mat_of_raylib_mesh)
print(hdr + ''.join(str(x)+',' for x in mat_of_raylib_mesh))
print('};')
