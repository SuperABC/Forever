# 重建楼梯网格 /Game/Asset/Building/Mesh/{Stair_Return, Stair_Line} 的几何(原地替换，资产路径/材质槽/Nanite设置不变)。
# 楼梯资产约定是边长100的单位立方体(x,y ∈ [-50,50]，z ∈ [0,100])，渲染时按layout里的楼梯矩形和层高缩放，开口在 y=-50 一侧。
#   Stair_Return(折返)：第一跑在 x>0 半边，从 y=-50 往里上到中间平台(z=50)；第二跑在 x<0 半边折返回 y=-50，顶面 z=100。
#                       简单碰撞=每块板一个Box。2026-12-06 每跑级数 5 -> 10(5m层高时一级从50cm降到25cm，角色才迈得上去)。
#   Stair_Line(直跑)：  整个宽度一跑到顶，20级，从 y=-50 上到 y=50。碰撞沿用"复杂碰撞当简单碰撞"。
#                       2026-12-06 修正：最后一级的板子原来伸到 y=55(整体长105)，裁到 y=50。
# 运行(先关掉编辑器)：
#   set STAIRS=Stair_Return,Stair_Line      可选，只重建其中一个就只写一个；不设=两个都重建
#   UnrealEditor-Cmd.exe <Forever.uproject绝对路径> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 STAIRBUILD，最后一行是 "done ok" 才算成功。
import os
import traceback

import unreal

DIR = "/Game/Asset/Building/Mesh/"
HALF = 50.0
RETURN_RISERS_PER_FLIGHT = 10   # 折返楼梯每跑的级数(原来是5)；两跑合计 2倍
RETURN_SLAB = 10.0              # 折返楼梯踏步板厚度(保持原来的10)
LINE_RISERS = 20                # 直跑楼梯的级数

eal = unreal.EditorAssetLibrary


def log(t): unreal.log_warning("STAIRBUILD " + str(t))


def return_boxes():
    """折返楼梯：[(x0, y0, z0, x1, y1, z1)]。踏面进深 = 一级高 = 50/每跑级数。"""
    n = RETURN_RISERS_PER_FLIGHT
    rise = 50.0 / n
    tread = 50.0 / n
    boxes = []
    # 第一跑(x>0)：n-1 级踏步，顶面 rise*k，踏面 y ∈ [-50+tread*(k-1), -50+tread*k]；板子往里多伸一个踏面，压在下一级底下。
    for k in range(1, n):
        top = rise * k
        boxes.append((0.0, -HALF + tread * (k - 1), max(0.0, top - RETURN_SLAB), HALF, -HALF + tread * (k + 1), top))
    # 中间平台：整个宽度，顶面 z=50，从第一跑最后一级的里沿一直到最里面。
    boxes.append((-HALF, -HALF + tread * (n - 1), 50.0 - RETURN_SLAB, HALF, HALF, 50.0))
    # 第二跑(x<0)：n 级，顶面 50+rise*k，踏面 y ∈ [-tread*k, -tread*(k-1)]，最后一级顶面 z=100 贴着开口。
    for k in range(1, n + 1):
        top = 50.0 + rise * k
        boxes.append((-HALF, max(-HALF, -tread * (k + 1)), top - RETURN_SLAB, 0.0, -tread * (k - 1), top))
    return boxes


def line_boxes():
    """直跑楼梯：每级一块板，厚=一级高，进深=两个踏面(后一半压在下一级底下)；最后一级没有下一级，裁到 y=50。"""
    n = LINE_RISERS
    rise = 100.0 / n
    tread = 100.0 / n
    return [(-HALF, -HALF + tread * (k - 1), rise * (k - 1), HALF, min(HALF, -HALF + tread * (k + 1)), rise * k) for k in range(1, n + 1)]


def rebuild(name, boxes, simple_boxes):
    path = DIR + name
    sm = eal.load_asset(path)
    if sm is None: raise RuntimeError("找不到 " + path)
    materials = sm.get_editor_property("static_materials")
    slots = [str(m.get_editor_property("material_slot_name")) for m in materials]
    b = sm.get_bounds()
    log("%s before: verts %d tris %d bounds y[%.1f, %.1f] z[%.1f, %.1f] slots %s" % (name, sm.get_num_vertices(0), sm.get_num_triangles(0),
        b.origin.y - b.box_extent.y, b.origin.y + b.box_extent.y, b.origin.z - b.box_extent.z, b.origin.z + b.box_extent.z, slots))

    desc = unreal.StaticMesh.create_static_mesh_description(sm)
    group = desc.create_polygon_group()
    if slots: desc.set_polygon_group_material_slot_name(group, slots[0])
    for (x0, y0, z0, x1, y1, z1) in boxes:
        # UStaticMeshDescription::CreateCube 的顶点是 (Center+HalfExtents)*(±1)，Center 不为0时得到的是以原点对称的盒子(引擎的坑)。
        # 所以先在原点建好，再把这8个顶点平移到位(+X、-X两个面正好覆盖全部8个顶点；平移不影响已算好的法线)。
        center = unreal.Vector((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)
        polygons = desc.create_cube(unreal.Vector(0, 0, 0), unreal.Vector((x1 - x0) / 2, (y1 - y0) / 2, (z1 - z0) / 2), group)
        moved = 0
        for polygon in polygons[:2]:
            for vertex in desc.get_polygon_vertices(polygon):
                desc.set_vertex_position(vertex, desc.get_vertex_position(vertex) + center)
                moved += 1
        if moved != 8: raise RuntimeError("create_cube返回的面不是预期的8个顶点: %d" % moved)
    sm.modify()
    sm.build_from_static_mesh_descriptions([desc], False, False)
    sm.set_editor_property("static_materials", materials)   # 槽名和已指定的材质原样放回

    if simple_boxes:   # 简单碰撞：每块板一个Box，和可见几何完全一致。不设的(Stair_Line)沿用资产原来的碰撞设置。
        body = sm.get_editor_property("body_setup")
        agg = body.get_editor_property("agg_geom")
        elems = []
        for (x0, y0, z0, x1, y1, z1) in boxes:
            e = unreal.KBoxElem()
            e.set_editor_property("center", unreal.Vector((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2))
            e.set_editor_property("x", x1 - x0); e.set_editor_property("y", y1 - y0); e.set_editor_property("z", z1 - z0)
            elems.append(e)
        agg.set_editor_property("box_elems", elems)
        agg.set_editor_property("convex_elems", [])
        body.modify()
        body.set_editor_property("agg_geom", agg)

    eal.save_asset(path, False)
    b = sm.get_bounds()
    log("%s after: boxes %d verts %d tris %d bounds x+-%.1f y[%.1f, %.1f] z[%.1f, %.1f] slots %s" % (
        name, len(boxes), sm.get_num_vertices(0), sm.get_num_triangles(0), b.box_extent.x, b.origin.y - b.box_extent.y, b.origin.y + b.box_extent.y,
        b.origin.z - b.box_extent.z, b.origin.z + b.box_extent.z, [str(m.get_editor_property("material_slot_name")) for m in sm.get_editor_property("static_materials")]))


def main():
    wanted = [s.strip() for s in os.environ.get("STAIRS", "Stair_Return,Stair_Line").split(",") if s.strip()]
    for name in wanted:
        if name == "Stair_Return": rebuild(name, return_boxes(), True)
        elif name == "Stair_Line": rebuild(name, line_boxes(), False)
        else: raise RuntimeError("不认识的楼梯: " + name)
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
