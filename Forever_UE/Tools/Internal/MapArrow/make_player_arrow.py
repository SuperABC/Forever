# 画 M 地图上表示玩家位置和朝向的箭头贴图(朝 +X，即图片右方；MapWidget 按角色 Yaw 转它)。
# 亮橙色导航箭头(尾部带缺口) + 白色粗描边 + 外圈深色软阴影，在任何地图底色上都显眼。
# 用法：python make_player_arrow.py <输出png>   (要 pillow)
import sys
from PIL import Image, ImageDraw, ImageFilter

S = 128          # 输出边长
K = 8            # 超采样倍数
N = S * K

def poly(scale):
    # 箭头外形(单位：输出像素，中心在 64,64)：尖在右，尾部缺口
    pts = [(112, 64), (22, 22), (44, 64), (22, 106)]
    c = 64
    return [((x - c) * scale + c) * K for x, y in pts for _ in [0]] and [(((x - c) * scale + c) * K, ((y - c) * scale + c) * K) for x, y in pts]

def mask(points, grow=0):
    m = Image.new('L', (N, N), 0)
    ImageDraw.Draw(m).polygon(points, fill=255)
    if grow:
        m = m.filter(ImageFilter.MaxFilter(grow * 2 * K + 1 if (grow * 2 * K + 1) % 2 else grow * 2 * K + 2))
    return m

base = poly(0.96)
inner = mask(base)
outline = inner.filter(ImageFilter.MaxFilter(7 * K + 1))      # 白描边 ~3.5px
shadow = outline.filter(ImageFilter.MaxFilter(5 * K + 1)).filter(ImageFilter.GaussianBlur(4 * K))

img = Image.new('RGBA', (N, N), (0, 0, 0, 0))
img.paste((10, 14, 24, 255), (0, 0), shadow.point(lambda v: int(v * 0.8)))
img.paste((255, 255, 255, 255), (0, 0), outline)
# 橙色主体，上半亮、下半略暗，看起来有立体感
top = Image.new('RGBA', (N, N), (255, 140, 20, 255))
bot = Image.new('RGBA', (N, N), (235, 95, 0, 255))
half = Image.new('L', (N, N), 0)
ImageDraw.Draw(half).rectangle([0, 0, N, N // 2], fill=255)
body = Image.composite(top, bot, half)
img.paste(body, (0, 0), inner)
img = img.resize((S, S), Image.LANCZOS)
img.save(sys.argv[1])
print('saved', sys.argv[1], img.size)
