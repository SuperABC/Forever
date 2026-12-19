# 合成坦克的两个音效(16位单声道 WAV，只用 numpy)，写到 Saved/TankSound/：
#   tank_fire.wav        开炮：尖锐的炮口爆音 + 厚实的中频轰响 + 低频冲击 + 一小段回声
#   tank_explosion.wav   炮弹爆炸：宽频的爆裂 + 中低频的轰隆 + 碎片落地的零星脆响 + 较长的回声
# 之后 make_tank_blueprints.py(在主工程的编辑器里跑)把它们导入成 /Sample/T-34-85/Sound/tank_fire、tank_explosion。
#
# 为什么不直接用主程序的 rocket_launch / rocket_explosion(2026-12-10 试过)：rocket_explosion 约 97% 的能量在 120Hz 以下，
# 小音箱和笔记本喇叭基本放不出来，听上去像没有声音；rocket_launch 是一段"嘶"的气流声，不像开炮。
# 这里两个音效都把主要能量放在 150Hz~3kHz，低频只当点缀。合成用的小函数借用主工程的 Tools/Internal/SoundGen/soundgen.py。
#
#   python -X utf8 make_tank_sounds.py
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.normpath(os.path.join(HERE, '..', '..', '..', '..', '..', 'Forever_UE', 'Tools', 'Internal', 'SoundGen')))
import soundgen as sg  # noqa: E402

OUT = os.path.normpath(os.path.join(HERE, '..', 'Saved', 'TankSound'))
SR = sg.SR


def loud(x, drive=2.5):
    """最后再软削波一次：峰值不变的前提下把平均响度提上去(合成音效峰值都归一到 0.9，响不响看的是平均能量)。"""
    return np.tanh(x * drive / (np.max(np.abs(x)) + 1e-9))


def tank_fire():
    length = 1.9
    out = np.zeros(int(length * SR))
    # 炮口爆音：很短的高频噪声
    sg.mix_at(out, sg.fft_filter(sg.noise(0.25), low=1800) * sg.decay(0.25, 0.012, 0.0002), 0, 1.6)
    # 主体：中频噪声(200~1800Hz)，衰减约 0.15 秒，这是"轰"的一声听得见的部分
    sg.mix_at(out, sg.fft_filter(sg.noise(0.9), low=200, high=1800) * sg.decay(0.9, 0.15, 0.0005), 0, 1.4)
    # 低频冲击：低通噪声 + 一点下滑的正弦，只当点缀
    sg.mix_at(out, sg.fft_filter(sg.noise(0.8), high=260, low=50) * sg.decay(0.8, 0.22, 0.001), 0, 0.9)
    sg.mix_at(out, sg.sweep(0.7, 140, 55, 0.2), 0, 0.35)
    # 饱和一下，听起来更密更硬
    out = np.tanh(out * 3.0 / (np.max(np.abs(out)) + 1e-9))
    # 金属回响(炮膛/车体)：窄带噪声的尾巴
    ring = sg.fft_filter(sg.noise(0.9), low=500, high=1400) * sg.decay(0.9, 0.28, 0.02)
    sg.mix_at(out, ring, 0.03, 0.12)
    return loud(sg.reverb(out, 1.0, 0.28, 0.28))


def tank_explosion():
    length = 2.6
    out = np.zeros(int(length * SR))
    # 起爆：宽频爆裂
    sg.mix_at(out, sg.fft_filter(sg.noise(0.3), low=1200) * sg.decay(0.3, 0.025, 0.0002), 0, 1.2)
    sg.mix_at(out, sg.fft_filter(sg.noise(1.0), low=150, high=2500) * sg.decay(1.0, 0.2, 0.0005), 0, 1.5)
    # 轰隆：中低频噪声，衰减慢一些
    sg.mix_at(out, sg.fft_filter(sg.noise(1.8), low=70, high=500) * sg.decay(1.8, 0.45, 0.002), 0, 1.0)
    sg.mix_at(out, sg.sweep(1.0, 110, 40, 0.35), 0, 0.3)
    out = np.tanh(out * 2.8 / (np.max(np.abs(out)) + 1e-9))
    # 碎片落地
    for _ in range(45):
        at = 0.18 + sg.rng.random() * 1.7
        tick = sg.fft_filter(sg.noise(0.03), low=1200, high=6000) * sg.decay(0.03, 0.004, 0.0002)
        sg.mix_at(out, tick, at, 0.22 * np.exp(-at / 0.8))
    return loud(sg.reverb(out, 1.4, 0.32, 0.45))


def report(name, samples):
    f = samples.astype(np.float64) / 32767
    spec = np.abs(np.fft.rfft(f)) ** 2
    freqs = np.fft.rfftfreq(len(f), 1.0 / SR)
    total = spec.sum() + 1e-12
    print('%-16s %.2fs  peak %.2f  rms %.3f  rms(first 0.3s) %.3f  energy <120Hz %2.0f%%  150Hz~3kHz %2.0f%%' % (
        name, len(f) / SR, np.abs(f).max(), np.sqrt((f ** 2).mean()), np.sqrt((f[:int(SR * 0.3)] ** 2).mean()),
        spec[freqs < 120].sum() / total * 100, spec[(freqs >= 150) & (freqs <= 3000)].sum() / total * 100))


def main():
    os.makedirs(OUT, exist_ok=True)
    for name, function in (('tank_fire', tank_fire), ('tank_explosion', tank_explosion)):
        samples = sg.finish(function())
        sg.write_wav(os.path.join(OUT, name + '.wav'), samples)
        report(name, samples)
    print('written to', OUT)


if __name__ == '__main__':
    main()
