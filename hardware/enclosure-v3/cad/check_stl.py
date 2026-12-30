"""Check print meshes for watertightness, manifold topology and intersections."""
from pathlib import Path
import sys
import types

import numpy as np
import trimesh as tm

sys.modules['open3d.ml'] = types.ModuleType('open3d.ml')
import open3d as o


def separated(a, b):
    # Open3D may flag nearly coplanar faces. Reject a candidate only when
    # projection onto an in-plane axis proves a positive gap (units: mm).
    for triangle in (a, b):
        edges = np.roll(triangle, -1, axis=0) - triangle
        normal = np.cross(edges[0], edges[1])
        axes = np.cross(normal, edges)
        axes /= np.linalg.norm(axes, axis=1)[:, None]
        x, y = a @ axes.T, b @ axes.T
        if (np.any(x.min(axis=0) > y.max(axis=0) + 1e-8) or
                np.any(y.min(axis=0) > x.max(axis=0) + 1e-8)):
            return True
    return False


def check(path):
    mesh = tm.load(path)
    assert mesh.is_volume and mesh.is_winding_consistent and mesh.is_watertight, path
    assert mesh.body_count == 1 and np.all(mesh.area_faces > 1e-9), path
    model = o.geometry.TriangleMesh(o.utility.Vector3dVector(mesh.vertices.copy()),
                                    o.utility.Vector3iVector(np.asarray(mesh.faces, np.int32)))
    assert model.is_vertex_manifold() and model.is_edge_manifold(False), path
    pairs = np.asarray(model.get_self_intersecting_triangles())
    for i, j in pairs:
        assert separated(mesh.triangles[i], mesh.triangles[j]), (path.name, i, j)
    print(path.name, mesh.extents.round(3), 'mm', round(mesh.volume / 1000, 3),
          'cm³ watertight 1 solid no-self-intersection', f'({len(pairs)} pairs rechecked)')


if __name__ == '__main__':
    if not __debug__:
        raise SystemExit('Checks require Python assertions enabled')
    files = sorted((Path(__file__).resolve().parents[1] / 'stl').glob('*.stl'))
    assert files, 'No STL files found'
    for path in files:
        check(path)
