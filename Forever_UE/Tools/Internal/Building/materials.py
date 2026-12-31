# 建筑材质实例表：名字 -> 贴图套 + 颜色。import_building.py 按归属建到 /Game/Asset/{Core|Basic}/Building/Material/<名字>，preview.py 按它出预览。
#   BaseColor = lerp(T_D / mean * tint, joint, 接缝蒙版)   (mean只对中性套有意义，自带颜色的套mean=1，tint是乘色)
#   Roughness = ORM.g * rough + rough_add,  Metallic = metal * (1 - 接缝)
# mod里用对应归属的 "/Game/Asset/{Core|Basic}/Building/Material/<名字>.<名字>" 指定。


def hex3(h):
    return tuple(int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4))


M = {}


def mat(name, tex, tint="ffffff", joint="8c8a85", metal=0.0, rough=1.0, rough_add=0.0, normal=1.0, macro=0.5):
    M[name] = dict(tex=tex, tint=hex3(tint), joint=hex3(joint), metal=metal, rough=rough, rough_add=rough_add, normal=normal, macro=macro)


def family(tex, colors, **kw):
    for name, tint in colors.items():
        mat(name, tex, tint, **kw)


# ---- 砖 ----
mat("BrickRed", "Brick", "96503c", "b8afa2")
mat("BrickBrown", "Brick", "6e4a3a", "a39a8e")
mat("BrickYellow", "Brick", "c2a274", "cfc6b4")
mat("BrickGrey", "Brick", "85837f", "b4b1aa")
mat("BrickWhite", "Brick", "d9d5cc", "c6c1b6", normal=0.8)
mat("LongBrickDark", "LongBrick", "4b4a4b", "6a6866")
mat("LongBrickBeige", "LongBrick", "b7a488", "a3937a")
# ---- 石材 ----
mat("StoneLight", "StonePanel", "bdb8ad", "5e5c58")
mat("StoneDark", "StonePanel", "55565a", "2c2c2e")
mat("StoneBeige", "StonePanel", "bba98d", "6b5f4e")
mat("Rubble", "Rubble", "97897a", "a79d8d")
mat("Slate", "Slate", "62625f", "2e2e2d")
mat("MarbleWhite", "Marble", "dedbd4", "8d8a88", macro=0.15)
mat("MarbleBeige", "Marble", "d2bd9c", "8f7350", macro=0.15)
mat("MarbleGreen", "Marble", "2f4b3f", "5d7a6b", macro=0.15)
mat("MarbleBlack", "Marble", "2b2c2f", "4d4b48", macro=0.15)
# ---- 混凝土 ----
mat("ConcreteFair", "FairConcrete", "9d9b95", "62605c", macro=0.35)
mat("ConcreteBoard", "BoardConcrete", "9c9890")
mat("ConcreteRough", "RoughConcrete", "8f8c86")
# ---- 抹灰涂料 ----
family("Render", dict(RenderWhite="d8d4ca", RenderCream="d6c7a4", RenderClay="a67159", RenderSage="93a08a", RenderBlue="7d93a6", RenderDark="4d5054", RenderGrey="a3a39f"), macro=0.22)
mat("RoughcastBeige", "Roughcast", "c9b898", macro=0.3)
mat("RoughcastGrey", "Roughcast", "98968f", macro=0.3)
mat("Mud", "Mud")
# ---- 面砖、板材 ----
mat("TileWhite", "SmallTile", "dad9d2", "9b9994", macro=0.3)
mat("TileTeal", "SmallTile", "4f8583", "c9cbc6", macro=0.3)
mat("TileBrick", "SmallTile", "a35a41", "c4b8a8", macro=0.3)
mat("PorcelainLight", "Porcelain", "c4c3be", "77756f", macro=0.3)
mat("PorcelainBeige", "Porcelain", "c9b698", "7b6d57", macro=0.3)
mat("PorcelainDark", "Porcelain", "46484c", "26272a", macro=0.3)
mat("GlassNavy", "GlassPanel", "22354c", "a9adb0", macro=0.1)
mat("GlassGreen", "GlassPanel", "3c5750", "a9adb0", macro=0.1)
mat("AluWhite", "AluPanel", "dcdddb", "55575a", macro=0.2)
mat("AluSilver", "AluPanel", "a9adb1", "3c3e41", metal=0.85, macro=0.2)
mat("AluChampagne", "AluPanel", "b8a282", "40392f", metal=0.8, macro=0.2)
mat("AluDark", "AluPanel", "3d4045", "1c1d1f", metal=0.4, macro=0.2)
mat("AluRed", "AluPanel", "a33328", "3a1512", macro=0.2)
mat("AluGreen", "AluPanel", "2f6b4c", "14281e", macro=0.2)
mat("SteelWhite", "Corrugated", "d6d8d7")
mat("SteelBlue", "Corrugated", "3f6588")
mat("SteelGrey", "Corrugated", "8b9094")
mat("WoodSlat", "WoodSlat", "e6d8c8", "3a2a1e")
mat("WoodSlatDark", "WoodSlat", "8f7a6c", "1f1712")
# ---- 室内墙 ----
family("Latex", dict(WallWhite="e6e4de", WallCream="e2dccd", WallGrey="c3c5c6", WallMint="bccabb", WallRose="cdb5af", WallCharcoal="4a4c50"), macro=0.0)
mat("WallTileWhite", "WallTile", "e2e2de", "b4b2ac", macro=0.0)
mat("WallTileGrey", "WallTile", "8f9496", "c8c8c4", macro=0.0)
mat("WallWood", "WoodPanel", "ffffff", "54402c", macro=0.0)
mat("WallSteel", "SteelPanel", "dfe2e2", "9ea3a5", macro=0.0)
# ---- 室内地 ----
mat("FloorOak", "ParquetOak", "ffffff", "5c4630", macro=0.0)
mat("FloorWalnut", "ParquetWalnut", "ffffff", "2a1e16", macro=0.0)
mat("TerrazzoLight", "Terrazzo", "ffffff", "b08d4a", macro=0.0)
mat("TerrazzoGrey", "Terrazzo", "a8abae", "6c6f72", macro=0.0)
mat("TerrazzoBeige", "Terrazzo", "ecd8b8", "b08d4a", macro=0.0)
mat("FloorTileWhite", "FloorTile", "dcdad4", "a3a09a", macro=0.0)
mat("FloorTileBeige", "FloorTile", "cdbb9c", "9a8a70", macro=0.0)
mat("FloorTileGrey", "FloorTile", "8e9092", "626466", macro=0.0)
mat("FloorChecker", "Checker", "ffffff", "77756f", macro=0.0)
mat("FloorMarble", "Marble", "d8d1c4", "a08c70", rough=0.8, macro=0.0)
mat("FloorGranite", "GraniteFloor", "a39c92", "6e6962", macro=0.0)
family("CarpetTile", dict(CarpetGrey="6d7075", CarpetBlue="3c4f6b", CarpetWine="6b2b33"), macro=0.0)
mat("FloorConcrete", "PolishedConcrete", "96948f", macro=0.3)
mat("EpoxyGrey", "Epoxy", "8b9092", macro=0.2)
mat("EpoxyGreen", "Epoxy", "4d7a62", macro=0.2)
# ---- 天花板 ----
mat("CeilingWhite", "Latex", "ebeae6", macro=0.0)
mat("CeilingMineral", "MineralTile", "e2e1dc", "cfd0cf", macro=0.0)
mat("CeilingStrip", "AluStrip", "d5d6d4", "3a3b3c", macro=0.0)
# ---- 室外 ----
mat("PaverGrey", "Paver", "7e7b75", "5d5a55")
mat("PaverRed", "Paver", "7d5244", "6f685d")
mat("Flagstone", "Flagstone", "8f877a", "69635a")
mat("Asphalt", "Asphalt", "4f5052")
mat("OutdoorConcrete", "Slabs", "8f8c85", "504e4a")
mat("Deck", "Deck", "ffffff", "2b241c")
mat("Grass", "Grass", "8b9176")
mat("Dirt", "Dirt")
mat("RoofGrey", "RoofFelt", "66676a")
mat("RoofLight", "RoofFelt", "94938f")
mat("RoofGravel", "Gravel", "918b80")
mat("Coping", "Porcelain", "cfccc4", "cfccc4", macro=0.0)
