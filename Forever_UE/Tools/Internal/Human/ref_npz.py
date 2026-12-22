# 第二步(bpy)：把 dump_reference.py 导出的 FBX 转成 make_human.py 用的 npz(顶点、三角形、每个顶点对每根骨骼的权重)。
#   ../bpy_env/Scripts/python.exe ref_npz.py
# 顺带核对坐标：Blender 里骨骼头的位置应当等于 JSON 全局位置的 (x, -y, z)/100(建模空间 M)。
import json
import os

import bpy
import numpy as np

D = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "Saved", "Human", "ref"))
for name in ("SKM_Manny_Simple", "SKM_Quinn_Simple"):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    info = json.load(open(D + "/" + name + ".json"))
    bpy.ops.import_scene.fbx(filepath=D + "/" + name + ".fbx", automatic_bone_orientation=False)
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    err = 0.0
    for b in info["bones"]:
        if b["name"] not in arm.data.bones:          # 根骨骼被导入器当成了骨架物体本身
            continue
        t = b["global"]["t"]
        h = arm.matrix_world @ arm.data.bones[b["name"]].head_local
        err = max(err, abs(h.x - t[0] / 100) + abs(h.y + t[1] / 100) + abs(h.z - t[2] / 100))
    lod0 = max(meshes, key=lambda o: len(o.data.vertices))
    me = lod0.data
    n = len(me.vertices)
    v = np.empty(n * 3, np.float32)
    me.vertices.foreach_get("co", v)
    mw = np.array(lod0.matrix_world)
    v = v.reshape(-1, 3) @ mw[:3, :3].T + mw[:3, 3]
    me.calc_loop_triangles()
    tri = np.empty(len(me.loop_triangles) * 3, np.int32)
    me.loop_triangles.foreach_get("vertices", tri)
    groups = [g.name for g in lod0.vertex_groups]
    bones = [b["name"] for b in info["bones"]]
    W = np.zeros((n, len(bones)), np.float32)
    for vert in me.vertices:
        for g in vert.groups:
            W[vert.index, bones.index(groups[g.group])] = g.weight
    np.savez_compressed(D + "/" + name + ".npz", v=v, tri=tri.reshape(-1, 3), W=W)
    print(name, "lods", sorted((len(o.data.polygons) for o in meshes), reverse=True), "bone pos err %.5f m" % err, "verts", n)
