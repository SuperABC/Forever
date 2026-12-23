"""Synthesize placeholder sound effects as 16-bit WAV files (numpy only): mono, except the stereo weather loops.

Usage: python soundgen.py [out_dir] [name,name,...]
Each sound is a function below; tweak the constants at the top of the function and rerun.
"""
import sys
import wave
from pathlib import Path

import numpy as np

SR = 44100
rng = np.random.default_rng(1234)


def t_axis(duration):
    return np.arange(int(duration * SR)) / SR


def noise(duration):
    return rng.standard_normal(int(duration * SR))


def decay(duration, tau, attack=0.0005):
    """Exponential decay envelope with a short linear attack so there is no click at the start."""
    t = t_axis(duration)
    env = np.exp(-t / tau)
    if attack > 0:
        env *= np.minimum(1.0, t / attack)
    return env


def fft_filter(x, low=None, high=None):
    """Brick-wall band filter in the frequency domain with a short cosine transition (cheap, zero phase)."""
    spec = np.fft.rfft(x)
    freqs = np.fft.rfftfreq(len(x), 1.0 / SR)
    gain = np.ones_like(freqs)
    if high is not None:   # low-pass: pass below `high`
        gain *= 1.0 / (1.0 + (freqs / high) ** 4)
    if low is not None:    # high-pass: pass above `low`
        gain *= 1.0 / (1.0 + (low / np.maximum(freqs, 1e-6)) ** 4)
    return np.fft.irfft(spec * gain, len(x))


def sweep(duration, f0, f1, tau):
    """Sine whose frequency glides exponentially f0 -> f1, with decay envelope."""
    t = t_axis(duration)
    freq = f1 + (f0 - f1) * np.exp(-t / (duration * 0.25))
    phase = 2 * np.pi * np.cumsum(freq) / SR
    return np.sin(phase) * decay(duration, tau)


def reverb(x, tail, mix, tau):
    """Convolve with an exponentially decaying noise impulse response (FFT convolution)."""
    ir = noise(tail) * decay(tail, tau, attack=0.002)
    ir = fft_filter(ir, high=6000)
    n = len(x) + len(ir)
    wet = np.fft.irfft(np.fft.rfft(x, n) * np.fft.rfft(ir, n), n)
    wet *= np.max(np.abs(x)) / (np.max(np.abs(wet)) + 1e-9)
    out = np.zeros(n)
    out[:len(x)] += x
    return out + wet * mix


def mix_at(dst, src, offset_s, gain=1.0):
    i = int(offset_s * SR)
    j = min(len(dst), i + len(src))
    dst[i:j] += src[:j - i] * gain


def gunshot(crack_tau, crack_gain, body_tau, body_low, thump_f0, thump_f1, thump_tau, thump_gain,
            tail, tail_mix, tail_tau, length, tonal=0.15):
    """Generic firearm: sharp high-frequency crack + filtered noise body + low thump + room tail."""
    out = np.zeros(int(length * SR))
    # A real shot is a broadband noise transient, not a pitched drum hit: the "boom" is low-passed
    # noise, the tonal sine is only a faint hint, and the sum is saturated so it sounds harsh and dense.
    crack = fft_filter(noise(0.3), low=1500) * decay(0.3, crack_tau * 0.4, 0.0002)
    body = fft_filter(noise(0.6), high=body_low * 1.5, low=250) * decay(0.6, body_tau * 0.7, 0.0003)
    boom = fft_filter(noise(0.6), high=thump_f0 * 2.5) * decay(0.6, thump_tau, 0.001)
    hint = sweep(0.5, thump_f0, thump_f1, thump_tau)
    mix_at(out, crack, 0, crack_gain * 1.5)
    mix_at(out, body, 0, 1.0)
    mix_at(out, boom, 0, thump_gain * 1.2)
    mix_at(out, hint, 0, thump_gain * tonal)
    out = np.tanh(out * 2.5 / (np.max(np.abs(out)) + 1e-9))
    return reverb(out, tail, tail_mix, tail_tau)


def pistol():
    return gunshot(0.012, 1.0, 0.045, 3500, 220, 70, 0.07, 0.8, 0.35, 0.18, 0.09, 0.4)


def rifle():
    return gunshot(0.015, 1.1, 0.07, 3000, 170, 55, 0.09, 1.0, 0.6, 0.25, 0.15, 0.6)


def shotgun():
    return gunshot(0.02, 1.0, 0.14, 2400, 130, 38, 0.16, 1.6, 0.8, 0.3, 0.2, 0.8)


def sniper():
    return gunshot(0.02, 1.3, 0.12, 2800, 110, 32, 0.22, 1.8, 1.8, 0.45, 0.45, 1.8)


def camera():
    """Two-stage shutter: sharp click, then a softer lower click about 70 ms later."""
    out = np.zeros(int(0.25 * SR))

    def click(brightness, gain):
        n = fft_filter(noise(0.03), low=1800, high=brightness) * decay(0.03, 0.004, 0.0002)
        body = np.sin(2 * np.pi * 380 * t_axis(0.03)) * decay(0.03, 0.006, 0.0002)
        return (n + 0.5 * body) * gain

    mix_at(out, click(7000, 1.0), 0.0)
    mix_at(out, click(4500, 0.6), 0.07)
    return out


def grenade():
    """Explosion: crack, deep boom, rumbling noise, scattered debris ticks, long tail."""
    length = 2.2
    out = np.zeros(int(length * SR))
    mix_at(out, fft_filter(noise(0.4), low=1500) * decay(0.4, 0.03), 0, 0.9)
    mix_at(out, fft_filter(noise(1.6), high=1100, low=40) * decay(1.6, 0.35, 0.003), 0, 1.1)
    mix_at(out, sweep(1.2, 95, 24, 0.4), 0, 2.2)
    for _ in range(40):   # debris falling back down
        at = 0.15 + rng.random() * 1.6
        tick = fft_filter(noise(0.02), low=1500, high=6000) * decay(0.02, 0.003, 0.0002)
        mix_at(out, tick, at, 0.25 * np.exp(-at / 0.9))
    return reverb(out, 1.5, 0.35, 0.5)


def smoke():
    """Pop of the canister followed by a long gas hiss."""
    length = 2.8
    out = np.zeros(int(length * SR))
    mix_at(out, sweep(0.15, 260, 80, 0.04), 0, 1.2)
    mix_at(out, fft_filter(noise(0.1), low=800, high=5000) * decay(0.1, 0.02), 0, 0.8)
    n = int(2.6 * SR)
    t = np.arange(n) / SR
    env = np.minimum(1.0, t / 0.12) * np.exp(-t / 1.1)
    hiss = fft_filter(noise(2.6), low=2200, high=9000)
    flutter = 1.0 + 0.25 * np.sin(2 * np.pi * 7 * t + rng.random() * 6.28)
    mix_at(out, hiss * env * flutter, 0.04, 0.55)
    return out


def resample(x, ratio):
    """Change pitch (and length) by `ratio` with linear interpolation; ratio > 1 is higher and shorter."""
    idx = np.arange(0, len(x) - 1, ratio)
    return np.interp(idx, np.arange(len(x)), x)


def rifle_shot():
    """One round without the long room tail: crack, body and thump only."""
    return gunshot(0.015, 1.1, 0.07, 3000, 170, 55, 0.09, 1.0, 0.15, 0.1, 0.06, 0.3)


def rifle_burst(shots=15, interval=0.1):
    """Automatic fire. Every round is synthesized from fresh noise with its own randomized crack
    length, body brightness, thump pitch, level, pitch shift and timing, so no two rounds match.
    One sustained tail layer sits under the whole burst instead of one tail per round."""
    out = np.zeros(int((shots * interval + 1.5) * SR))
    for i in range(shots):
        u = rng.uniform
        shot = gunshot(0.015 * u(0.85, 1.2), u(0.85, 1.15), 0.07 * u(0.8, 1.25), 3000 * u(0.8, 1.25),
                       170 * u(0.9, 1.1), 55 * u(0.9, 1.1), 0.09 * u(0.85, 1.2), u(0.8, 1.15),
                       0.15, 0.1, 0.06, 0.3)
        shot = resample(shot, u(0.95, 1.05))
        gain = u(0.75, 1.0)
        if rng.random() < 0.1:      # now and then a slightly weaker round
            gain *= 0.8
        at = max(0.0, i * interval + u(-0.005, 0.005))
        mix_at(out, shot, at, gain)
    end = (shots - 1) * interval
    t = t_axis(len(out) / SR)
    env = np.minimum(1.0, t / 0.04) * np.where(t < end, 1.0, np.exp(-(t - end) / 0.3))
    tail = fft_filter(noise(len(out) / SR), low=180, high=1800) * env
    out += tail * 0.1 * np.max(np.abs(out))
    return reverb(out, 0.5, 0.15, 0.12)


def rifle_burst_naive(shots=15, interval=0.1):
    """For comparison: the full single-shot rifle.wav (with its long tail) layered at every round."""
    shot = rifle()
    out = np.zeros(int((shots * interval) * SR) + len(shot))
    for i in range(shots):
        mix_at(out, shot, i * interval)
    return out


def rocket_launch():
    """Rocket motor ignition: dull boom, rising whoosh and a hiss that fades into the distance."""
    length = 1.6
    out = np.zeros(int(length * SR))
    mix_at(out, fft_filter(noise(0.6), high=500, low=40) * decay(0.6, 0.18, 0.002), 0, 1.4)
    n = int(1.4 * SR)
    t = np.arange(n) / SR
    env = np.minimum(1.0, t / 0.08) * np.exp(-t / 0.5)
    mix_at(out, fft_filter(noise(1.4), low=300, high=3500) * env, 0, 0.9)
    mix_at(out, fft_filter(noise(0.15), low=1500) * decay(0.15, 0.02), 0, 0.6)   # ignition snap
    out = np.tanh(out * 2.0 / (np.max(np.abs(out)) + 1e-9))
    return reverb(out, 0.5, 0.15, 0.15)


def rocket_flight(length=2.0, crossfade=0.3):
    """Seamless loop of the motor roar: crossfade the tail into the head so it repeats without a click."""
    total = length + crossfade
    roar = fft_filter(noise(total), low=120, high=2800)
    rumble = fft_filter(noise(total), low=50, high=250)
    hiss = fft_filter(noise(total), low=2500, high=7000)
    t = t_axis(total)
    flutter = 1.0 + 0.15 * np.sin(2 * np.pi * 9 * t)
    x = roar * flutter + rumble * 1.2 + hiss * 0.25
    n = int(length * SR)
    xf = min(int(crossfade * SR), len(x) - n)
    out = x[:n].copy()
    ramp = np.linspace(0, 1, xf)
    out[:xf] = out[:xf] * ramp + x[n:n + xf] * (1 - ramp)
    return out


def rocket_explosion():
    """Bigger and lower than the grenade: the grenade explosion slowed down by 20 percent."""
    return resample(grenade(), 0.8)


def glass_break():
    """Window pane shattering: a sharp crack, a burst of bright noise, then pieces tinkling onto the ground."""
    length = 1.5
    out = np.zeros(int(length * SR))
    mix_at(out, fft_filter(noise(0.06), low=2500) * decay(0.06, 0.008, 0.0002), 0, 1.0)            # crack
    mix_at(out, fft_filter(noise(0.5), low=3500, high=12000) * decay(0.5, 0.09, 0.001), 0.004, 0.7)   # spray of fragments
    mix_at(out, fft_filter(noise(0.12), low=300, high=1500) * decay(0.12, 0.02), 0, 0.35)          # the pane giving way
    for _ in range(70):   # pieces ringing as they land, denser at the start
        at = 0.03 + rng.random() ** 2 * 1.2
        f = 2200 + rng.random() ** 1.5 * 7500
        dur = 0.05 + rng.random() * 0.12
        t = t_axis(dur)
        ping = (np.sin(2 * np.pi * f * t) + 0.5 * np.sin(2 * np.pi * f * 2.76 * t)) * decay(dur, 0.012 + rng.random() * 0.03, 0.0003)
        mix_at(out, ping, at, (0.10 + rng.random() * 0.22) * np.exp(-at / 0.7))
    return reverb(out, 0.5, 0.12, 0.12)


# ---------------------------------------------------------------------------------------------
# Weather ambience: seamless stereo loops. Everything is built with circular (FFT) operations on a buffer of exactly
# the loop length, so the end runs into the start with no seam at all (no crossfade needed). They use their own random
# generator: the shared one above is consumed in order, and drawing from it here would change every sound after it.
# ---------------------------------------------------------------------------------------------
weather_rng = np.random.default_rng(20261222)


def loop_noise(n, shape):
    """Periodic noise of n samples whose spectrum follows shape(freqs) (amplitude per frequency)."""
    freqs = np.fft.rfftfreq(n, 1.0 / SR)
    spec = (weather_rng.standard_normal(len(freqs)) + 1j * weather_rng.standard_normal(len(freqs))) * shape(freqs)
    spec[0] = 0.0
    x = np.fft.irfft(spec, n)
    return x / (np.sqrt(np.mean(x ** 2)) + 1e-12)


def band(freqs, low, high, order=4):
    """Smooth band-pass amplitude response (Butterworth-like skirts)."""
    f = np.maximum(freqs, 1e-6)
    return 1.0 / np.sqrt(1.0 + (low / f) ** (2 * order)) / np.sqrt(1.0 + (f / high) ** (2 * order))


def loop_wobble(n, cycles, depth):
    """Slow periodic gain wobble (a few whole cycles over the loop, random phases): 1 +- depth."""
    t = np.arange(n) / n
    out = np.zeros(n)
    for c in cycles:
        out += np.sin(2 * np.pi * (c * t + weather_rng.random()))
    return 1.0 + depth * out / len(cycles)


def loop_ticks(n, per_second, low, high, tau_ms, amp_power=2.0):
    """A shower of tiny noise bursts at random moments (drops hitting things), built as a sparse impulse train
    convolved circularly with a few short decaying band-limited kernels."""
    out = np.zeros(n)
    kernels = 6
    for k in range(kernels):
        count = int(per_second * n / SR / kernels)
        train = np.zeros(n)
        np.add.at(train, weather_rng.integers(0, n, count), weather_rng.random(count) ** amp_power)
        tau = tau_ms[0] + (tau_ms[1] - tau_ms[0]) * weather_rng.random()
        length = int(tau / 1000.0 * SR * 6)
        t = np.arange(length) / SR
        centre = low * (high / low) ** weather_rng.random()
        kernel = np.sin(2 * np.pi * centre * t + weather_rng.random() * 6.28) * np.exp(-t / (tau / 1000.0))
        kernel += 0.5 * weather_rng.standard_normal(length) * np.exp(-t / (tau / 2000.0))
        padded = np.zeros(n)
        padded[:length] = kernel
        out += np.fft.irfft(np.fft.rfft(train) * np.fft.rfft(padded), n)
    return out / (np.sqrt(np.mean(out ** 2)) + 1e-12)


def stereo(make):
    """Two independent takes of the same recipe: uncorrelated left/right gives the ambience its width."""
    return np.stack([make(), make()], axis=1)


def weather_rain_light(length=9.0):
    """Light rain: a thin bright hiss with clearly separate drops pattering, a few fatter drips."""
    n = int(length * SR)

    def take():
        hiss = loop_noise(n, lambda f: band(f, 1100, 7000, 2) * (1.0 + 0.5 * band(f, 2500, 5000, 3)))
        patter = loop_ticks(n, 260, 1700, 6500, (1.2, 4.5))
        drips = loop_ticks(n, 7, 500, 1400, (9.0, 22.0), 1.0)
        return (hiss * 0.45 + patter * 0.9 + drips * 0.35) * loop_wobble(n, (1, 2, 3), 0.10)

    return stereo(take)


def weather_rain_heavy(length=10.0):
    """Downpour: a dense roar (low-mid body + broad hiss), drops no longer separable, gusts swelling slowly."""
    n = int(length * SR)

    def take():
        roar = loop_noise(n, lambda f: band(f, 180, 1400, 2))
        hiss = loop_noise(n, lambda f: band(f, 1200, 11000, 2) * (1.0 + 0.5 * band(f, 3000, 6000, 3)))
        patter = loop_ticks(n, 1500, 1500, 8000, (1.0, 3.5))
        splat = loop_ticks(n, 40, 350, 1200, (10.0, 28.0), 1.0)
        return (roar * 0.55 + hiss * 1.0 + patter * 0.7 + splat * 0.35) * loop_wobble(n, (1, 2, 4), 0.16)

    return stereo(take)


def weather_wind(length=12.0):
    """Wind: a low rushing body plus two or three resonant bands whose pitch and loudness glide (the howl).
    Time-varying band-pass filters are run for two passes over the same periodic input and the second pass is kept,
    so the filter state at the end matches the start."""
    n = int(length * SR)
    t = np.arange(n) / n

    def glide(low, high, cycles):
        curve = np.zeros(n)
        for c in cycles:
            curve += np.sin(2 * np.pi * (c * t + weather_rng.random()))
        curve = curve / len(cycles) * 0.5 + 0.5
        return low * (high / low) ** curve

    def resonator(x, centre, q):
        # Chamberlin state-variable band-pass with a per-sample centre frequency.
        f = 2.0 * np.sin(np.pi * np.minimum(centre, SR * 0.2) / SR)
        damp = 1.0 / q
        out = np.zeros(n)
        low_state = 0.0
        band_state = 0.0
        for _ in range(2):
            for i in range(n):
                low_state += f[i] * band_state
                high_state = x[i] - low_state - damp * band_state
                band_state += f[i] * high_state
                out[i] = band_state
        return out / (np.sqrt(np.mean(out ** 2)) + 1e-12)

    def take():
        gust = loop_wobble(n, (1, 2, 3, 5), 0.55)
        body = loop_noise(n, lambda f: band(f, 60, 700, 2) / np.sqrt(1.0 + (f / 250.0) ** 2))
        air = loop_noise(n, lambda f: band(f, 900, 5000, 2))
        source = loop_noise(n, lambda f: band(f, 80, 4000, 2))
        howl = resonator(source, glide(260, 620, (1, 2, 3)), 9.0) * loop_wobble(n, (2, 3, 5), 0.6)
        howl += 0.7 * resonator(source, glide(480, 1100, (1, 3, 4)), 12.0) * loop_wobble(n, (1, 4, 6), 0.7)
        return body * 0.9 * gust + air * 0.22 * gust ** 2 + howl * 0.30 * np.maximum(gust - 0.6, 0.0) * 2.0

    return stereo(take)


def weather_snow(length=9.0):
    """Snowfall is close to silent: a soft muffled air tone and the faint sifting of grains landing."""
    n = int(length * SR)

    def take():
        air = loop_noise(n, lambda f: band(f, 120, 900, 2) / np.sqrt(1.0 + (f / 400.0) ** 2))
        sift = loop_noise(n, lambda f: band(f, 3500, 9000, 3))
        grains = loop_ticks(n, 110, 4500, 9500, (0.5, 1.6), 3.0)
        return (air * 0.8 + sift * 0.16 + grains * 0.22) * loop_wobble(n, (1, 2, 3), 0.18)

    return stereo(take)


# ---------------------------------------------------------------------------------------------
# Thunder: one-shots, mono. A lightning channel is a crooked path several kilometres long; every piece of it
# sends out a short pressure pulse, and the listener hears them one after another as the sound from farther
# and farther pieces arrives (343 m/s). Close by: a sharp crack from the nearest pieces, then seconds of rumble.
# Far away: the air has swallowed the highs and only a rolling rumble is left.
# Own generator (see weather_rng above for why).
# ---------------------------------------------------------------------------------------------
def thunder(distance, seed, length):
    r = np.random.default_rng(seed)
    n = int(length * SR)
    # the channel: a random walk from the ground up to the cloud base, plus a few side branches
    points = []
    weights = []

    def walk(start, direction, count, step, strength):
        p = np.array(start, dtype=float)
        d = np.array(direction, dtype=float)
        for _ in range(count):
            d = d + r.normal(0.0, 0.35, 3)
            d[2] = abs(d[2]) * 0.6 + 0.4 if direction[2] > 0 else d[2]
            d /= np.linalg.norm(d)
            p = p + d * step
            points.append(p.copy())
            weights.append(strength * r.uniform(0.5, 1.5))
        return p

    walk((distance, 0.0, 0.0), (0.0, 0.0, 1.0), 520, 8.0, 1.0)
    trunk = len(points)
    for _ in range(5):
        base = points[int(r.integers(60, trunk - 60))]
        walk(base, (r.normal(), r.normal(), -0.2), int(r.integers(40, 140)), 8.0, 0.35)
    points = np.array(points)
    weights = np.array(weights)
    ranges = np.linalg.norm(points, axis=1)
    delay = (ranges - ranges.min()) / 343.0
    amplitude = weights / ranges * ranges.min()
    keep = delay < length - 1.5
    index = (delay[keep] * SR).astype(int)
    train = np.zeros(n)
    np.add.at(train, index, amplitude[keep] * r.choice([-1.0, 1.0], int(keep.sum())))

    # one pulse: an N-shaped wave, a few milliseconds long, stretched by the trip through the air
    width = 0.0008 + distance * 0.0000004   # ~1 ms close by (energy around 170 Hz), ~3 ms from 5 km (around 60 Hz)
    k = np.arange(-int(width * 4 * SR), int(width * 4 * SR) + 1) / SR
    pulse = -k / width * np.exp(-0.5 * (k / width) ** 2)
    body = np.convolve(train, pulse, mode="same")

    # the air eats the highs with distance
    cutoff = float(np.clip(7000.0 * np.exp(-distance / 1300.0), 160.0, 7000.0))
    body = fft_filter(body, low=18, high=cutoff)

    # low rumble that follows how much is arriving at each moment
    envelope = np.convolve(np.abs(train), np.ones(int(0.12 * SR)) / (0.12 * SR), mode="same")
    envelope = envelope / (envelope.max() + 1e-9)
    rumble = fft_filter(r.standard_normal(n), low=22, high=min(cutoff, 110.0)) * np.sqrt(envelope)
    rumble /= np.max(np.abs(rumble)) + 1e-9
    body /= np.max(np.abs(body)) + 1e-9
    near = float(np.clip(1.0 - distance / 1500.0, 0.0, 1.0))   # 1 right overhead, 0 from 1.5 km on
    out = body * (0.75 + 0.25 * near) + rumble * (0.4 - 0.2 * near)

    # the crack of a close strike: a burst of tearing highs right at the start
    if near > 0.0:
        crack = fft_filter(r.standard_normal(int(0.5 * SR)), low=900, high=6500) * decay(0.5, 0.05 + 0.05 * (1.0 - near), 0.001)
        out[:len(crack)] += crack * 0.9 * near

    # echoes off the ground and the hills: a long, dull tail
    tail = int(2.5 * SR)
    ir = fft_filter(r.standard_normal(tail) * decay(2.5, 0.9, 0.01), low=25, high=min(cutoff, 900.0))
    size = n + tail
    wet = np.fft.irfft(np.fft.rfft(out, size) * np.fft.rfft(ir, size), size)[:n]
    wet *= np.max(np.abs(out)) / (np.max(np.abs(wet)) + 1e-9)
    out = out + wet * (0.35 + 0.25 * (1.0 - near))
    out[:int(0.002 * SR)] *= np.linspace(0.0, 1.0, int(0.002 * SR))
    fade = int(1.5 * SR)   # die away instead of stopping
    out[-fade:] *= np.linspace(1.0, 0.0, fade) ** 2
    return out


def thunder_near_1():
    return thunder(350.0, 20261223, 8.0)


def thunder_near_2():
    return thunder(800.0, 20261224, 9.0)


def thunder_far_1():
    return thunder(2500.0, 20261225, 10.0)


def thunder_far_2():
    return thunder(5000.0, 20261226, 11.0)


# ---------------------------------------------------------------------------------------------
# Water: things hitting the water surface (UForeverSplashFrameworkComponent). One-shot, mono, their own random generator.
# The recipe is the same for every size, only the proportions change: a low thump as the body goes in, a burst of
# broadband noise (the sheet of water thrown up), bubbles (short sines whose pitch rises as the bubble shrinks) and
# a shower of droplets falling back afterwards.
# ---------------------------------------------------------------------------------------------
water_rng = np.random.default_rng(20261227)


def water_noise(duration):
    return water_rng.standard_normal(int(duration * SR))


def water_bubbles(out, count, start, spread, f_low, f_high, gain):
    """Bubble pops: sine chirps rising about 40 percent in pitch, 15-60 ms long, scattered after `start`."""
    for _ in range(count):
        at = start + water_rng.random() ** 1.5 * spread
        f0 = f_low * (f_high / f_low) ** water_rng.random()
        dur = 0.015 + water_rng.random() * 0.045
        t = t_axis(dur)
        freq = f0 * (1.0 + 0.4 * t / dur)
        pop = np.sin(2 * np.pi * np.cumsum(freq) / SR) * decay(dur, dur * 0.35, 0.001)
        mix_at(out, pop, at, gain * (0.4 + 0.6 * water_rng.random()))


def water_drops(out, count, start, spread, gain):
    """Droplets falling back onto the surface: tiny bright noise ticks, sparser and quieter towards the end."""
    for _ in range(count):
        at = start + water_rng.random() ** 1.3 * spread
        dur = 0.004 + water_rng.random() * 0.012
        tick = fft_filter(water_noise(dur + 0.002), low=2500 + water_rng.random() * 4000)[:int(dur * SR)] * decay(dur, dur * 0.3, 0.0003)
        mix_at(out, tick, at, gain * (0.3 + 0.7 * water_rng.random()) * np.exp(-(at - start) / max(spread * 0.6, 1e-3)))


def water_entry(length, thump_f0, thump_f1, thump_gain, burst_tau, burst_low, burst_high, wash_gain, bubbles, drops):
    out = np.zeros(int(length * SR))
    if thump_gain > 0:
        mix_at(out, sweep(min(0.5, length), thump_f0, thump_f1, burst_tau * 1.2), 0, thump_gain)
    burst = min(length, burst_tau * 7)
    mix_at(out, fft_filter(water_noise(burst), low=burst_low, high=burst_high) * decay(burst, burst_tau, 0.003), 0, 1.0)
    if wash_gain > 0:   # the water surging back in: a slower, duller swell after the hit
        wash = min(length, burst_tau * 12)
        t = t_axis(wash)
        swell = np.sin(np.pi * np.minimum(t / (burst_tau * 3), 1.0)) * np.exp(-np.maximum(t - burst_tau * 3, 0) / (burst_tau * 3))
        mix_at(out, fft_filter(water_noise(wash), low=150, high=1800) * swell, burst_tau * 0.5, wash_gain)
    water_bubbles(out, bubbles, 0.01, burst_tau * 4, 350, 1400, 0.25)
    water_drops(out, drops, burst_tau * 1.5, max(length - burst_tau * 3, 0.05), 0.35)
    return out


def water_wade(variant):
    """A leg pushing through shallow water: a soft slosh, a couple of bubbles, hardly any droplets."""
    return water_entry(0.5, 0, 0, 0.0, 0.045 + 0.01 * variant, 250, 3000 + 400 * variant, 0.5, 3 + variant, 6)


def water_small(variant):
    """Something small dropping in: a plop with a clear bubble and a little spray."""
    out = water_entry(0.7, 260, 120, 0.25, 0.035, 500, 7000, 0.2, 4, 14)
    water_bubbles(out, 1, 0.004, 0.004, 520 + 160 * variant, 640 + 160 * variant, 0.9)   # the plop itself
    return out


def water_bullet(variant):
    """A bullet: a very short sharp slap and a thin jet of spray."""
    out = np.zeros(int(0.4 * SR))
    mix_at(out, fft_filter(water_noise(0.03), low=1800) * decay(0.03, 0.004, 0.0002), 0, 1.0)
    mix_at(out, fft_filter(water_noise(0.25), low=2500 + 500 * variant, high=11000) * decay(0.25, 0.04, 0.002), 0.003, 0.5)
    water_bubbles(out, 2, 0.005, 0.03, 900, 1800, 0.35)
    water_drops(out, 8, 0.06, 0.3, 0.3)
    return out


def water_medium(variant):
    """A person jumping in."""
    return water_entry(1.4, 150, 55, 0.7, 0.09 + 0.015 * variant, 200, 6500, 0.6, 12, 45)


def water_large(variant):
    """A car going in: deep thump, a long roar of thrown water, the surge closing over it, spray raining back."""
    return water_entry(2.6, 95, 38, 1.0, 0.17 + 0.02 * variant, 120, 5500, 0.9, 22, 110)


def water_blast():
    """An explosion at the surface: a muffled boom, then a column of water collapsing back."""
    out = water_entry(3.4, 70, 26, 1.4, 0.24, 90, 4500, 1.1, 30, 170)
    mix_at(out, fft_filter(water_noise(0.05), low=900) * decay(0.05, 0.008, 0.0003), 0, 0.5)   # the crack of the charge
    return reverb(out, 0.6, 0.15, 0.2)


LOOPS = {"rocket_flight", "weather_rain_light", "weather_rain_heavy", "weather_wind", "weather_snow"}

SOUNDS = {
    "pistol": pistol,
    "rifle": rifle,
    "shotgun": shotgun,
    "sniper": sniper,
    "camera": camera,
    "grenade": grenade,
    "smoke": smoke,
    "rocket_launch": rocket_launch,
    "rocket_flight": rocket_flight,
    "rocket_explosion": rocket_explosion,
    "rifle_burst": rifle_burst,
    "rifle_burst_naive": rifle_burst_naive,
    "glass_break": glass_break,   # 新的加在最后：随机数是按顺序取的，加在前面会让已有的音效全变
    # 天气环境音：无缝循环、双声道，用自己的随机数发生器(weather_rng)，不影响上面的。
    "weather_rain_light": weather_rain_light,
    "weather_rain_heavy": weather_rain_heavy,
    "weather_wind": weather_wind,
    "weather_snow": weather_snow,
    # 雷声：一次性的单声道，用自己的随机数发生器。近处两条(炸裂+滚雷)、远处两条(闷的滚雷)。
    "thunder_near_1": thunder_near_1,
    "thunder_near_2": thunder_near_2,
    "thunder_far_1": thunder_far_1,
    "thunder_far_2": thunder_far_2,
    # 入水声：一次性的单声道，用自己的随机数发生器(water_rng)。趟水脚步 3 条、小水花 2 条、子弹入水 2 条、人跳水 2 条、车落水 2 条、水面爆炸 1 条。
    "water_wade_1": lambda: water_wade(0),
    "water_wade_2": lambda: water_wade(1),
    "water_wade_3": lambda: water_wade(2),
    "water_splash_small_1": lambda: water_small(0),
    "water_splash_small_2": lambda: water_small(1),
    "water_bullet_1": lambda: water_bullet(0),
    "water_bullet_2": lambda: water_bullet(1),
    "water_splash_medium_1": lambda: water_medium(0),
    "water_splash_medium_2": lambda: water_medium(1),
    "water_splash_large_1": lambda: water_large(0),
    "water_splash_large_2": lambda: water_large(1),
    "water_blast_1": water_blast,
}


def finish(x, peak=0.9, fade_ms=15, loop=False):
    """Trim silence at the end, fade out, normalize the peak and quantize to 16 bit."""
    x = x - np.mean(x)
    x = x / (np.max(np.abs(x)) + 1e-9) * peak
    if loop:    # a loop must keep its exact length and ends, or the seam clicks
        return np.round(x * 32767).astype(np.int16)
    above = np.nonzero(np.abs(x) > 0.002)[0]
    if len(above):
        x = x[:above[-1] + 1]
    fade = min(len(x), int(fade_ms / 1000 * SR))
    x[-fade:] *= np.linspace(1, 0, fade)
    return np.round(x * 32767).astype(np.int16)


def write_wav(path, samples):
    with wave.open(str(path), "wb") as w:
        w.setnchannels(samples.shape[1] if samples.ndim == 2 else 1)   # (frames, channels) arrays are interleaved as is
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes(samples.tobytes())


def main():
    out_dir = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).parent / "out"
    out_dir.mkdir(parents=True, exist_ok=True)
    only = set(sys.argv[2].split(",")) if len(sys.argv) > 2 else None   # optional: comma separated names to write
    for name, fn in SOUNDS.items():
        raw = fn()   # always generate, even when not written: the shared rng must be consumed in the same order
        if only is not None and name not in only:
            continue
        samples = finish(raw, loop=name in LOOPS)
        write_wav(out_dir / f"{name}.wav", samples)
        f = samples.astype(np.float64) / 32767
        rms_db = 20 * np.log10(np.sqrt(np.mean(f ** 2)) + 1e-9)
        clipped = int(np.sum(np.abs(samples) >= 32767))
        print(f"{name:8s} {len(samples) / SR:5.2f}s  peak {np.max(np.abs(f)):.2f}  rms {rms_db:6.1f} dB  clipped {clipped}")


if __name__ == "__main__":
    main()
