# 坦克贴图降采样(2026-12-10)：原贴图全是4096x4096且uasset里存的是无损原图(29张共362MB)，缩小后重新导入到原资产上。
#   python -X utf8 downsample_tank_textures.py            (迷你工程编辑器要关着)
# 三步：UE导出原图(tank_texture_io.py, export) -> 这里用Pillow缩小 -> UE重新导入并恢复贴图设置(import)。
# 外观4套(车体Hull/炮塔Turret/履带Track/细节Detail)缩到EXTERIOR_SIZE，内饰3套(名字里带_In_)缩到INTERIOR_SIZE。
# 想更小：把EXTERIOR_SIZE也改成1024再跑一遍(只能越缩越小，原图不保留；要回到4K得重新从Fab下载)。
# 法线图(名字以_N结尾)缩小后逐像素重新归一化。
import json
import os
import subprocess
import sys

import numpy as np
from PIL import Image

EXTERIOR_SIZE = 2048
INTERIOR_SIZE = 1024
HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.normpath(os.path.join(HERE, '..', 'Sample.uproject'))
RIG = os.path.normpath(os.path.join(HERE, '..', 'Saved', 'TankRig'))
UE = r'C:\Workspace\UE5\Engine\UE_5.7\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
Image.MAX_IMAGE_PIXELS = None


def run_ue(step):
    env = dict(os.environ, TANK_TEX_STEP=step)
    script = os.path.join(HERE, 'tank_texture_io.py').replace('\\', '/')
    out = subprocess.run([UE, PROJECT, '-ExecutePythonScript=' + script, '-unattended', '-stdout', '-FullStdOutLogOutput', '-nosplash'],
                         env=env, capture_output=True, text=True, encoding='utf-8', errors='replace').stdout
    lines = [l.split('TANKTEX ', 1)[1] for l in out.splitlines() if 'TANKTEX ' in l]
    print('\n'.join('  [ue %s] %s' % (step, l) for l in lines))
    if not lines or lines[-1] != 'done ok':
        sys.exit('UE step %s failed' % step)


def shrink(name, src, dst):
    target = INTERIOR_SIZE if '_In_' in name else EXTERIOR_SIZE
    im = Image.open(src)
    if max(im.size) <= target:
        im.save(dst)
        return im.size, im.size, im.mode
    scale = target / max(im.size)
    size = (max(1, round(im.size[0] * scale)), max(1, round(im.size[1] * scale)))
    if im.mode in ('I;16', 'I'):                           # 16位灰度：Pillow的Lanczos不支持，转浮点缩
        small = Image.fromarray(np.asarray(im, dtype=np.float32), 'F').resize(size, Image.LANCZOS)
        out = Image.fromarray(np.clip(np.asarray(small), 0, 65535).astype(np.uint16))
    else:
        out = im.resize(size, Image.LANCZOS)
        if name.endswith('_N') and out.mode in ('RGB', 'RGBA'):
            arr = np.asarray(out, dtype=np.float32)
            v = arr[..., :3] / 127.5 - 1.0
            v /= np.maximum(np.linalg.norm(v, axis=2, keepdims=True), 1e-6)
            arr[..., :3] = np.clip((v + 1.0) * 127.5, 0, 255)
            out = Image.fromarray(arr.astype(np.uint8), out.mode)
    out.save(dst)
    return im.size, out.size, im.mode


def main():
    print('step 1/3: export sources from UE')
    run_ue('export')
    table = json.load(open(os.path.join(RIG, 'tex', 'settings.json'), encoding='utf-8'))
    os.makedirs(os.path.join(RIG, 'tex_small'), exist_ok=True)
    print('step 2/3: resize')
    for name in sorted(table):
        old, new, mode = shrink(name, os.path.join(RIG, 'tex', name + '.png'), os.path.join(RIG, 'tex_small', name + '.png'))
        print('  %-28s %s %s -> %s' % (name, mode, old, new))
    print('step 3/3: reimport into UE')
    run_ue('import')


if __name__ == '__main__':
    main()
