# 生成雨雪效果用的全部贴图(numpy + pillow)，输出 PNG 到指定目录，再由 build_weather_assets.py 导入。
# 用法：python make_weather_textures.py <输出目录> [--seed N]
#
# 产物(全部是线性数据，不是颜色)：
#   T_WeatherField.png   512  RGBA  地面起伏场：R=高度(直方图拉平成均匀分布，取阈值就是面积比例)、GB=高度的梯度(每个贴图周期，
#                                  除以 FIELD_GRAD_SCALE 后压到 0~1)、A=细颗粒噪声(同样拉平)。水坑/积雪的块状分布和边缘鼓包都从它来。
#   T_WeatherRipple.png  512  RGBA  雨点涟漪：R=1-到落点的距离/半径(圈外为0)、GB=从落点指向外的单位方向、A=每个落点的时间相位。
#   T_SnowDetail.png     512  RGBA  雪面细节：RG=法线xy、B=高度(凹处压暗用)、A=闪点随机数。
#   T_RainStreak.png     256x256    4 列雨丝(灰度)。
#   T_RainSheet.png      512        远处雨幕：一张里几十根细雨丝，四边渐隐。
#   T_TrailFoot.png      64x128     脚印的印章(脚尖朝上)，RGB 全白、A=鞋底形状。C++ 把它盖进地面痕迹图(ForeverTrailFrameworkComponent)。
#   T_TrailTyre.png      32x8       一段轮胎印的印章(沿 y 方向走)，A=横向的轮廓。
#   T_LightningBolt.png  1024       闪电：4 条并排(每条 256x1024，上=云底 下=地面)，单通道亮度，带光晕。
#   T_RainSplash.png     2048       水花序列帧 8x8：4 种水花各 16 帧(每种占两行)，略微俯视，落点在离格子底边 SPLASH_GROUND 处。
#   T_SnowFlake.png      512x256    4x2 种雪花(灰度)。
#   T_SnowSheet.png      512        远处雪幕：一张里上百个小雪点，四边渐隐。
# 另出 preview_*.png 方便肉眼检查，不导入。
#
# 贴图里的常数(FIELD_GRAD_SCALE、SNOW_NORMAL_SCALE、SPLASH_GROUND)在 build_weather_assets.py 的着色器代码里也写了一份，改了要一起改。
import argparse
import os

import numpy as np
from PIL import Image

FIELD_GRAD_SCALE = 16.0   # T_WeatherField 的 GB：梯度(每周期) / 这个数，再 *0.5+0.5
SNOW_NORMAL_SCALE = 1.0   # T_SnowDetail 的 RG：法线 xy 直接 *0.5+0.5
SPLASH_GROUND = 0.20      # 水花格子里落点离底边的比例
SPLASH_CELL_METERS = 0.20  # 一格水花代表的实际宽度(米)，决定水珠抛物线的比例


def save(path, array):
    array = np.clip(np.asarray(array, dtype=np.float64), 0.0, 1.0)
    data = (array * 255.0 + 0.5).astype(np.uint8)
    if data.ndim == 2:
        Image.fromarray(data, "L").save(path)
    elif data.shape[2] == 4:
        Image.fromarray(data, "RGBA").save(path)
    else:
        Image.fromarray(data, "RGB").save(path)


def spectral_noise(n, rng, shape):
    # 频域合成的周期噪声：白噪声乘一个只看频率大小的滤波器，天然无缝。shape(k) 给出各频率(每周期多少个波)的幅度。
    white = rng.standard_normal((n, n))
    spectrum = np.fft.fft2(white)
    freq = np.fft.fftfreq(n) * n
    kx, ky = np.meshgrid(freq, freq)
    k = np.hypot(kx, ky)
    spectrum *= shape(k, kx, ky)
    out = np.real(np.fft.ifft2(spectrum))
    out -= out.mean()
    out /= out.std() + 1e-9
    return out


def equalize(field):
    # 直方图拉平成 0~1 均匀分布：之后"高度 < L 的面积比例"正好是 L。
    flat = field.ravel()
    order = np.argsort(flat, kind="stable")
    ranks = np.empty_like(order)
    ranks[order] = np.arange(flat.size)
    return (ranks.astype(np.float64) / (flat.size - 1)).reshape(field.shape)


def smooth_periodic(field, sigma):
    n = field.shape[0]
    freq = np.fft.fftfreq(n) * n
    kx, ky = np.meshgrid(freq, freq)
    kernel = np.exp(-2.0 * (np.pi * sigma / n) ** 2 * (kx * kx + ky * ky))
    return np.real(np.fft.ifft2(np.fft.fft2(field) * kernel))


def gradient_periodic(field):
    # 中心差分，单位是"每个贴图周期"。x=列方向(u)，y=行方向(v)。
    n = field.shape[0]
    gx = (np.roll(field, -1, axis=1) - np.roll(field, 1, axis=1)) * 0.5 * n
    gy = (np.roll(field, -1, axis=0) - np.roll(field, 1, axis=0)) * 0.5 * n
    return gx, gy


def make_field(n, rng):
    def blob(k, kx, ky):
        # 2~7 个波/周期的团块，高频按幂律衰减。
        band = np.exp(-((k - 3.0) / 2.6) ** 2)
        tail = 0.25 / (1.0 + (k / 5.0) ** 3.0)
        out = band + tail
        out[0, 0] = 0.0
        return out

    def grain(k, kx, ky):
        return np.exp(-((k - 70.0) / 45.0) ** 2)

    height = equalize(spectral_noise(n, rng, blob))
    # 拉平之后再轻轻抹一下，去掉排序带来的台阶，梯度才干净。
    height = equalize(smooth_periodic(height, 1.2))
    gx, gy = gradient_periodic(smooth_periodic(height, 1.5))
    fine = equalize(spectral_noise(n, rng, grain))
    print("field gradient abs max %.2f, p99 %.2f (scale %.1f)" % (
        max(np.abs(gx).max(), np.abs(gy).max()),
        np.percentile(np.abs(np.concatenate([gx.ravel(), gy.ravel()])), 99.0), FIELD_GRAD_SCALE))
    out = np.zeros((n, n, 4))
    out[..., 0] = height
    out[..., 1] = gx / FIELD_GRAD_SCALE * 0.5 + 0.5
    out[..., 2] = gy / FIELD_GRAD_SCALE * 0.5 + 0.5
    out[..., 3] = fine
    return out


def make_ripple(n, rng, target=30):
    # 随机撒互不重叠的圆(跨边绕回)，半径相差三四倍，中间留着空隙：不是整齐的格子。
    # 着色器里叠几层不同缩放、不同朝向的采样，每个圆每一轮还随机决定打不打，得到大小不一、疏密不匀的涟漪。
    circles = []
    for _ in range(20000):
        if len(circles) >= target:
            break
        radius = rng.uniform(0.03, 0.115) * rng.uniform(0.55, 1.0)
        x, y = rng.uniform(0.0, 1.0, 2)
        ok = True
        for cx, cy, cr, _phase in circles:
            dx = x - cx
            dy = y - cy
            dx -= round(dx)
            dy -= round(dy)
            if np.hypot(dx, dy) < radius + cr + 0.006:
                ok = False
                break
        if ok:
            # 相位量化成 32 档、取每档正中：着色器里用 floor(A*32) 当这个落点的编号，8 位贴图的舍入误差翻不了档。
            circles.append((x, y, radius, (rng.integers(0, 32) + 0.5) / 32.0))
    out = np.zeros((n, n, 4))
    out[..., 1] = 0.5
    out[..., 2] = 0.5
    ys, xs = np.mgrid[0:n, 0:n]
    px = (xs + 0.5) / n
    py = (ys + 0.5) / n
    for ox, oy, radius, phase in circles:
        dx = px - ox
        dy = py - oy
        dx -= np.round(dx)
        dy -= np.round(dy)
        dist = np.hypot(dx, dy)
        inside = dist < radius
        ring = 1.0 - dist / radius
        length = np.maximum(dist, 1e-6)
        out[..., 0] = np.where(inside, ring, out[..., 0])
        out[..., 1] = np.where(inside, dx / length * 0.5 + 0.5, out[..., 1])
        out[..., 2] = np.where(inside, dy / length * 0.5 + 0.5, out[..., 2])
        out[..., 3] = np.where(inside, phase, out[..., 3])
    print("ripple circles %d, covered %.0f%%" % (len(circles), 100.0 * np.mean(out[..., 0] > 0.0)))
    return out


def make_snow_detail(n, rng):
    def lumps(k, kx, ky):
        # 圆润的小鼓包：3~14 个波/周期为主，高频衰减得快(雪面是软的，不能像树皮)；风吹出的浅纹沿 x 拉长。
        base = np.exp(-((k - 6.0) / 5.0) ** 2) + 0.18 / (1.0 + (k / 12.0) ** 3.0)
        wind = np.exp(-((np.abs(ky) - 16.0) / 7.0) ** 2) * np.exp(-(kx / 5.0) ** 2) * 0.10
        out = base + wind
        out[0, 0] = 0.0
        return out

    def crust(k, kx, ky):
        return np.exp(-((k - 55.0) / 30.0) ** 2)

    height = spectral_noise(n, rng, lumps) * 1.0 + spectral_noise(n, rng, crust) * 0.05
    height -= height.min()
    height /= height.max()
    gx, gy = gradient_periodic(height)
    # 高度按"一个周期宽、起伏约 1/34 周期"换成坡度：法线 = normalize(-gx*s, -gy*s, 1)。
    strength = 1.0 / 34.0
    nx = -gx * strength
    ny = -gy * strength
    nz = np.ones_like(nx)
    length = np.sqrt(nx * nx + ny * ny + nz * nz)
    nx /= length
    ny /= length
    print("snow detail normal xy abs p99 %.3f max %.3f" % (
        np.percentile(np.abs(np.concatenate([nx.ravel(), ny.ravel()])), 99.0), max(np.abs(nx).max(), np.abs(ny).max())))
    sparkle = rng.uniform(0.0, 1.0, (n, n))
    out = np.zeros((n, n, 4))
    out[..., 0] = nx * SNOW_NORMAL_SCALE * 0.5 + 0.5
    out[..., 1] = ny * SNOW_NORMAL_SCALE * 0.5 + 0.5
    out[..., 2] = equalize(height)
    out[..., 3] = sparkle
    return out


def splat(image, x, y, sigma, amplitude):
    # 往浮点图上叠一个高斯点(像素坐标，y 向下)。
    h, w = image.shape
    radius = int(np.ceil(sigma * 3.0))
    x0, x1 = int(np.floor(x)) - radius, int(np.floor(x)) + radius + 1
    y0, y1 = int(np.floor(y)) - radius, int(np.floor(y)) + radius + 1
    if x1 <= 0 or y1 <= 0 or x0 >= w or y0 >= h:
        return
    xa, xb = max(x0, 0), min(x1, w)
    ya, yb = max(y0, 0), min(y1, h)
    gx = np.arange(xa, xb) + 0.5 - x
    gy = np.arange(ya, yb) + 0.5 - y
    image[ya:yb, xa:xb] += amplitude * np.exp(-(gy[:, None] ** 2 + gx[None, :] ** 2) / (2.0 * sigma * sigma))


def line(image, x0, y0, x1, y1, sigma, amplitude):
    # 一小段粗细为 sigma 的线：沿线每隔半个 sigma 叠一个点，叠出来的峰值大约就是 amplitude。
    length = float(np.hypot(x1 - x0, y1 - y0))
    steps = max(int(np.ceil(length / (sigma * 0.5))), 1)
    for i in range(steps + 1):
        t = i / steps
        splat(image, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, sigma, amplitude * (0.42 if steps > 1 else 1.0))


def make_streaks(rng, cell_w=64, cell_h=256, count=4):
    out = np.zeros((cell_h, cell_w * count))
    ys = (np.arange(cell_h) + 0.5) / cell_h   # 0=顶(拖尾)，1=底(头，雨往下落)
    xs = np.arange(cell_w) + 0.5 - cell_w * 0.5
    for i in range(count):
        sigma = [4.2, 4.8, 3.6, 3.0][i]
        # 两头收尖：尾巴长而淡，头部短而亮。
        tail = np.clip(ys / 0.55, 0.0, 1.0) ** 1.6
        head = np.clip((1.0 - ys) / 0.10, 0.0, 1.0) ** 0.8
        envelope = tail * head
        if i == 1:      # 水珠振荡带来的一节一节的亮度
            envelope *= 0.62 + 0.38 * np.sin(ys * np.pi * 9.0 + 0.7) ** 2
        elif i == 2:    # 中间断开的两段
            envelope *= 1.0 - 0.85 * np.exp(-((ys - 0.52) / 0.07) ** 2)
            envelope *= 0.75 + 0.25 * np.sin(ys * np.pi * 5.0) ** 2
        elif i == 3:    # 细而淡，稍微弯一点
            envelope *= 0.7
        width = sigma * (0.55 + 0.45 * np.clip(ys / 0.8, 0.0, 1.0))   # 尾巴细，头粗
        bend = (np.sin(ys * np.pi * 1.3 + i) * 1.2) if i == 3 else np.zeros_like(ys)
        profile = np.exp(-((xs[None, :] - bend[:, None]) ** 2) / (2.0 * width[:, None] ** 2))
        # 中心更亮的细芯
        core = np.exp(-((xs[None, :] - bend[:, None]) ** 2) / (2.0 * (width[:, None] * 0.38) ** 2))
        cell = (profile * 0.55 + core * 0.45) * envelope[:, None]
        out[:, i * cell_w:(i + 1) * cell_w] = cell / cell.max() * [1.0, 1.0, 0.95, 0.8][i]
    return out


def border_fade(n, margin):
    ramp = np.clip(np.minimum(np.arange(n) + 0.5, n - np.arange(n) - 0.5) / (margin * n), 0.0, 1.0)
    ramp = ramp * ramp * (3.0 - 2.0 * ramp)
    return ramp[:, None] * ramp[None, :]


def make_rain_sheet(n, rng, count=70):
    out = np.zeros((n, n))
    for _ in range(count):
        x = rng.uniform(0.04, 0.96) * n
        length = rng.uniform(0.10, 0.30) * n
        y0 = rng.uniform(0.02, 0.98) * n - length * 0.5
        sigma = rng.uniform(0.7, 1.25)
        amp = rng.uniform(0.35, 1.0)
        steps = int(length / 1.5)
        for s in range(steps + 1):
            t = s / max(steps, 1)
            fade = min(t / 0.6, 1.0) ** 1.4 * min((1.0 - t) / 0.12, 1.0)
            splat(out, x, y0 + length * t, sigma, amp * fade * 0.55)
    out = np.clip(out, 0.0, 1.0)
    return out * border_fade(n, 0.10)


def make_splash(rng, cell=256, columns=8, variants=4, frames=16):
    # 按真实尺寸画：一格 SPLASH_CELL_METERS 见方，相机略微俯视(20 度)，水冠的口看上去是个扁椭圆。
    atlas = np.zeros((cell * columns, cell * columns))
    meters_per_pixel = SPLASH_CELL_METERS / cell
    ground = cell * (1.0 - SPLASH_GROUND)          # 落点所在的像素行(y 向下)
    center = cell * 0.5
    life = 0.26                                     # 这 16 帧代表的秒数
    gravity = 9.8
    elevation = np.radians(20.0)
    cos_e, sin_e = np.cos(elevation), np.sin(elevation)
    thick = cell / 128.0                            # 线条粗细跟着分辨率走

    def project(x, y, z):
        # x 向右、y 朝相机、z 向上(米) -> 像素。离相机近的点在画面上更低。
        return center + x / meters_per_pixel, ground - (z * cos_e - y * sin_e) / meters_per_pixel

    for v in range(variants):
        crown_radius = rng.uniform(0.016, 0.024)    # 米：水冠最后摊开的半径
        crown_height = rng.uniform(0.012, 0.020)
        crown_phase = rng.uniform(0.0, 6.28, 3)
        drops = []
        for _ in range(int(rng.integers(12, 20))):
            azimuth = rng.uniform(0.0, 2.0 * np.pi)
            lift = np.radians(rng.uniform(48.0, 84.0))
            speed = rng.uniform(0.55, 1.25)
            # (方位角, 水平速度, 竖直速度, 粗细, 起跳延迟, 亮度)
            drops.append((azimuth, np.cos(lift) * speed, np.sin(lift) * speed, rng.uniform(0.9, 1.6) * thick,
                          rng.uniform(0.0, 0.03), rng.uniform(0.55, 1.0)))
        # 中心回弹的小水柱(Worthington jet)，一半的水花有。
        jet_height = rng.uniform(0.02, 0.04) if v % 2 == 0 else 0.0
        for f in range(frames):
            t = (f + 0.5) / frames * life
            u = t / life
            image = np.zeros((cell, cell))
            # 落点的一小团亮斑，头两帧。
            if u < 0.15:
                splat(image, center, ground - 1.5 * thick, 2.2 * thick * (1.0 + u * 6.0), 0.9 * (1.0 - u / 0.15))
            # 贴着地面往外扩的一圈水纹。
            ring_radius = crown_radius * (0.6 + 2.2 * u)
            ring_fade = (1.0 - u) ** 1.5
            for a in np.linspace(0.0, 2.0 * np.pi, 160, endpoint=False):
                px, py = project(np.cos(a) * ring_radius, np.sin(a) * ring_radius, 0.0)
                splat(image, px, py, 0.9 * thick, 0.10 * ring_fade)
            # 水冠：一圈往外摊、先升后塌的薄壁，口上一圈更厚更亮。
            radius = crown_radius * np.sqrt(min(u * 1.5, 1.0))
            rise = np.sin(np.pi * min(u / 0.6, 1.0)) ** 0.8
            wall_fade = max(1.0 - u / 0.65, 0.0) ** 0.8
            if wall_fade > 0.0 and rise > 0.0:
                for a in np.linspace(0.0, 2.0 * np.pi, 200, endpoint=False):
                    wobble = 0.7 + 0.3 * np.sin(a * 5.0 + crown_phase[0]) * np.sin(a * 3.0 + crown_phase[1])
                    top = crown_height * rise * max(wobble, 0.25)
                    samples = max(int(top / meters_per_pixel / (0.8 * thick)), 1)
                    for k in range(samples + 1):
                        h = top * k / samples
                        lean = 1.0 + 0.5 * (h / max(crown_height, 1e-6))    # 壁往外翻
                        px, py = project(np.cos(a) * radius * lean, np.sin(a) * radius * lean, h)
                        rim = 0.35 + 1.4 * (k / samples) ** 4
                        splat(image, px, py, 0.8 * thick, 0.030 * wall_fade * rim)
            # 水冠口上甩出去的水珠：抛物线，画成这一帧里走过的一小段(运动模糊)。
            drop_fade = min((1.0 - u) / 0.35, 1.0)
            for azimuth, vh, vz, sigma, delay, amp in drops:
                td = t - delay
                if td <= 0.0:
                    continue
                dt = life / frames * 0.8

                def pos(tt):
                    r = crown_radius * 0.8 + vh * tt
                    z = crown_height * 0.7 + vz * tt - 0.5 * gravity * tt * tt
                    return project(np.cos(azimuth) * r, np.sin(azimuth) * r, z), z

                (x1, y1), z1 = pos(td)
                (x0, y0), _ = pos(max(td - dt, 0.0))
                if z1 < 0.0:
                    continue
                line(image, x0, y0, x1, y1, sigma, 0.9 * amp * drop_fade)
            if jet_height > 0.0 and u > 0.2:
                j = np.sin(np.pi * min((u - 0.2) / 0.78, 1.0)) ** 0.7
                top = jet_height * j
                samples = max(int(top / meters_per_pixel / thick), 1)
                for k in range(samples + 1):
                    q = k / samples
                    px, py = project(0.0, 0.0, top * q)
                    splat(image, px, py, (1.5 - 0.8 * q) * thick, 0.20 * j)
                px, py = project(0.0, 0.0, top + 0.003)
                splat(image, px, py, 1.5 * thick, 0.8 * j)                 # 顶上掐出来的一颗水珠
            image *= border_fade(cell, 0.06)
            col = f % columns
            row = v * 2 + f // columns
            atlas[row * cell:(row + 1) * cell, col * cell:(col + 1) * cell] = image
    return np.clip(atlas, 0.0, 1.0)


def make_flakes(rng, cell=128, columns=4, rows=2):
    out = np.zeros((cell * rows, cell * columns))
    ys, xs = np.mgrid[0:cell, 0:cell]
    px = (xs + 0.5) / cell - 0.5
    py = (ys + 0.5) / cell - 0.5
    radius = np.hypot(px, py)
    window = np.clip((0.48 - radius) / 0.14, 0.0, 1.0)
    window = window * window * (3.0 - 2.0 * window)
    for index in range(columns * rows):
        image = np.exp(-(radius / 0.15) ** 2)
        # 几个贴在一起的小团，雪花是不规则的絮状。
        for _ in range(int(rng.integers(3, 7))):
            angle = rng.uniform(0.0, 2.0 * np.pi)
            offset = rng.uniform(0.06, 0.2)
            size = rng.uniform(0.05, 0.11)
            image += rng.uniform(0.45, 0.9) * np.exp(
                -((px - np.cos(angle) * offset) ** 2 + (py - np.sin(angle) * offset) ** 2) / (size * size))
        if index >= columns * rows - 2:
            # 两种带一点六角枝杈的(近处的大雪花能看出形状)，很淡。
            base = rng.uniform(0.0, np.pi / 3.0)
            theta = np.arctan2(py, px)
            arms = np.cos((theta - base) * 3.0) ** 2
            image += 0.55 * arms ** 2 * np.exp(-(radius / 0.21) ** 2) * np.clip(radius / 0.06, 0.0, 1.0)
        image = image / image.max()
        image = np.clip(image * 1.15, 0.0, 1.0) ** 1.3
        image *= window
        col = index % columns
        row = index // columns
        out[row * cell:(row + 1) * cell, col * cell:(col + 1) * cell] = image
    return out


def make_snow_sheet(n, rng, count=110):
    # 远处一个粒子画一小片雪幕：点要大、要稀，贴图被缩小好几倍之后还是一颗颗的点，不糊成一团。
    out = np.zeros((n, n))
    for _ in range(count):
        x = rng.uniform(0.08, 0.92) * n
        y = rng.uniform(0.08, 0.92) * n
        sigma = rng.uniform(1.3, 2.6) * (n / 512.0)
        splat(out, x, y, sigma, rng.uniform(0.45, 1.0))
    out = np.clip(out, 0.0, 1.0)
    return out * border_fade(n, 0.08)


def make_lightning(rng, cell_w=256, cell_h=1024, count=4):
    # 闪电：count 条并排，每条一格(上=云底，下=地面)。主干是一路往下、左右乱拐的折线，沿途分出几条越来越细的叉；
    # 画成细亮的芯，再叠三层越来越宽、越来越淡的光晕(宽的那两层很淡：近处的闪电贴图被放得很大，光晕重了就糊成一根白柱)。
    from PIL import ImageDraw
    ss = 3

    def blur(array, sigma):
        # 可分离的高斯模糊(边上补 0，不回绕)
        radius = int(sigma * 3.0 + 1.0)
        kernel = np.exp(-0.5 * (np.arange(-radius, radius + 1) / sigma) ** 2)
        kernel /= kernel.sum()
        out = np.apply_along_axis(lambda row: np.convolve(row, kernel, mode="same"), 1, array)
        return np.apply_along_axis(lambda col: np.convolve(col, kernel, mode="same"), 0, out)

    sheet = np.zeros((cell_h, cell_w * count))
    for index in range(count):
        width, height = cell_w * ss, cell_h * ss
        core = Image.new("F", (width, height), 0.0)
        draw = ImageDraw.Draw(core)
        margin = width * 0.14

        def bolt(x, y, heading, budget, strength, depth):
            angle = heading
            while y < height - 2 * ss and budget > 0.0:
                step = rng.uniform(9.0, 20.0) * ss
                angle += rng.normal(0.0, 0.42)
                angle += (heading - angle) * 0.35                 # 拐来拐去但大方向不变
                nx = x + np.sin(angle) * step
                ny = y + abs(np.cos(angle)) * step
                if nx < margin or nx > width - margin:              # 别出格：主干往回拐，分叉到这就断
                    if depth > 0:
                        break
                    angle = -angle
                    nx = x + np.sin(angle) * step
                draw.line([(x, y), (nx, ny)], fill=float(strength), width=max(1, int(round(strength * 2.4 * ss))))
                if depth < 2 and rng.random() < (0.11 if depth == 0 else 0.06) and y > height * 0.06:
                    side = rng.choice([-1.0, 1.0])
                    bolt(nx, ny, heading + side * rng.uniform(0.45, 1.0), height * rng.uniform(0.06, 0.28), strength * rng.uniform(0.35, 0.55), depth + 1)
                x, y = nx, ny
                budget -= step
            return x, y

        bolt(width * rng.uniform(0.38, 0.62), 0.0, rng.uniform(-0.12, 0.12), height * 4.0, 1.0, 0)
        small = np.asarray(core.resize((cell_w, cell_h), Image.BOX), dtype=np.float64)
        image = small / (small.max() + 1e-9)
        for radius, weight in ((1.5, 0.50), (4.0, 0.12), (12.0, 0.03)):
            blurred = blur(small, radius)
            image = image + blurred / (blurred.max() + 1e-9) * weight
        image = np.clip(image, 0.0, 1.0)
        xs = np.arange(cell_w)
        image *= np.clip(np.minimum(xs, cell_w - 1 - xs) / 10.0, 0.0, 1.0)[None, :]   # 两侧收到 0，相邻两格不串色
        sheet[:, index * cell_w:(index + 1) * cell_w] = image
    return sheet


def make_trail_foot(width=64, height=128):
    # 一只鞋底(脚尖朝上)：前掌一个大椭圆、后跟一个小椭圆，中间足弓细一点连起来。R=形状(边上软 2 个像素)，G 全 1，B 全 0。
    # 痕迹组件把它不透明地盖进痕迹图：颜色乘(深度, 高度)，所以 R 得到"深度×形状"，G 整块都是高度(混合的话边上的高度会被旧值带偏)。
    ys, xs = np.mgrid[0:height, 0:width]
    u = (xs + 0.5) / width - 0.5
    v = (ys + 0.5) / height
    ball = ((u / 0.40) ** 2 + ((v - 0.30) / 0.26) ** 2)
    heel = ((u / 0.31) ** 2 + ((v - 0.80) / 0.15) ** 2)
    arch = ((u + 0.03) / 0.24) ** 2 + ((v - 0.56) / 0.30) ** 2
    inside = np.minimum(np.minimum(ball, heel), arch)
    alpha = np.clip((1.0 - inside) * 9.0, 0.0, 1.0)
    out = np.ones((height, width, 4))
    out[..., 0] = alpha
    out[..., 2] = 0.0
    return out


def make_trail_tyre(width=32, height=8):
    # 一段轮胎印(沿 y 方向走)：横向中间实、两边软，带两道浅一点的花纹沟。通道同脚印：R=形状，G 全 1，B 全 0。
    xs = (np.arange(width) + 0.5) / width - 0.5
    profile = np.clip((0.5 - np.abs(xs)) * 7.0, 0.0, 1.0)
    profile *= 1.0 - 0.30 * np.exp(-((np.abs(xs) - 0.17) / 0.035) ** 2)
    out = np.ones((height, width, 4))
    out[..., 0] = profile[None, :]
    out[..., 2] = 0.0
    return out


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("out")
    parser.add_argument("--seed", type=int, default=20261222)
    args = parser.parse_args()
    os.makedirs(args.out, exist_ok=True)
    rng = np.random.default_rng(args.seed)

    field = make_field(512, rng)
    save(os.path.join(args.out, "T_WeatherField.png"), field)
    # 涟漪用自己的随机流。它原来从公用的随机流里取 144 个数，这里照样跳过这么多：后面几张贴图才和以前逐像素一样。
    ripple = make_ripple(512, np.random.default_rng(args.seed + 1))
    rng.uniform(size=144)
    save(os.path.join(args.out, "T_WeatherRipple.png"), ripple)
    snow = make_snow_detail(512, rng)
    save(os.path.join(args.out, "T_SnowDetail.png"), snow)
    streaks = make_streaks(rng)
    save(os.path.join(args.out, "T_RainStreak.png"), streaks)
    save(os.path.join(args.out, "T_RainSheet.png"), make_rain_sheet(512, rng))
    splash = make_splash(rng)
    save(os.path.join(args.out, "T_RainSplash.png"), splash)
    flakes = make_flakes(rng)
    save(os.path.join(args.out, "T_SnowFlake.png"), flakes)
    save(os.path.join(args.out, "T_SnowSheet.png"), make_snow_sheet(512, rng))
    save(os.path.join(args.out, "T_TrailFoot.png"), make_trail_foot())
    save(os.path.join(args.out, "T_TrailTyre.png"), make_trail_tyre())
    # 闪电用自己的随机流，同涟漪：不动公用的那一个，前面几张贴图不受影响。
    save(os.path.join(args.out, "T_LightningBolt.png"), make_lightning(np.random.default_rng(args.seed + 2)))

    # 预览：各通道拆开看。
    save(os.path.join(args.out, "preview_field_height.png"), field[..., 0])
    save(os.path.join(args.out, "preview_field_puddle30.png"), (field[..., 0] < 0.3).astype(float))
    save(os.path.join(args.out, "preview_field_grain.png"), field[..., 3])
    save(os.path.join(args.out, "preview_ripple.png"), ripple[..., :3])
    save(os.path.join(args.out, "preview_snow_normal.png"),
         np.dstack([snow[..., 0], snow[..., 1], np.ones_like(snow[..., 0])]))
    light = np.array([0.5, 0.5, 0.7])
    light /= np.linalg.norm(light)
    nx = (snow[..., 0] - 0.5) * 2.0
    ny = (snow[..., 1] - 0.5) * 2.0
    nz = np.sqrt(np.clip(1.0 - nx * nx - ny * ny, 0.0, 1.0))
    save(os.path.join(args.out, "preview_snow_lit.png"), np.clip(nx * light[0] + ny * light[1] + nz * light[2], 0.0, 1.0))
    print("WEATHER textures done ->", args.out)


if __name__ == "__main__":
    main()
