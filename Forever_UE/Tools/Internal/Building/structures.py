# 每族模板的结构表，tag_layouts.py 用。一块完整的矩形体量=一个结构=一种外墙材质，材质只在结构边上换。
#   prefix      模板名前缀；suffix=去掉前缀剩下的部分
#   sizes       验证用的楼体尺寸(地图单位，1=10米)：切线顺序和结构归属在这些尺寸下都要成立
#   structures  [(结构名, 矩形, [只用于这些suffix])]，从上往下先匹配到的算。矩形=layout的8个数，或 "T0+E0"(这几个元素的外包矩形)
#   spaces      {suffix或"*": {"元素...": 空间}}，没写的按类型取默认(room/corridor/stair/elevator/garage)
#               roof/terrace/stall/yard/open 是露天或敞开的空间
#   voids       {suffix: [(矩形, 空间)]}：室内空洞(中庭、楼梯井上空)，没有元素、但不是室外
#   courts      中间有露天天井的suffix(不报“内部空洞”)
#   below       {suffix: [它下面可能是哪几层的suffix]}：判断楼板的底面、顶面会不会被看见
#   door        房间门的标签：home(住宅)、office(办公)，缺省 room
#   keep_doors  不重打门洞标签(别墅的门是按户型手工定的)
#   indoor      自动判成室外、其实是室内的元素
#   pillars     四面有墙的小走廊是柱子，用这个结构名
#   fascia      天花板外露的侧边用这个结构名(棚子的檐口)
#   ground      整族都是地面层(默认只有fg*和别墅的_f1)
#   garage      名字不以p开头、但整层是车库/地下的suffix
#   open_floor  露天处没有标签的地面用什么标签(缺省pavement)
FULL = [0, 0, 0, 0, 1, 0, 1, 0]
LEFT, RIGHT = [0, 0, 0, 0, 0.5, 0, 1, 0], [0.5, 0, 0, 0, 1, 0, 1, 0]


def _box(x0, y0, x1, y1):
    return [x0, 0, y0, 0, x1, 0, y1, 0]


def _floors(villa):
    return tuple("%s_f%d" % (villa, n) for n in range(1, 5))


FAMILIES = [
    # ------------------------------------------------------------------ 高密度住宅
    dict(prefix="preset_residence_wing_", door="home", below={"fl+-": ["fg+-"], "fu+-": ["fl+-", "fu+-"], "fr+-": ["fu+-"], "fr": ["fr+-"]}, sizes=[(9.5, 4), (7, 4), (12, 4)],
         structures=[("gate", [0.4, -0.4, 0, 0, 0.6, 0.4, 0.3, 0], ("fg+-", "fl+-")),     # 一二层凸出的门厅
                     ("top", FULL, ("fr+-", "fr-", "fr")),                                # 退台的顶层和屋面
                     ("center", [0.4, -0.4, 0, 0, 0.6, 0.4, 1, 0]),
                     ("wing", FULL)],
         spaces={"fr": {"S0": "roof", "C0 C1": "stair"}, "fg+-": {"C0 C2 C3 C4 C7": "lobby"}, "fr+-": {"C4 C5": "stair"}}),
    dict(prefix="preset_residence_twin_", door="home", below={"fl+-": ["fg+-"], "fo+-": ["fl+-", "fe+-"], "fe+-": ["fo+-"], "fr": ["fo+-", "fe+-"]}, sizes=[(10, 6), (11.8, 4), (8, 4)],
         structures=[("podium", FULL, ("fg+-", "fl+-", "pg+")),
                     ("bridge", [0.4, 0, 0, 0, 0.6, 0, 1, 0]), ("west", LEFT), ("east", RIGHT)],
         spaces={"fr": {"S0 S1": "roof", "C0 C1": "stair"}, "fg+-": {"C1 C2 C4": "lobby"}, "fe+-": {"C2": "terrace"}}),
    dict(prefix="preset_residence_array_", door="home", below={"fg+-": ["pg+-"], "fu+-": ["fg+-", "fu+-"], "fr": ["fu+-"]}, sizes=[(10, 4), (7, 4), (12, 4)],
         structures=[("tower", "E0+T0+C2", ("fg+-", "fu+-")), ("tower", "E1+T1+C3", ("fg+-", "fu+-")), ("tower", [0, 0, 0.8, 0, 1, 0, 1, 0]),
                     ("balcony", [0, 0, 0, 0, 1, 0, 0.1, 0]), ("base", FULL, ("fg+-",)), ("main", FULL)],
         spaces={"fr": {"S0": "roof", "C0 C1": "stair"}, "*": {"S4 S5 S6 S7": "balcony"}, "fg+-": {"C0 C1 C2 C3": "lobby"}}),
    dict(prefix="preset_residence_array2_", door="home", below={"fg+-": ["pg+-"], "fu+-": ["fg+-", "fu+-"], "fr": ["fu+-"]}, sizes=[(17, 4), (20, 4)],
         structures=[("tower", "E0+T0+C2", ("fg+-", "fu+-")), ("tower", "E1+T1+C3", ("fg+-", "fu+-")), ("tower", "E2+T2+C7", ("fg+-",)), ("tower", "E3+T3+C8", ("fg+-",)), ("tower", "E2+T2+C6", ("fu+-",)), ("tower", "E3+T3+C7", ("fu+-",)),
                     ("tower", [0, 0, 0.8, 0, 1, 0, 1, 0]),
                     ("balcony", [0, 0, 0, 0, 1, 0, 0.1, 0]), ("base", FULL, ("fg+-",)), ("main", FULL)],
         spaces={"fr": {"S0": "roof", "C0 C1 C2 C3": "stair"}, "*": {"S4 S5 S6 S7 S12 S13 S14 S15": "balcony"}, "fg+-": {"C0 C1 C2 C3 C5 C6 C7 C8": "lobby"}}),
    # ------------------------------------------------------------------ 中密度住宅
    dict(prefix="preset_residence_side_", door="home", below={"fu+-": ["fg+", "fu+-"], "fr": ["fu+-"]}, sizes=[(8, 3), (5.5, 3), (11, 3)],
         structures=[("elevator", [0, 0, 0.9, 0, 1, 0, 1, 0]), ("gate", [0.2, 0, 0, 0, 0.3, 0, 0.9, 0], ("fg+", "fu+-", "fu-")), ("gate", [0.7, 0, 0, 0, 0.8, 0, 0.9, 0], ("fg+", "fu+-", "fu-")), ("main", FULL)],
         voids={"fu-": [([0.25, 0, 0.3, 0, 0.3, 0, 0.7, 0], "stair"), ([0.7, 0, 0.3, 0, 0.75, 0, 0.7, 0], "stair")]},
         spaces={"fr": {"S0": "roof", "C0 C1": "stair"}, "fg+": {"C0 C1": "lobby"}}),
    dict(prefix="preset_residence_side2_", door="home", below={"fu+-": ["fg+", "fu+-"], "fr": ["fu+-"]}, sizes=[(14.5, 3), (18, 3)],
         structures=[("elevator", [0, 0, 0.9, 0, 1, 0, 1, 0])] + [("gate", [x, 0, 0, 0, x + 0.05, 0, 0.9, 0], ("fg+", "fu+-", "fu-")) for x in (0.1, 0.35, 0.6, 0.85)] + [("main", FULL)],
         voids={"fu-": [([x, 0, 0.3, 0, x + 0.025, 0, 0.7, 0], "stair") for x in (0.125, 0.35, 0.625, 0.85)]},
         spaces={"fr": {"S0": "roof", "C0 C1 C2 C3": "stair"}, "fg+": {"C0 C1 C5 C6": "lobby"}}),
    dict(prefix="preset_residence_nshape_", door="home", below={"fg+-": ["bg+"], "fu+-": ["fg+-", "fu+-"], "fr": ["fu+-"]}, sizes=[(8, 6), (15.5, 5.3), (6, 6)],
         structures=[("porch", [0.4, 0, 0, 0, 0.6, 0, 0.1, 0]), ("stair", [0.4, 0, 0.3, 0.4, 0.6, 0, 0.3, 1.2]),
                     ("front", [0.2, 0, 0.1, 0, 0.8, 0, 0.3, 0.4]), ("wing", FULL)],
         spaces={"fr": {"S0 S1 S2 S3 S4": "roof", "C0": "stair"}, "fg+-": {"C4 C5 C6": "lobby"}}),
    # ------------------------------------------------------------------ 低密度住宅(八套别墅，模板里全是纯比例)
    dict(prefix="preset_villa_", keep_doors=True, below={v + "_f%d" % n: [v + "_f%d" % (n - 1)] for v in "abcdefgh" for n in (2, 3, 4) if n < 4 or v in "dg"}, sizes=[(1.8, 1.4), (1.4, 1.8), (2.4, 1.3)],
         structures=[("column", "C%d" % i, tuple(v + "_f1" for v in names)) for i, names in (
                         (4, "e"), (5, "acef"), (6, "acefh"), (7, "cfh"), (8, "cf"), (9, "cf"), (10, "cf"), (11, "f"))]
                    + [("porch", _box(0.38, 0.27, 0.77, 0.45), ("a_f1", "a_f2")), ("wing", _box(0, 0.14, 0.38, 0.95), _floors("a")),
                       ("wing", _box(0, 0.09, 0.29, 0.95), _floors("b")), ("wing", _box(0.71, 0.09, 1, 0.95), _floors("b")),
                       ("main", _box(0.32, 0.28, 0.68, 0.8), ("c_f3",)), ("box", _box(0, 0.2, 1, 0.7), ("c_f2", "c_f3")),
                       ("wing", _box(0.25, 0.5, 0.75, 0.92), _floors("d")),
                       ("porch", _box(0.43, 0.29, 0.71, 0.46), ("e_f1", "e_f2")), ("wing", _box(0, 0.12, 0.43, 0.92), _floors("e")),
                       ("main", _box(0.33, 0.24, 0.73, 0.49), ("f_f3",)), ("main", _box(0.33, 0.36, 0.48, 0.82), ("f_f2", "f_f3")), ("box", _box(0, 0.18, 1, 0.55), ("f_f2", "f_f3")),
                       ("wing", _box(0.03, 0.5, 0.3, 0.92), _floors("g")), ("wing", _box(0.7, 0.5, 0.97, 0.92), _floors("g")),
                       ("wing", _box(0, 0.12, 0.57, 0.5), _floors("h")), ("box", _box(0.14, 0.58, 0.43, 0.83), _floors("h"))]
                    + [("main", FULL)],
         spaces={"e_f1": {"S0": "garage"}, "f_f1": {"S0": "garage"}, "g_f1": {"S0": "garage"}, "h_f1": {"S0": "garage"},
                 "a_f2": {"C2": "terrace"}, "a_f3": {"C1 C2": "terrace", "C3": "stair"}, "b_f3": {"C1 C2": "terrace", "C3": "stair"},
                 "c_f3": {"C1 C2 C3": "terrace", "C4": "stair"}, "d_f2": {"C1": "terrace"}, "d_f3": {"C1": "terrace"}, "d_f4": {"C1": "terrace", "C2": "stair"},
                 "e_f2": {"C2": "terrace"}, "e_f3": {"C1 C2": "terrace", "C3": "stair"}, "f_f3": {"C3 C4 C5 C6": "terrace", "C7": "stair"},
                 "g_f3": {"C4 C5": "terrace"}, "g_f4": {"C2 C3": "terrace", "C4": "stair"}, "h_f3": {"C1 C2": "terrace", "C3": "stair"}}),
    # ------------------------------------------------------------------ 办公
    dict(prefix="preset_common_lshape_", door="office", below={"fu+-": ["fg+-", "fu+-"], "fr": ["fu+-"]}, courts=("fg+-", "fu+-", "fu-", "fr"), sizes=[(14.4, 8.9), (9, 9), (12, 15)],
         structures=[("canopy", "C15", ("fg+-",)), ("canopy", "C16", ("fg+-",)),
                     ("frame", [0, 0, 0, 0, 0, 3, 0, 0.1]), ("frame", [0, 0, 0, 0, 0, 0.1, 0, 3]), ("frame", [0, 2.9, 0, 0, 0, 3, 0, 0.3]), ("frame", [0, 0, 0, 2.9, 0, 0.3, 0, 3]),
                     ("frame", [0, 2.9, 0, 2.7, 0, 3, 0, 3]), ("frame", [0, 2.7, 0, 2.9, 0, 3, 0, 3]),
                     ("corner", [0, 0.3, 0, 0.3, 0, 2.7, 0, 2.7]), ("north", [0, 2.7, 0, 0, 1, 0, 0, 2.7]), ("west", [0, 0, 0, 2.7, 0, 2.7, 1, 0])],
         spaces={"fr": {"S0 S1 S2": "roof", "C10 C11": "stair", "C0 C1 C2 C3 C4 C5 C6 C7 C8 C9": "open"},
                 "fg+-": {"C5 C6 C7 C8 C9 C10 C11 C12 C13 C14 C15 C16": "open", "C0 C1 C2": "lobby"},
                 "fu+-": {"C5 C6 C7 C8 C9 C10 C11 C12 C13 C14": "open"}, "fu-": {"C5 C6 C7 C8 C9 C10 C11 C12 C13 C14": "open"}}),
    dict(prefix="preset_office_t_", door="office", below={"f2+-": ["fg+-"], "fu+-": ["f2+-", "fu+-"], "fr": ["fu+-"]}, sizes=[(6.8, 12.1), (6, 6), (10, 8)],
         structures=[("core", "C0+C1", ("fr",)), ("tower", FULL, ("fu+-", "fu-", "fr")), ("podium", FULL)],
         spaces={"fr": {"S0 S1": "roof", "C0 C1": "stair"}, "fg+-": {"C0 C1": "open", "C2 C3 C4 C5 C6 C7": "lobby"}, "f2+-": {"C0": "lobby"}}),
    dict(prefix="preset_common_tshape_", door="office", below={"fu+-": ["fg+-", "fg+", "fu+-"], "fr": ["fu+-"]}, sizes=[(14.3, 6.3), (8, 6), (12, 10)],
         structures=[("ramp", [0, 0, 0, 0, 0, 0.8, 0.1, 1.6], ("fg+-",)), ("ramp", [1, -0.8, 0, 0, 1, 0, 0.1, 1.6], ("fg+-",)),
                     ("front", [0, 0, 0, 0, 1, 0, 0.1, 1.2]), ("end", FULL)],
         spaces={"fr": {"S0 S1": "roof", "C0 C1": "stair"}, "fg+-": {"C3 C4": "open", "C0": "lobby"}, "fg+": {"C0": "lobby"}}),
    dict(prefix="preset_office_circle_", door="office", below={"fg+-": ["pg+"], "fu+-": ["fg+-"], "fr": ["fu+-"]}, courts=("fr", "fu+-", "fg+-"), sizes=[(15.7, 8), (8, 8), (12, 6)],
         structures=[("stair", [0.2, 0.4, 0.1, 0.4, 0.8, -0.4, 0.1, 1.2]), ("court", [0.1, 0.4, 0.1, 0.4, 0.9, -0.4, 0.9, 0]), ("gate", [0.2, 0.4, 0, 0, 0.8, -0.4, 0.1, 0.4], ("fg+-",)), ("outer", FULL)],
         spaces={"fr": {"S0 S1 S2 S3": "terrace", "C0 C1": "stair"}, "fg+-": {"S0 S1 C5": "lobby", "C8 C9": "open"}, "pg+": {"C0 C1": "open"}}),
    # ------------------------------------------------------------------ 商业
    dict(prefix="preset_commerce_mall_", below={"fg+-": ["bg+-"], "fu+-": ["fg+-", "fu+-"], "fr": ["fu+-"]}, sizes=[(11.4, 7.8), (9, 5), (16, 10)], garage=(),
         structures=[("tower", "T0+E0+E1+E2+E3"), ("tower", "T1+E4+E5+E6+E7"), ("tower", "T2+E8+E9+E10+E11"), ("tower", "C0", ("fr",)), ("tower", "C1", ("fr",)), ("tower", "C2", ("fr",)),
                     ("gate", "C3", ("fg+-",)), ("shop", FULL)],
         voids={"fu+-": [("C7+C10+C13+C15", "corridor"), ("C9+C12+C14+C15", "corridor")], "fu-": [("C7+C10+C13+C15", "corridor"), ("C9+C12+C14+C15", "corridor")]},
         spaces={"fr": {"S0": "roof", "C0 C1 C2": "stair"}, "fg+-": {"C3": "lobby", "C5 C6 C7 C8": "open"}, "bg+-": {"C16 C17": "garage"}}),
    dict(prefix="preset_commerce_twinlane_", below={"fu+-": ["fg+", "fu+-"], "fr": ["fu+-"]}, sizes=[(9.4, 8), (6, 6), (12, 8)],
         structures=[("gate", "C0", ("fg+",)), ("main", FULL)],
         spaces={"fr": {"S0": "roof", "C0 C1": "stair"}, "fg+": {"C0": "lobby"}}),
    dict(prefix="preset_commerce_terrace_", below={"fu+-": ["fg+"], "fu+": ["fu+-"], "fr": ["fu+"]}, sizes=[(8.6, 7.8), (7, 6), (10, 9)],
         structures=[("gate", "C0", ("fg+",)), ("first", FULL, ("fg+",)), ("first", "S0", ("fu+-",)), ("second", FULL, ("fu+-",)), ("second", "S0", ("fu+", "fu-")), ("third", FULL)],
         spaces={"fr": {"S0": "roof", "C0 C1": "stair"}, "fg+": {"C0": "lobby"}, "fu+-": {"S0": "terrace"}, "fu+": {"S0": "terrace"}}),
    dict(prefix="preset_commerce_stack_", below={"east_fu+-": ["fg+", "west_fu+-"], "west_fu+-": ["east_fu+-"], "east_fr": ["east_fu+-"], "west_fr": ["west_fu+-"]}, sizes=[(9, 7), (7, 6), (11, 9)],
         structures=[("gate", "C0", ("fg+",)), ("west", FULL, ("fg+",)),
                     ("west", "S0", ("east_fu+-", "east_fu-")), ("east", FULL, ("east_fu+-", "east_fu-", "east_fr")),
                     ("east", "S0", ("west_fu+-", "west_fu-")), ("west", FULL)],
         spaces={"east_fr": {"S0": "roof", "C0 C1": "stair"}, "west_fr": {"S0": "roof", "C0 C1": "stair"}, "fg+": {"C0": "lobby"}, "east_fu+-": {"S0": "terrace"}, "west_fu+-": {"S0": "terrace"}, "east_fu-": {"S0": "terrace"}, "west_fu-": {"S0": "terrace"}}),
    dict(prefix="preset_commerce_market_", sizes=[(8.2, 4.1), (5, 4), (9, 7)],
         structures=[("gate", "C0", ("fg-",)), ("hall", [0, 0, 0, 0, 1, 0, 0.75, 0], ("fg-",)), ("hall", "S0+C1", ("fg-",)), ("store", FULL)],
         spaces={"fg-": {"S0": "market", "R0": "warehouse", "C0": "lobby"}}),
    dict(prefix="preset_commerce_stalls_", sizes=[(13.8, 3.5)], structures=[("stall", FULL)], auto_outdoor=False, ground=True, pillars="pillar", fascia="canopy",
         spaces={"*": {" ".join("S%d" % i for i in range(24)): "stall", " ".join("C%d" % i for i in range(60)): "open"}}),
    # ------------------------------------------------------------------ 工业
    dict(prefix="preset_farm_hut_", door="home", sizes=[(1, 0.8)], structures=[("hut", FULL)]),
    dict(prefix="preset_storage_solid_", sizes=[(10.5, 8), (5, 6)], structures=[("storage", FULL)], spaces={"fg": {"S0": "yard", "R0": "warehouse"}}),
    dict(prefix="preset_common_single_", sizes=[(13.5, 4.8), (6, 6)], structures=[("main", FULL)]),
    # ------------------------------------------------------------------ 交通
    dict(prefix="preset_station_train_", below={"fl+-": ["fg+"], "fu-": ["fl+-"], "depot_fu-": ["fl+-"]}, sizes=[(15.4, 6.4), (15, 7.5)], garage=("bg+",),
         structures=[("west", [0, 0, 0, 0, 0.2, 0, 1, 0], ("fg+", "fg-")), ("east", [0.8, 0, 0, 0, 1, 0, 1, 0], ("fg+", "fg-")),
                     ("north", [0, 0, 0, 0, 1, 0, 0.5, 0], ("fu-", "depot_fu-")), ("south", FULL, ("fu-", "depot_fu-")), ("hall", FULL)],
         spaces={"fg+": {"S1": "lobby", "S0": "market", "S5": "warehouse", "S2 S3 S4 C0 C1": "lobby"}, "fl+-": {"C0 C1 C2 C3 C4 C5 C6 C7 C8": "lobby"}, "fu-": {"S0 S1": "lobby"}, "depot_fu-": {"S0 S1": "lobby"}}),
    dict(prefix="preset_station_plane_", below={"fu-": ["fg+"]}, sizes=[(17.3, 11), (30, 15)],
         structures=[("west", [0, 0, 0, 0, 0.2, 0, 1, 0], ("fg+",)), ("east", [0.8, 0, 0, 0, 1, 0, 1, 0], ("fg+",)), ("lounge", FULL, ("fu-",)), ("main", FULL)],
         spaces={"fg+": {"S0 S1": "hangar", "S4 S5 S6 S7 S8 S9 C2": "lobby"}, "fu-": {"S0 S1 C0 C1 C2 C3": "lobby"}}),
    dict(prefix="preset_station_ship_", sizes=[(13.8, 7.3), (10, 8)],
         structures=[("base", FULL, ("bg",)), ("port", FULL)],
         spaces={"fg": {"S0 S1 S3": "lobby", "S2": "market", "S4": "warehouse"}}, open_floor={"fg": "pier"}),
]
