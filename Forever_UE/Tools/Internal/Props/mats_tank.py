# 中型坦克(fam_tank.py，Sample mod)用到的新材质。橡胶(Rubber)、木柄(Oak)、灯罩(Head/Tail)用现成的。
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture"))
import materials  # noqa: E402

materials.mat("TankPaint", "PaintMetal", "4d5536", wear=0.7, rough_add=0.18)       # 军绿哑光漆，棱边磨损露底
materials.mat("TankPaintDark", "PaintMetal", "23271d", wear=0.4, rough_add=0.15)   # 格栅底、悬挂臂、机枪等深色件
materials.mat("TankTrack", "CastIron", "3b3531", rough_add=0.05)                   # 履带板：深褐色铸钢
materials.mat("TankSteel", "Steel", "8e8a84", rough_add=0.20)                      # 磨亮的钢：主动轮齿圈、履带销、工具
materials.mat("TankExhaust", "Rust", "c9b6a4")                                     # 排气管、消音器：锈色
materials.mat("TankCanvas", "Linen", "7c7755")                                     # 炮塔后面捆的帆布卷
materials.mat("TankOptic", "Gloss", "16242a", rough=0.5)                           # 观察镜玻璃(不透明的深色亮面)
