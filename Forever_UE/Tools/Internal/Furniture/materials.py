# 家具材质实例表：名字 -> 贴图套 + 颜色和调节项。Blender预览(flib.py)和UE导入(import_furniture.py)读同一张表，两边公式相同：
#   BaseColor = T_D / mean * tint (mean只对中性套有意义，自带颜色的套mean=1，tint是乘色)
#   Roughness = ORM.g * rough + rough_add,  Metallic = ORM.b
# normal=法线强度(默认1)，wear=棱边磨损的强度(顶点色G)，emissive=自发光倍数，glass=不透明度(抖动镂空，仍走Nanite)。
# lamp=房间灯的灯罩，值是亮到1时的亮度(尼特)：主材质 M_RoomLamp，实际亮度再乘逐实例数据0(房间灯光组件写)。
# atlas=True的直接用图集UV，不平铺。


def hex3(h):
    return tuple(int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4))


M = {}


def mat(name, tex, tint="ffffff", **kw):
    M[name] = dict(tex=tex, tint=hex3(tint), **kw)


def family(tex, colors, **kw):
    for name, tint in colors.items():
        mat(name, tex, tint, **kw)


# ---- 木 ----
mat("Oak", "Oak")
mat("OakDark", "Oak", "b08a66")
mat("OakPale", "Birch", "f4ece0")
mat("Walnut", "Walnut")
mat("WalnutDark", "Walnut", "8c7a70")
mat("Birch", "Birch")
mat("Cherry", "Walnut", "e8a080")
mat("Ebony", "Walnut", "4a4440")
mat("Plank", "Plank")
mat("PlankGrey", "Plank", "c8ccd0")
mat("PlankDark", "Plank", "947a66")
mat("Plywood", "Birch", "e0cca8", rough_add=0.15)
# ---- 漆面柜门 ----
family("Lacquer", dict(LacWhite="ece9e2", LacCream="e2d4b4", LacBlue="3f5f86", LacSage="8a9c82", LacGrey="8f9296", LacCharcoal="34363a", LacBlack="161618",
                       LacRed="9c2a26", LacNavy="22304a", LacGreen="2f5a44", LacYellow="d8a72c", LacPink="d9a5a6", LacTaupe="a39383", LacOrange="c9682c"), wear=0.15)
# ---- 布 ----
family("Linen", dict(LinenWhite="e6e1d6", LinenBeige="c9b493", LinenGrey="8d9094", LinenBlue="4d6d92", LinenTeal="2f7476", LinenGreen="4f6f52", LinenRust="a2532f",
                     LinenMustard="c08f2c", LinenNavy="26344f", LinenPink="c78d90", LinenCharcoal="3a3c40", LinenRed="97302c",
                     Canvas="ddd3bd", CanvasRed="a33a30", CanvasGreen="2f6a4c", CanvasBlue="2e5f8c"))
family("Upholstery", dict(TweedGrey="7d8086", TweedBeige="b7a384", TweedTeal="35696c", TweedBlue="3f5d86", TweedBrown="6d4d36", TweedGreen="48624a", TweedCharcoal="3b3d42", TweedCream="d6c9b0"))
family("Velvet", dict(VelvetPlum="5a2f4e", VelvetGreen="25503f", VelvetMustard="ba8222", VelvetRed="7f1f26", VelvetNavy="1f2c4a", VelvetPink="b97c84", VelvetGrey="63666c", VelvetTeal="1f5a60"))
family("Cotton", dict(CottonWhite="eae7df", CottonBlue="8fa9c9", CottonPink="d9a7ad", CottonSage="9fb39a", CottonNavy="2f4064", CottonRose="b0566a", CottonTeal="2f7d80", CottonGrey="a3a6ab",
                      CottonCream="e0d3b8", CottonBlack="222328", CottonRed="a03030", CottonYellow="d8b24a", CottonDenim="3f5778", CottonKhaki="a08d68"))
family("Knit", dict(KnitCream="dccfb4", KnitGrey="8e9195", KnitRust="a6583a", KnitTeal="3c7477", KnitNavy="31405e"))
family("Carpet", dict(CarpetRed="7c2328", CarpetBlue="2c456e", CarpetOchre="a9773a", CarpetGreen="3f6247", CarpetCream="cfc2a4", CarpetGrey="74777c", CarpetDark="2e2f34"))
family("Leather", dict(LeatherBlack="1d1c1c", LeatherBrown="5c3520", LeatherTan="a2683a", LeatherCream="cfc0a2", LeatherRed="7a211d", LeatherGrey="5d5f63", LeatherWhite="dcd8cf", LeatherGreen="2f4a3c"))
family("Wicker", dict(Wicker="a5773f", WickerDark="5b3a22", WickerGrey="8f8a80"))
# ---- 金属 ----
family("Steel", dict(Steel="c9c9c6", SteelDark="6f7072", Brass="c79a4b", Copper="bd7450"))
mat("Alu", "Steel", "b4b6b8", rough_add=0.12)
mat("Chrome", "Chrome", "dcdde0")
mat("Gold", "Chrome", "d6a64c")
family("PaintMetal", dict(MetalBlack="18191b", MetalWhite="e2e3e1", MetalGrey="85888c", MetalDark="3a3c40", MetalBlue="22508a", MetalRed="a3231f", MetalGreen="2c6447", MetalYellow="dba31f",
                          MetalOrange="cf5f1d", MetalCream="d8cfb4", MetalMint="9cc4b2", MetalTeal="2c6f78"), wear=0.5)
mat("Galvanized", "Galvanized", "a8acae")
mat("CastIron", "CastIron", "2a2a2b")
mat("Rust", "Rust")
mat("Grille", "Grille", "b9bbbd")
mat("GrilleDark", "Grille", "2a2b2e")
# ---- 塑料/陶瓷/石/其他 ----
family("Plastic", dict(PlasticWhite="e6e6e2", PlasticBlack="17181a", PlasticGrey="84878b", PlasticDark="33353a", PlasticBlue="2360a8", PlasticRed="b32824", PlasticGreen="2f7d48",
                       PlasticYellow="e0b02a", PlasticOrange="d8681f", PlasticBeige="cfc4ab", Black="070708"))
family("Gloss", dict(GlossWhite="ecece8", GlossBlack="0e0f11", GlossRed="b01f1c", GlossBlue="1f5fa6", GlossCream="e4d8b6", GlossMint="a6cfbd", GlossGreen="3a7d4e", GlossYellow="e6b52e", Ceramic="f1f0ec"))
mat("Water", "Gloss", "5d8fa6", rough=0.35)
mat("Marble", "Marble")
mat("MarbleDark", "Marble", "4a4a4e")
family("Quartz", dict(Quartz="d9d4c8", QuartzDark="3b3c40", QuartzGrey="9a9a98"))
mat("Concrete", "Concrete")
mat("Terracotta", "Terracotta")
mat("Rubber", "Rubber", "1b1b1d")
mat("RubberGrey", "Rubber", "5a5c60")
mat("Cardboard", "Cardboard")
mat("Soil", "Soil")
family("Leaf", dict(Leaf="3c6b2c", LeafDark="244a22", LeafLight="6f9a44", LeafDry="8a7a44", Lettuce="6ea53a"))
family("Velvet", dict(FlowerRed="b8323c", FlowerPink="d98aa4", FlowerYellow="e0b63c", FlowerWhite="ece8e0"))
mat("Skin", "Lacquer", "d8cbb8")
mat("Solar", "Solar")
mat("Bread", "Leather", "b8752f")
mat("Meat", "Leather", "6f2a22")
mat("FruitOrange", "Leather", "d9781c")
for _n, _c in dict(Tomato="b82a1c", Cheese="e4a92c", FruitApple="a52a20", FruitGreen="7fa23a", FruitPurple="4a2348").items():
    mat(_n, "Gloss", _c, rough=1.8)
mat("Wax", "Lacquer", "f0ead8")
# ---- 图集/发光/玻璃 ----
for _n in ("Goods", "Books", "Posters", "Signs"):
    mat("Print" + _n, _n, atlas=True, rough=0.42)
mat("Screen", "Screens", atlas=True, rough=0.12, emissive=1.0)
mat("LightPanel", "Gloss", "fff4de", emissive=2.5)
mat("LightCool", "Gloss", "e6f2ff", emissive=2.5)
mat("LampGlowWarm", "Gloss", "ffdfb4", lamp=700.0, emissive=2.5)
mat("LampGlowNeutral", "Gloss", "fff0dc", lamp=1400.0, emissive=2.5)
mat("LampGlowCool", "Gloss", "eaf3ff", lamp=700.0, emissive=2.5)
mat("LampShade", "Linen", "f2e2bd", emissive=0.25)
mat("LedGreen", "Gloss", "28e070", emissive=2.0)
mat("LedRed", "Gloss", "f02a20", emissive=2.0)
mat("Glass", "Gloss", "c6d4d2", glass=0.22, rough=0.4)
mat("GlassDark", "Gloss", "20262a", glass=0.72, rough=0.4)
mat("GlassFrost", "Gloss", "dfe8e8", glass=0.6, rough=2.2)
mat("GlassBlue", "Gloss", "7fb0cc", glass=0.35, rough=0.4)
mat("Mirror", "Chrome", "e8eaec", rough=0.25, normal=0.0)
# ---- 室外(fam_yard)：石材、砖、树皮、草地 ----
family("Concrete", dict(StoneGrey="dcdcd8", StoneWarm="fbe6c4", StoneDark="a6a5a3", RoofTile="777d84"), rough_add=0.10)
family("Quartz", dict(Granite="a8a49c", GraniteDark="5c5d60", GraniteRed="a27a6a"), rough_add=0.38)
family("Terracotta", dict(Brick="cbd6f0", BrickDark="a6b4d4"), rough_add=0.10)
mat("Bark", "Plank", "a09a92", rough_add=0.15)
mat("Grass", "Carpet", "45651f")
mat("GrassBlade", "Leaf", "557f2c")
mat("PondWater", "Gloss", "47707a", rough=0.3)
mat("FlowerPurple", "Velvet", "8a6bb5")
