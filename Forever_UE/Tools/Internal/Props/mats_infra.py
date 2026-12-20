# 基础设施(fam_infra.py：铁轨、路灯、园区道路和门卫亭)用到的新材质。
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture"))
import materials
import props

# 道砟：Soil 贴图套是一格一格的碎块纹(颜色、法线都有)，正好当碎石；它本身是深褐色，乘色要大于 1 才能提成灰褐色的石子，
# 十六进制写不出大于 1 的数，所以登记完直接改 tint(预览和导入都是把 tint 转线性后乘到贴图上，大于 1 没问题)。
# 铁轨里道砟的贴图坐标缩到 0.4 倍(一块石子约 3 厘米)。
materials.mat("TrackBallast", "Soil", "ffffff", rough_add=0.04, normal=1.6)
materials.M["TrackBallast"]["tint"] = (1.62, 1.98, 2.42)
# 钢轨侧面、扣件、垫板的锈褐色：Rust 贴图套原样是"灰钢板上长锈斑"，整体压成褐色才像常年露天的钢轨
materials.mat("TrackRust", "Rust", "8e5f47", rough_add=0.12)
# 隧道检修道边的小壁灯(朝上)
props.glow("TrackTunnelGlow", "ffe9b0")
# 路灯灯头的发光面板：整个路灯上只有这一块用它，游戏按这个材质槽控制亮灭
props.glow("StreetLampGlow", "fff2d0")
# 园区车行道的沥青：Quartz 的细碎石点压黑、加糙
materials.mat("ZoneAsphalt", "Quartz", "47484b", rough_add=0.42)
# 公交站牌的蓝色牌面(fam_traffic.py)
materials.mat("SignBlue", "PaintMetal", "1b4f9c", wear=0.1)
