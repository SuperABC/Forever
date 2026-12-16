# 印刷品图集(1024x1024，PIL画的，文字用系统微软雅黑栅格化)：商品包装、书、海报挂画、屏幕画面、标牌面板。
# 全部是编的名字，没有任何真实品牌。
#   T_<图集>_D.png     基础色；Screens 同时当自发光
#   prints.json        "<图集>/<图块>" -> [图集, u0, v0, u1, v1](v向下，同贴图)，建模库按名字取
# 用法： python prints.py <out_dir>
import json
import math
import os
import random
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

S = 1024
FONT = "C:/Windows/Fonts/msyhbd.ttc"
THIN = "C:/Windows/Fonts/msyh.ttc"
rnd = random.Random(7)
RECTS = {}
IMAGES = {}


def font(size, bold=True):
    return ImageFont.truetype(FONT if bold else THIN, size)


def sheet(name, color=(40, 40, 44)):
    IMAGES[name] = Image.new("RGB", (S, S), color)
    return IMAGES[name]


def put(atlas, key, x, y, img):
    IMAGES[atlas].paste(img, (x, y))
    RECTS[atlas + "/" + key] = [atlas, (x + 1) / S, (y + 1) / S, (x + img.width - 1) / S, (y + img.height - 1) / S]


def text(d, xy, s, size, fill, anchor="mm", bold=True):
    d.text(xy, s, font=font(size, bold), fill=fill, anchor=anchor)


def vtext(d, x, y0, s, size, fill, step=None):
    for i, c in enumerate(s):
        d.text((x, y0 + i * (step or int(size * 1.15))), c, font=font(size), fill=fill, anchor="mm")


def gradient(w, h, a, b, vertical=True):
    img = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(img)
    n = h if vertical else w
    for i in range(n):
        t = i / max(1, n - 1)
        c = tuple(int(a[k] + (b[k] - a[k]) * t) for k in range(3))
        d.line([(0, i), (w, i)] if vertical else [(i, 0), (i, h)], fill=c)
    return img


def shade(c, f):
    return tuple(max(0, min(255, int(v * f))) for v in c)


# ------------------------------------------------------------ 商品包装 8列x4行，每块128x256
GOODS = [
    ("橙汁", (240, 140, 30), (255, 205, 80), "circle"), ("牛奶", (238, 244, 250), (90, 150, 215), "wave"), ("麦片", (196, 120, 50), (244, 206, 120), "circle"),
    ("洗衣粉", (30, 100, 190), (110, 190, 240), "burst"), ("饼干", (150, 80, 40), (236, 190, 120), "circle"), ("薯片", (214, 40, 40), (250, 200, 60), "burst"),
    ("绿茶", (50, 130, 70), (170, 210, 120), "leaf"), ("咖啡", (70, 42, 30), (170, 120, 80), "circle"), ("方便面", (200, 50, 30), (255, 170, 60), "burst"),
    ("酸奶", (232, 110, 150), (255, 226, 236), "wave"), ("矿泉水", (60, 150, 210), (205, 236, 250), "wave"), ("纸巾", (110, 180, 170), (235, 248, 245), "leaf"),
    ("大米", (206, 180, 120), (246, 236, 204), "leaf"), ("酱油", (70, 30, 24), (190, 60, 40), "wave"), ("巧克力", (74, 40, 28), (200, 160, 90), "burst"),
    ("果冻", (130, 60, 170), (240, 160, 220), "circle"), ("可乐", (150, 20, 26), (230, 60, 50), "wave"), ("牙膏", (40, 130, 180), (240, 250, 255), "wave"),
    ("罐头", (180, 150, 40), (90, 110, 50), "circle"), ("食用油", (236, 190, 40), (250, 232, 140), "circle"), ("面粉", (226, 222, 210), (120, 150, 190), "leaf"),
    ("狗粮", (90, 60, 130), (200, 180, 230), "circle"), ("糖果", (236, 80, 130), (255, 214, 90), "burst"), ("洗发水", (50, 60, 90), (150, 180, 210), "wave"),
]


def goods():
    sheet("Goods")
    for i in range(24):
        name, a, b, deco = GOODS[i]
        w, h = 128, 256
        img = gradient(w, h, a, shade(a, 0.78))
        d = ImageDraw.Draw(img, "RGBA")
        cx, cy = w // 2, 150
        if deco == "circle":
            d.ellipse([cx - 46, cy - 46, cx + 46, cy + 46], fill=b + (255,))
            d.ellipse([cx - 34, cy - 34, cx + 34, cy + 34], fill=shade(b, 0.85) + (255,))
            for k in range(6):
                t = k * math.pi / 3
                d.ellipse([cx + 20 * math.cos(t) - 8, cy + 20 * math.sin(t) - 8, cx + 20 * math.cos(t) + 8, cy + 20 * math.sin(t) + 8], fill=shade(a, 1.15) + (255,))
        elif deco == "wave":
            for k in range(3):
                pts = [(x, 130 + k * 26 + 12 * math.sin(x / 20 + k)) for x in range(0, w + 8, 8)]
                d.polygon(pts + [(w, h), (0, h)], fill=shade(b, 1 - 0.12 * k) + (255,))
        elif deco == "burst":
            pts = []
            for k in range(24):
                r = 56 if k % 2 == 0 else 36
                pts.append((cx + r * math.cos(k * math.pi / 12), cy + r * math.sin(k * math.pi / 12)))
            d.polygon(pts, fill=b + (255,))
        else:
            for k in range(7):
                t = -1.2 + k * 0.4
                d.polygon([(cx, cy + 50), (cx + 64 * math.sin(t) - 8, cy - 40 * math.cos(t)), (cx + 64 * math.sin(t) + 8, cy - 40 * math.cos(t) + 10)], fill=shade(b, 0.8 + 0.05 * k) + (255,))
        light = sum(a) > 520
        d.rectangle([0, 18, w, 84], fill=(255, 255, 255, 235) if not light else shade(b, 0.8) + (240,))
        size = 40 if len(name) <= 2 else (34 if len(name) == 3 else 28)
        text(d, (cx, 50), name, size, shade(a, 0.8) if not light else (255, 255, 255))
        d.rectangle([0, 224, w, 256], fill=shade(a, 0.55) + (255,))
        text(d, (cx, 239), ["净含量500克", "家庭装", "新品上市", "经典原味"][i % 4], 15, (255, 255, 255), bold=False)
        put("Goods", "pack%d" % i, (i % 8) * 128, (i // 8) * 256, img)
    # 最后一行：4种价签条(256x64)、条码、快递面单、警示标贴
    for k in range(4):
        img = Image.new("RGB", (256, 64), (250, 222, 70) if k % 2 == 0 else (245, 245, 245))
        d = ImageDraw.Draw(img)
        for j in range(4):
            x = j * 64
            d.rectangle([x + 2, 6, x + 60, 58], fill=(255, 255, 255), outline=(170, 170, 170))
            text(d, (x + 31, 24), "￥%d.%d" % (rnd.randint(2, 89), rnd.choice([0, 5, 8, 9])), 15, (200, 30, 30))
            d.line([x + 8, 40, x + 52, 40], fill=(120, 120, 120)); d.line([x + 8, 47, x + 40, 47], fill=(150, 150, 150))
        put("Goods", "price%d" % k, k * 256, 768, img)
    img = Image.new("RGB", (192, 128), (248, 248, 245))
    d = ImageDraw.Draw(img)
    x = 12
    while x < 176:
        w = rnd.choice([2, 2, 3, 5]); d.rectangle([x, 60, x + w, 112], fill=(20, 20, 20)); x += w + rnd.choice([2, 3, 4])
    text(d, (96, 22), "云河物流", 26, (30, 30, 30)); d.line([12, 42, 180, 42], fill=(60, 60, 60), width=2)
    put("Goods", "label", 0, 840, img)
    img = Image.new("RGB", (192, 128), (186, 148, 102))
    d = ImageDraw.Draw(img)
    for k, s in enumerate(["易碎", "向上", "防潮"]):
        d.rectangle([8 + k * 62, 16, 58 + k * 62, 112], outline=(60, 40, 28), width=3)
        text(d, (33 + k * 62, 92), s, 20, (60, 40, 28))
        d.polygon([(33 + k * 62, 28), (16 + k * 62, 52), (50 + k * 62, 52)], fill=(60, 40, 28)); d.rectangle([28 + k * 62, 52, 38 + k * 62, 72], fill=(60, 40, 28))
    put("Goods", "boxmark", 200, 840, img)
    img = Image.new("RGB", (192, 128), (236, 232, 216))
    d = ImageDraw.Draw(img)
    d.rectangle([0, 0, 192, 36], fill=(40, 110, 60)); text(d, (96, 18), "优质饲料", 24, (255, 255, 255))
    text(d, (96, 70), "丰谷牌", 34, (40, 110, 60)); text(d, (96, 106), "净重 40 千克", 18, (60, 60, 60), bold=False)
    put("Goods", "feed", 400, 840, img)
    img = Image.new("RGB", (192, 128), (244, 240, 230))
    d = ImageDraw.Draw(img)
    d.ellipse([56, 8, 136, 88], fill=(206, 60, 40)); text(d, (96, 48), "堡", 46, (255, 240, 210)); text(d, (96, 108), "老城汉堡", 24, (120, 50, 30))
    put("Goods", "burger", 600, 840, img)


# ------------------------------------------------------------ 书
TITLES = ["山河旧事", "城市考古", "海上灯塔", "数学之美好", "植物图鉴", "江南食谱", "夜航船说", "机械原理", "星空漫步", "老街故事", "木工手册", "经济常识",
          "古诗新读", "建筑画册", "铁路年鉴", "心理入门", "雨季日记", "棋谱精选", "园艺四季", "人间烟火", "天文学", "小镇青年", "北方来信", "茶的历史"]


def books():
    sheet("Books")
    for i in range(96):
        w, h = 32, 224
        base = rnd.choice([(150, 40, 40), (34, 62, 110), (46, 92, 70), (210, 190, 150), (60, 50, 70), (196, 120, 40), (230, 226, 216), (30, 30, 34), (110, 70, 50), (70, 120, 140), (170, 150, 60), (120, 50, 80)])
        base = shade(base, rnd.uniform(0.85, 1.15))
        ink = (245, 236, 210) if sum(base) < 420 else (50, 40, 36)
        img = gradient(w, h, shade(base, 1.06), shade(base, 0.94))
        d = ImageDraw.Draw(img)
        for y in (14, 18, h - 46):
            d.line([0, y, w, y], fill=ink if rnd.random() < 0.6 else shade(base, 0.7), width=2)
        vtext(d, w // 2, 48, TITLES[i % len(TITLES)][:5], 19, ink)
        d.rectangle([10, h - 34, w - 10, h - 16], fill=ink)
        # 书脊两侧压暗(圆脊)
        img = Image.blend(img, gradient(w, h, shade(base, 0.6), shade(base, 0.6)), 0.0)
        px = img.load()
        for x in range(w):
            f = 0.62 + 0.38 * math.sin(math.pi * (x + 0.5) / w)
            for y in range(h):
                px[x, y] = tuple(int(v * f) for v in px[x, y])
        put("Books", "spine%d" % i, (i % 32) * 32, (i // 32) * 224, img)
    for i in range(8):
        w, h = 128, 176
        a = rnd.choice([(190, 60, 50), (40, 80, 130), (60, 110, 80), (226, 200, 150), (90, 60, 110), (230, 150, 60)]); b = shade(a, 0.5)
        img = gradient(w, h, a, b)
        d = ImageDraw.Draw(img)
        for k in range(5):
            r = rnd.randint(12, 44); x, y = rnd.randint(0, w), rnd.randint(70, h)
            d.ellipse([x - r, y - r, x + r, y + r], outline=shade(a, 1.4), width=3)
        text(d, (w // 2, 36), TITLES[(i * 3) % 24], 26, (250, 246, 236)); text(d, (w // 2, h - 18), "远山书局", 14, (250, 246, 236), bold=False)
        put("Books", "cover%d" % i, i * 128, 672, img)
    img = Image.new("RGB", (256, 128), (236, 230, 214))      # 书页侧面
    d = ImageDraw.Draw(img)
    for y in range(0, 128, 2):
        d.line([0, y, 256, y], fill=shade((226, 218, 198), rnd.uniform(0.86, 1.04)))
    put("Books", "pages", 0, 860, img)
    img = Image.new("RGB", (192, 144), (250, 249, 244))      # 打印文件
    d = ImageDraw.Draw(img)
    text(d, (96, 18), "工作报告", 18, (40, 40, 40))
    for k in range(9):
        d.line([16, 38 + k * 11, 176 - rnd.randint(0, 60), 38 + k * 11], fill=(110, 110, 110), width=3)
    put("Books", "paper", 272, 860, img)


# ------------------------------------------------------------ 海报/挂画
def posters():
    sheet("Posters", (230, 228, 222))
    # 4幅画 256x320：山水、海、抽象、花
    img = gradient(256, 320, (214, 222, 224), (240, 226, 200)); d = ImageDraw.Draw(img)
    d.ellipse([170, 40, 214, 84], fill=(222, 110, 70))
    for k in range(5):
        pts = [(x, 130 + k * 34 + 26 * math.sin(x / (34.0 + 9 * k) + k * 1.7) + 12 * math.sin(x / 13.0 + k)) for x in range(0, 264, 8)]
        d.polygon(pts + [(256, 320), (0, 320)], fill=tuple(int(170 - 26 * k + c) for c in (0, 12, 16)))
    put("Posters", "art0", 0, 0, img.filter(ImageFilter.GaussianBlur(0.8)))
    img = gradient(256, 320, (240, 190, 130), (60, 110, 150)); d = ImageDraw.Draw(img)
    d.ellipse([98, 110, 158, 170], fill=(255, 236, 190))
    for y in range(170, 320, 3):
        for _ in range(5):
            x = rnd.randint(0, 256); w = rnd.randint(8, 50)
            d.line([x, y, x + w, y], fill=rnd.choice([(240, 200, 150), (70, 130, 165), (40, 90, 130), (110, 160, 180)]), width=2)
    d.polygon([(60, 190), (110, 190), (100, 204), (70, 204)], fill=(60, 40, 40)); d.polygon([(84, 130), (84, 186), (118, 186)], fill=(250, 244, 230))
    put("Posters", "art1", 256, 0, img)
    img = Image.new("RGB", (256, 320), (236, 230, 218)); d = ImageDraw.Draw(img)
    for c, box in [((206, 74, 50), [20, 30, 130, 160]), ((36, 60, 92), [110, 90, 236, 230]), ((226, 170, 60), [40, 190, 120, 290])]:
        d.rectangle(box, fill=c)
    d.ellipse([130, 190, 226, 286], outline=(30, 30, 34), width=8); d.line([20, 300, 236, 20], fill=(30, 30, 34), width=5)
    put("Posters", "art2", 512, 0, img)
    img = gradient(256, 320, (246, 240, 228), (226, 214, 196)); d = ImageDraw.Draw(img)
    for k in range(7):
        x, y = 60 + rnd.randint(0, 130), 60 + rnd.randint(0, 110)
        d.line([128, 300, x, y], fill=(80, 110, 70), width=4)
        col = rnd.choice([(214, 90, 110), (236, 160, 80), (180, 90, 150), (240, 240, 236)])
        for j in range(8):
            t = j * math.pi / 4; d.ellipse([x + 16 * math.cos(t) - 11, y + 16 * math.sin(t) - 11, x + 16 * math.cos(t) + 11, y + 16 * math.sin(t) + 11], fill=shade(col, rnd.uniform(0.85, 1.1)))
        d.ellipse([x - 8, y - 8, x + 8, y + 8], fill=(236, 200, 70))
    d.polygon([(92, 250), (164, 250), (150, 316), (106, 316)], fill=(90, 130, 160))
    put("Posters", "art3", 768, 0, img)
    # 海报 256x352
    def poster(key, i, a, b, title, sub):
        img = gradient(256, 352, a, b); d = ImageDraw.Draw(img)
        for k in range(9):
            r = 130 - k * 14; d.ellipse([128 - r, 190 - r, 128 + r, 190 + r], outline=shade(a, 1.0 + 0.05 * k), width=3)
        text(d, (128, 52), title, 44, (255, 255, 255)); text(d, (128, 98), sub, 20, (255, 250, 235), bold=False)
        d.rectangle([0, 312, 256, 352], fill=shade(b, 0.6)); text(d, (128, 331), "欢迎光临", 20, (255, 255, 255))
        return img, d
    img, d = poster("hair", 0, (60, 60, 70), (170, 90, 80), "时尚发型", "剪发 烫发 染发")
    d.ellipse([84, 140, 172, 250], fill=(240, 206, 180)); d.pieslice([68, 116, 188, 246], 180, 360, fill=(50, 34, 30)); d.rectangle([68, 180, 88, 270], fill=(50, 34, 30)); d.rectangle([168, 180, 188, 270], fill=(50, 34, 30))
    put("Posters", "hair", 0, 330, img)
    img, d = poster("food", 1, (196, 60, 30), (240, 170, 60), "招牌菜单", "现做现卖")
    for k, (n, p) in enumerate([("汉堡套餐", 28), ("炸鸡拼盘", 36), ("蔬菜沙拉", 18), ("冰镇果汁", 12)]):
        d.rectangle([24, 132 + k * 42, 232, 166 + k * 42], fill=(255, 246, 224)); text(d, (92, 149 + k * 42), n, 20, (90, 40, 20)); text(d, (200, 149 + k * 42), "￥%d" % p, 20, (200, 40, 30))
    put("Posters", "menu", 256, 330, img)
    img, d = poster("sale", 2, (210, 40, 60), (120, 20, 60), "换季特卖", "全场五折起")
    text(d, (128, 210), "5折", 90, (255, 226, 90))
    put("Posters", "sale", 512, 330, img)
    img, d = poster("spa", 3, (70, 120, 110), (180, 200, 170), "舒缓放松", "专业手法")
    for k in range(5):
        t = -0.9 + k * 0.45; d.ellipse([128 + 60 * math.sin(t) - 18, 220 - 70 * math.cos(t) - 40, 128 + 60 * math.sin(t) + 18, 220 - 70 * math.cos(t) + 40], fill=(250, 240, 236))
    put("Posters", "spa", 768, 330, img)
    # 公告板/白板/地图 512x320
    img = Image.new("RGB", (496, 320), (186, 148, 104)); d = ImageDraw.Draw(img)
    for _ in range(1500):
        x, y = rnd.randint(0, 495), rnd.randint(0, 319); d.point((x, y), fill=shade((186, 148, 104), rnd.uniform(0.7, 1.2)))
    for k in range(10):
        x, y = 14 + (k % 5) * 96, 16 + (k // 5) * 152; w, h = rnd.randint(66, 84), rnd.randint(90, 130)
        d.rectangle([x, y, x + w, y + h], fill=rnd.choice([(250, 250, 246), (255, 246, 190), (214, 236, 250), (250, 214, 214)]))
        text(d, (x + w // 2, y + 18), rnd.choice(["通知", "值班表", "公告", "排班", "安全"]), 16, (60, 50, 50))
        for j in range(5):
            d.line([x + 8, y + 36 + j * 11, x + w - 10 - rnd.randint(0, 20), y + 36 + j * 11], fill=(140, 140, 140), width=2)
        d.ellipse([x + w // 2 - 4, y - 3, x + w // 2 + 4, y + 5], fill=(210, 40, 40))
    put("Posters", "notice", 0, 696, img)
    img = Image.new("RGB", (496, 320), (246, 247, 248)); d = ImageDraw.Draw(img)
    text(d, (90, 34), "本周计划", 30, (40, 70, 160))
    for k, s in enumerate(["一  选题会", "二  拍摄外景", "三  剪辑粗稿", "四  配音字幕", "五  成片审核"]):
        text(d, (34, 80 + k * 40), s, 23, rnd.choice([(40, 40, 46), (200, 50, 50), (40, 110, 70)]), anchor="lm", bold=False)
    d.line([250, 280, 250, 80], fill=(40, 40, 46), width=3); d.line([250, 280, 470, 280], fill=(40, 40, 46), width=3)
    pts = [(258 + k * 34, 260 - int(26 * k + 18 * math.sin(k * 1.8))) for k in range(6)]
    d.line(pts, fill=(200, 50, 50), width=4)
    put("Posters", "whiteboard", 512, 696, img)


# ------------------------------------------------------------ 屏幕
def board(title, w, h, rows, cols, head, col_head, bg=(8, 16, 36)):
    img = Image.new("RGB", (w, h), bg); d = ImageDraw.Draw(img)
    d.rectangle([0, 0, w, 40], fill=head); text(d, (16, 20), title, 25, (255, 255, 255), anchor="lm"); text(d, (w - 14, 20), "08:26", 25, (255, 230, 120), anchor="rm")
    xs = [int(w * c) for c in cols]
    for k, s in enumerate(col_head):
        text(d, (xs[k], 55), s, 16, (140, 190, 240), anchor="lm")
    step = (h - 70) / len(rows)
    for r, row in enumerate(rows):
        y = int(70 + step * (r + 0.5))
        if r % 2 == 0:
            d.rectangle([0, y - step / 2, w, y + step / 2], fill=shade(bg, 1.9))
        for k, s in enumerate(row):
            good = s in ("正点", "登机", "检票", "到达"); bad = s in ("晚点", "延误")
            text(d, (xs[k], y), s, int(step * 0.62), (90, 230, 130) if good else (255, 110, 90) if bad else (245, 245, 235), anchor="lm")
    return img


def screens():
    sheet("Screens", (6, 8, 14))
    city = ["临江", "青溪", "云州", "石桥", "海宁湾", "北原", "松岭", "白沙"]
    put("Screens", "trains", 0, 0, board("列车时刻 出发", 512, 256, [["G%d" % rnd.randint(100, 999), city[k], "%02d:%02d" % (8 + k, rnd.randint(0, 59)), "%d" % (k % 4 + 1), rnd.choice(["正点", "正点", "检票", "晚点"])] for k in range(6)],
        [0.03, 0.25, 0.5, 0.7, 0.82], (20, 70, 150), ["车次", "终点", "开点", "站台", "状态"]))
    put("Screens", "flights", 512, 0, board("航班信息 出发", 512, 256, [["FY%d" % rnd.randint(1000, 9999), city[7 - k], "%02d:%02d" % (9 + k, rnd.randint(0, 59)), "%d" % (k + 1), rnd.choice(["正点", "登机", "正点", "延误"])] for k in range(6)],
        [0.03, 0.28, 0.52, 0.7, 0.82], (150, 90, 20), ["航班", "目的地", "时间", "登机口", "状态"], bg=(14, 14, 18)))
    img = gradient(512, 224, (20, 90, 150), (110, 190, 220)); d = ImageDraw.Draw(img)                    # 大屏广告
    for k in range(4):
        pts = [(x, 130 + k * 22 + 14 * math.sin(x / (40.0 + 9 * k) + k)) for x in range(0, 520, 8)]
        d.polygon(pts + [(512, 224), (0, 224)], fill=(20 + 10 * k, 70 + 20 * k, 110 + 22 * k))
    d.polygon([(200, 130), (330, 130), (300, 156), (222, 156)], fill=(250, 250, 250)); d.rectangle([240, 108, 296, 130], fill=(240, 240, 240)); d.rectangle([264, 86, 280, 108], fill=(220, 60, 50))
    text(d, (256, 42), "欢迎乘船出行", 44, (255, 255, 255))
    put("Screens", "ferry", 0, 260, img)
    img = gradient(512, 224, (240, 120, 60), (120, 40, 90)); d = ImageDraw.Draw(img)
    text(d, (256, 84), "安全检查", 64, (255, 255, 255)); text(d, (256, 156), "请将行李放上传送带", 34, (255, 240, 210), bold=False)
    put("Screens", "security", 512, 260, img)
    # 自助机界面 224x320
    def kiosk(key, x, title, head, items):
        img = Image.new("RGB", (224, 320), (236, 242, 248)); d = ImageDraw.Draw(img)
        d.rectangle([0, 0, 224, 52], fill=head); text(d, (112, 26), title, 26, (255, 255, 255))
        for k, s in enumerate(items):
            y = 70 + k * 50; d.rounded_rectangle([18, y, 206, y + 40], 8, fill=shade(head, 1.15) if k == 0 else (255, 255, 255), outline=head, width=2)
            text(d, (112, y + 20), s, 20, (255, 255, 255) if k == 0 else (40, 50, 70))
        text(d, (112, 300), "请触摸屏幕操作", 15, (100, 110, 130), bold=False)
        put("Screens", key, x, 488, img)
    kiosk("ticket", 0, "自助售票", (30, 100, 180), ["购买车票", "取票", "退票改签", "余票查询"])
    kiosk("checkin", 228, "自助值机", (20, 130, 120), ["办理值机", "选择座位", "打印登机牌", "行李托运"])
    kiosk("vending", 456, "请选择商品", (200, 60, 60), ["扫码支付", "现金支付", "￥ 5.00", "取消"])
    # 电脑屏 320x192
    def desktop(key, x, y, mode):
        img = Image.new("RGB", (320, 192), (30, 34, 44)); d = ImageDraw.Draw(img)
        if mode == 0:   # 剪辑软件
            d.rectangle([10, 10, 190, 110], fill=(90, 150, 190)); d.polygon([(10, 110), (70, 50), (130, 110)], fill=(60, 100, 80)); d.polygon([(80, 110), (140, 40), (190, 110)], fill=(80, 120, 90))
            for k in range(4):
                xx = 10
                while xx < 310:
                    w = rnd.randint(20, 70); d.rectangle([xx, 120 + k * 17, min(310, xx + w), 133 + k * 17], fill=rnd.choice([(90, 140, 220), (220, 140, 70), (100, 190, 130), (170, 110, 200)])); xx += w + 3
            for k in range(6):
                d.rectangle([200, 12 + k * 16, 200 + rnd.randint(40, 105), 20 + k * 16], fill=(90, 96, 110))
        elif mode == 1:  # 表格
            d.rectangle([0, 0, 320, 192], fill=(248, 249, 250)); d.rectangle([0, 0, 320, 18], fill=(34, 120, 70))
            for r in range(11):
                for c in range(6):
                    d.rectangle([c * 53, 18 + r * 16, c * 53 + 53, 34 + r * 16], outline=(208, 212, 216))
                    if rnd.random() < 0.75:
                        d.rectangle([c * 53 + 6, 24 + r * 16, c * 53 + 6 + rnd.randint(12, 38), 28 + r * 16], fill=(90, 96, 104))
        else:           # 浏览器/邮件
            d.rectangle([0, 0, 320, 192], fill=(244, 246, 250)); d.rectangle([0, 0, 84, 192], fill=(52, 76, 120))
            for k in range(7):
                d.rectangle([10, 14 + k * 22, 70, 20 + k * 22], fill=(150, 170, 205)); d.rectangle([94, 10 + k * 25, 310, 30 + k * 25], fill=(255, 255, 255), outline=(220, 224, 230)); d.rectangle([102, 16 + k * 25, 102 + rnd.randint(60, 180), 21 + k * 25], fill=(110, 120, 140))
        put("Screens", key, x, y, img)
    desktop("desk0", 684, 488, 0); desktop("desk1", 684, 684, 1); desktop("desk2", 0, 812, 2)
    img = Image.new("RGB", (320, 192), (40, 54, 60)); d = ImageDraw.Draw(img)                        # 工控屏
    d.rectangle([0, 0, 320, 26], fill=(20, 90, 110)); text(d, (160, 13), "生产线监控", 18, (255, 255, 255))
    for k in range(4):
        d.rounded_rectangle([14 + k * 76, 40, 78 + k * 76, 96], 6, fill=(70, 88, 96)); text(d, (46 + k * 76, 60), "%d℃" % rnd.randint(60, 210), 19, (120, 240, 150)); d.rectangle([22 + k * 76, 78, 22 + k * 76 + rnd.randint(16, 48), 86], fill=(240, 180, 60))
    d.line([(14 + k * 12, 160 - int(26 * math.sin(k * 0.55)) - rnd.randint(0, 8)) for k in range(25)], fill=(90, 220, 250), width=3)
    put("Screens", "hmi", 324, 812, img)
    img = gradient(184, 104, (24, 26, 30), (50, 54, 62)); d = ImageDraw.Draw(img); text(d, (92, 52), "03:26", 40, (120, 220, 255))      # 微波炉/电器小屏
    put("Screens", "clock", 648, 880, img)
    for k in range(3):                                                                                # 手机界面 56x104
        img = gradient(56, 104, [(60, 90, 190), (210, 80, 120), (40, 140, 130)][k], (20, 22, 40)); d = ImageDraw.Draw(img)
        for j in range(12):
            d.rounded_rectangle([6 + (j % 3) * 16, 34 + (j // 3) * 16, 17 + (j % 3) * 16, 45 + (j // 3) * 16], 3, fill=rnd.choice([(250, 200, 60), (90, 200, 120), (240, 90, 80), (90, 160, 250), (245, 245, 245)]))
        text(d, (28, 18), "8:26", 14, (255, 255, 255)); put("Screens", "phone%d" % k, 838 + k * 60, 880, img)


# ------------------------------------------------------------ 标牌/面板
def signs():
    sheet("Signs", (200, 200, 204))
    items = [("候车厅", (20, 80, 150)), ("售票处", (20, 80, 150)), ("安全检查", (20, 80, 150)), ("出口", (30, 130, 70)), ("问询处", (20, 80, 150)), ("行李提取", (40, 40, 46)), ("登机口", (40, 40, 46)), ("自助值机", (40, 40, 46)),
             ("候船厅", (20, 100, 130)), ("站台", (20, 80, 150)), ("收银台", (190, 50, 40)), ("厨房", (90, 90, 96))]
    for k, (s, c) in enumerate(items):
        img = Image.new("RGB", (336, 80), c); d = ImageDraw.Draw(img)
        d.polygon([(22, 40), (50, 16), (50, 32), (74, 32), (74, 48), (50, 48), (50, 64)], fill=(255, 255, 255)); text(d, (204, 40), s, 46 if len(s) < 4 else 42, (255, 255, 255))
        put("Signs", "sign%d" % k, (k % 3) * 341, (k // 3) * 84, img)
    y = 340
    for k, (s, c, t) in enumerate([("消火栓", (196, 24, 26), (255, 255, 255)), ("灭火器", (196, 24, 26), (255, 255, 255)), ("可回收物", (30, 90, 170), (255, 255, 255)), ("其他垃圾", (80, 84, 88), (255, 255, 255))]):
        img = Image.new("RGB", (250, 100), c); d = ImageDraw.Draw(img); d.rectangle([5, 5, 244, 94], outline=t, width=3); text(d, (125, 50), s, 48 if len(s) < 4 else 42, t)
        put("Signs", ["hydrant", "extinguisher", "recycle", "trash"][k], k * 254, y, img)
    y = 444
    img = Image.new("RGB", (384, 136), (38, 40, 44)); d = ImageDraw.Draw(img)                         # 键盘
    for r in range(5):
        x = 6 + r * 4
        while x < 372:
            w = 20 if r < 4 else rnd.choice([26, 26, 120]); w = min(w, 376 - x)
            if w < 10:
                break
            d.rounded_rectangle([x, 6 + r * 25, x + w, 27 + r * 25], 3, fill=(66, 69, 75)); d.rectangle([x + 5, 12 + r * 25, x + 9, 18 + r * 25], fill=(190, 194, 200)); x += w + 4
    put("Signs", "keyboard", 0, y, img)
    img = Image.new("RGB", (256, 136), (206, 208, 212)); d = ImageDraw.Draw(img)                      # 控制面板：按钮+表盘
    for k, c in enumerate([(40, 160, 70), (210, 40, 40), (236, 180, 40), (50, 90, 180)]):
        d.ellipse([14 + k * 34, 14, 40 + k * 34, 40], fill=c, outline=(90, 90, 96), width=3)
    for k in range(2):
        cx = 180 + (k * 48) - 4; d.ellipse([cx - 20, 10, cx + 20, 50], fill=(250, 250, 248), outline=(60, 60, 66), width=3); d.line([cx, 30, cx + 12, 18], fill=(200, 30, 30), width=3)
    for k in range(3):
        d.rectangle([14, 62 + k * 22, 100, 76 + k * 22], fill=(236, 236, 232), outline=(120, 120, 126)); d.rectangle([112, 62 + k * 22, 126, 76 + k * 22], fill=(40, 40, 44)); d.line([140, 66 + k * 22, 236, 66 + k * 22], fill=(120, 120, 126), width=3)
    put("Signs", "panel", 388, y, img)
    img = Image.new("RGB", (136, 136), (250, 250, 248)); d = ImageDraw.Draw(img)                      # 钟面
    d.ellipse([2, 2, 133, 133], fill=(252, 252, 250), outline=(40, 40, 44), width=3)
    for k in range(12):
        t = k * math.pi / 6; d.line([68 + 54 * math.sin(t), 68 - 54 * math.cos(t), 68 + 62 * math.sin(t), 68 - 62 * math.cos(t)], fill=(30, 30, 34), width=5 if k % 3 == 0 else 2)
    d.line([68, 68, 68 - 30 * 0.9, 68 - 20], fill=(20, 20, 24), width=6); d.line([68, 68, 68 + 18, 68 - 48], fill=(20, 20, 24), width=4); d.ellipse([63, 63, 73, 73], fill=(200, 40, 40))
    put("Signs", "clock", 648, y, img)
    img = Image.new("RGB", (136, 136), (240, 200, 30)); d = ImageDraw.Draw(img)                       # 黄黑警示条
    for k in range(-8, 10):
        d.polygon([(k * 34, 136), (k * 34 + 17, 136), (k * 34 + 17 + 136, 0), (k * 34 + 136, 0)], fill=(26, 26, 28))
    put("Signs", "hazard", 788, y, img)
    y = 584
    for k, (s, sub, c) in enumerate([("当心触电", "配电设备", (240, 190, 30)), ("请保持安静", "谢谢合作", (40, 100, 170)), ("小心台阶", "注意脚下", (240, 190, 30)), ("禁止吸烟", "违者罚款", (200, 40, 40))]):
        img = Image.new("RGB", (250, 120), (250, 250, 248)); d = ImageDraw.Draw(img); d.rectangle([0, 0, 250, 74], fill=c); text(d, (125, 37), s, 40, (30, 30, 30) if c[0] == 240 else (255, 255, 255)); text(d, (125, 97), sub, 24, (60, 60, 66), bold=False)
        put("Signs", ["shock", "quiet", "step", "nosmoke"][k], k * 254, y, img)
    img = Image.new("RGB", (512, 96), (246, 240, 226)); d = ImageDraw.Draw(img)                       # 店招/摊招
    d.rectangle([0, 0, 512, 96], fill=(190, 46, 36)); text(d, (256, 48), "老城小吃 现做现卖", 50, (255, 236, 170)); put("Signs", "stall", 0, 712, img)
    img = Image.new("RGB", (500, 96), (28, 60, 52)); d = ImageDraw.Draw(img); text(d, (250, 48), "生鲜蔬果 天天平价", 50, (255, 255, 255)); put("Signs", "fresh", 518, 712, img)
    img = gradient(250, 190, (70, 150, 200), (30, 80, 150)); d = ImageDraw.Draw(img)                  # 售货机侧面贴画
    for k in range(40):
        x, y2, r = rnd.randint(0, 250), rnd.randint(0, 190), rnd.randint(3, 14); d.ellipse([x - r, y2 - r, x + r, y2 + r], outline=(210, 236, 250), width=2)
    text(d, (125, 95), "冰爽一夏", 46, (255, 255, 255)); put("Signs", "cold", 0, 814, img)
    img = Image.new("RGB", (250, 190), (24, 26, 30)); d = ImageDraw.Draw(img)                         # 机柜指示灯/插座
    for r in range(6):
        for c in range(10):
            d.ellipse([14 + c * 23, 14 + r * 28, 24 + c * 23, 24 + r * 28], fill=rnd.choice([(60, 230, 110), (60, 230, 110), (50, 60, 60), (250, 180, 40), (80, 160, 250)]))
    put("Signs", "leds", 254, 814, img)
    img = Image.new("RGB", (250, 190), (244, 244, 240)); d = ImageDraw.Draw(img)                      # 地图/平面图
    for k in range(16):
        x, y2 = rnd.randint(8, 200), rnd.randint(40, 150); d.rectangle([x, y2, x + rnd.randint(20, 60), y2 + rnd.randint(14, 40)], fill=rnd.choice([(190, 214, 236), (236, 214, 190), (206, 232, 200), (236, 232, 190)]), outline=(150, 150, 156))
    text(d, (125, 20), "楼层平面图", 24, (30, 60, 110)); put("Signs", "map", 508, 814, img)


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    for fn in (goods, books, posters, screens, signs):
        fn()
    for name, img in IMAGES.items():
        img.save(os.path.join(out, "T_%s_D.png" % name))
    json.dump(RECTS, open(os.path.join(out, "prints.json"), "w"), indent=1, sort_keys=True)
    print(len(RECTS), "tiles")


if __name__ == "__main__":
    main()
