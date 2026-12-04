# Pike Hunter - synthesizes ALL game sounds with the Python standard library (no external assets, no licence issues), writes 16-bit mono 44.1 kHz WAV files
# to PikeHunter/Saved/AudioSrc and imports them as SoundWave assets into /Game/Audio (loops flagged looping).
# Sounds: UI (click, open, close, confirm, error, coin), fishing (cast whoosh, reel loop, line creak loop, lure splash, big splash, bite plop, hook set, fish thrash,
# catch fanfare, level up, line snap), footsteps (grass x2, sand, wood), ambience loops (wind, water lap, birds, rain), boat (motor loop, oar splash).
# Deterministic (seeded). Idempotent. Run with Tools\run_ue_python.ps1 (editor closed).
import math
import os
import random
import struct
import wave

import unreal

SR = 44100
OUT_DIR = "D:/pike-hunter/PikeHunter/Saved/AudioSrc"
ASSET_DIR = "/Game/Audio"


def log(m):
    unreal.log("[audio] " + str(m))


# ------------------------------------------------------------------ DSP helpers
def silence(sec):
    return [0.0] * int(SR * sec)


def env_ad(n, attack, decay_power=3.0):
    """Attack/decay envelope list of length n (attack in samples)."""
    a = max(1, int(attack))
    out = []
    for i in range(n):
        if i < a:
            out.append(i / float(a))
        else:
            out.append((1.0 - (i - a) / float(max(1, n - a))) ** decay_power)
    return out


def lowpass(x, cutoff):
    a = math.exp(-2.0 * math.pi * cutoff / SR)
    y, prev = [], 0.0
    for v in x:
        prev = (1.0 - a) * v + a * prev
        y.append(prev)
    return y


def highpass(x, cutoff):
    lp = lowpass(x, cutoff)
    return [v - l for v, l in zip(x, lp)]


def bandpass(x, lo, hi):
    return lowpass(highpass(x, lo), hi)


def noise(n, rng):
    return [rng.uniform(-1.0, 1.0) for _ in range(n)]


def sine(freq, n, phase=0.0):
    return [math.sin(2.0 * math.pi * freq * i / SR + phase) for i in range(n)]


def sweep(f0, f1, n):
    out, ph = [], 0.0
    for i in range(n):
        f = f0 + (f1 - f0) * (i / float(max(1, n - 1)))
        ph += 2.0 * math.pi * f / SR
        out.append(math.sin(ph))
    return out


def mul(a, b):
    return [x * y for x, y in zip(a, b)]


def mix(*tracks):
    n = max(len(t) for t in tracks)
    out = [0.0] * n
    for t in tracks:
        for i, v in enumerate(t):
            out[i] += v
    return out


def gain(x, g):
    return [v * g for v in x]


def place(base, sound, at_sec):
    start = int(at_sec * SR)
    if start + len(sound) > len(base):
        base.extend([0.0] * (start + len(sound) - len(base)))
    for i, v in enumerate(sound):
        base[start + i] += v
    return base


def normalize(x, peak=0.8):
    m = max(abs(v) for v in x) or 1.0
    return [v * peak / m for v in x]


def loopify(x, fade_sec=0.6):
    """Make a loop seamless: crossfade the tail into the head."""
    f = int(fade_sec * SR)
    if len(x) <= 2 * f:
        return x
    body = x[:-f]
    for i in range(f):
        t = i / float(f)
        body[i] = body[i] * t + x[len(x) - f + i] * (1.0 - t)
    return body


def write_wav(name, x):
    os.makedirs(OUT_DIR, exist_ok=True)
    path = os.path.join(OUT_DIR, name + ".wav")
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        data = b"".join(struct.pack("<h", int(max(-1.0, min(1.0, v)) * 32767)) for v in x)
        w.writeframes(data)
    return path


# ------------------------------------------------------------------ sound recipes
def snd_ui_click(rng):
    n = int(0.05 * SR)
    return gain(mul(mix(sine(1900, n), gain(noise(n, rng), 0.25)), env_ad(n, 20, 4.0)), 0.6)


def snd_ui_open(rng):
    n = int(0.16 * SR)
    return gain(mul(lowpass(sweep(380, 980, n), 2500), env_ad(n, 600, 2.0)), 0.7)


def snd_ui_close(rng):
    n = int(0.14 * SR)
    return gain(mul(lowpass(sweep(900, 340, n), 2500), env_ad(n, 400, 2.2)), 0.7)


def chime(freq, sec, vol=1.0):
    n = int(sec * SR)
    return gain(mul(mix(sine(freq, n), gain(sine(freq * 2.0, n), 0.35), gain(sine(freq * 3.0, n), 0.12)), env_ad(n, 200, 2.6)), vol)


def snd_ui_confirm(rng):
    s = silence(0.4)
    place(s, chime(660, 0.2, 0.7), 0.0)
    place(s, chime(990, 0.26, 0.7), 0.09)
    return s


def snd_ui_error(rng):
    n = int(0.18 * SR)
    return gain(mul(lowpass(mix(sine(140, n), sine(147, n)), 600), env_ad(n, 100, 1.5)), 0.7)


def snd_coin(rng):
    s = silence(0.3)
    place(s, chime(1760, 0.14, 0.6), 0.0)
    place(s, chime(2349, 0.2, 0.6), 0.06)
    return s


def snd_cast_whoosh(rng):
    n = int(0.45 * SR)
    sweepf = [0.0] * n
    raw = noise(n, rng)
    out = []
    # moving band: emulate by crossfading three band-passed copies
    b1, b2, b3 = bandpass(raw, 300, 900), bandpass(raw, 800, 2200), bandpass(raw, 1800, 4500)
    for i in range(n):
        t = i / float(n)
        w1, w2, w3 = max(0.0, 1.0 - 2.5 * t), max(0.0, 1.0 - abs(t - 0.45) * 3.0), max(0.0, 2.2 * t - 0.8)
        out.append(b1[i] * w1 + b2[i] * w2 + b3[i] * w3)
    return gain(mul(out, [math.sin(math.pi * (i / float(n))) ** 1.4 for i in range(n)]), 1.6)


def snd_reel_loop(rng):
    dur = 1.0
    s = silence(dur)
    n_clicks = 20
    for k in range(n_clicks):
        m = int(0.012 * SR)
        click = mul(bandpass(noise(m, rng), 1800, 4200), env_ad(m, 4, 3.0))
        place(s, gain(click, 1.2), k * dur / n_clicks)
        place(s, gain(mul(sine(150, int(0.02 * SR)), env_ad(int(0.02 * SR), 10, 3.0)), 0.5), k * dur / n_clicks)
    hum = gain(sine(95, int(dur * SR)), 0.05)
    return loopify(mix(s, hum), 0.02)


def snd_line_creak_loop(rng):
    dur = 1.6
    n = int(dur * SR)
    f = [1300 + 380 * math.sin(2 * math.pi * 1.3 * i / SR) + 120 * math.sin(2 * math.pi * 7.1 * i / SR) for i in range(n)]
    ph, out = 0.0, []
    for i in range(n):
        ph += 2 * math.pi * f[i] / SR
        out.append(math.sin(ph) * 0.5 + math.sin(2 * ph) * 0.15)
    amp = [0.4 + 0.6 * abs(math.sin(2 * math.pi * 0.9 * i / SR)) for i in range(n)]
    return loopify(gain(mul(highpass(out, 700), amp), 0.35), 0.3)


def snd_splash(rng, sec, low, vol):
    n = int(sec * SR)
    raw = noise(n, rng)
    sw = []
    # filter cutoff glides down
    lp1 = lowpass(raw, 3500)
    lp2 = lowpass(raw, low)
    for i in range(n):
        t = i / float(n)
        sw.append(lp1[i] * (1.0 - t) + lp2[i] * t)
    body = mul(sw, env_ad(n, 120, 2.6))
    s = list(body)
    for k in range(5 if sec < 0.6 else 9):             # bubbles
        at = rng.uniform(0.04, sec * 0.8)
        f0 = rng.uniform(500, 1200)
        m = int(rng.uniform(0.04, 0.09) * SR)
        place(s, gain(mul(sweep(f0, f0 * 1.9, m), env_ad(m, 60, 3.0)), 0.18), at)
    return gain(s, vol)


def snd_bite_plop(rng):
    n = int(0.12 * SR)
    s = mul(sweep(720, 190, n), env_ad(n, 30, 3.0))
    t = silence(0.3)
    place(t, gain(s, 0.8), 0.0)
    place(t, gain(mul(sweep(520, 160, int(0.09 * SR)), env_ad(int(0.09 * SR), 30, 3.0)), 0.5), 0.11)
    return t


def snd_hook_set(rng):
    n = int(0.16 * SR)
    tick = mul(highpass(noise(int(0.01 * SR), rng), 1500), env_ad(int(0.01 * SR), 3, 3.0))
    whip = mul(bandpass(noise(n, rng), 900, 3500), env_ad(n, 400, 2.5))
    s = silence(0.25)
    place(s, gain(tick, 1.4), 0.0)
    place(s, gain(whip, 0.8), 0.01)
    place(s, gain(mul(lowpass(sine(110, int(0.12 * SR)), 300), env_ad(int(0.12 * SR), 40, 2.5)), 0.5), 0.0)
    return s


def snd_fish_thrash(rng):
    s = silence(0.9)
    for k in range(4):
        at = k * 0.17 + rng.uniform(0.0, 0.03)
        m = int(rng.uniform(0.10, 0.16) * SR)
        burst = mul(lowpass(noise(m, rng), rng.uniform(1500, 3200)), env_ad(m, 200, 2.0))
        place(s, gain(burst, 0.9 - k * 0.12), at)
    return s


def snd_catch_fanfare(rng):
    s = silence(1.1)
    for k, f in enumerate((523, 659, 784, 1047)):
        place(s, chime(f, 0.5, 0.65), 0.12 * k)
    place(s, chime(1568, 0.6, 0.4), 0.5)
    return s


def snd_level_up(rng):
    s = silence(1.7)
    for k, f in enumerate((392, 494, 587, 784, 988, 1175)):
        place(s, chime(f, 0.7, 0.6), 0.11 * k)
    shimmer = mul(highpass(noise(int(1.0 * SR), rng), 5000), env_ad(int(1.0 * SR), 6000, 2.5))
    place(s, gain(shimmer, 0.12), 0.5)
    return s


def snd_line_snap(rng):
    s = silence(0.4)
    tick = mul(highpass(noise(int(0.02 * SR), rng), 2000), env_ad(int(0.02 * SR), 4, 3.0))
    place(s, gain(tick, 1.6), 0.0)
    place(s, gain(mul(sweep(2800, 700, int(0.18 * SR)), env_ad(int(0.18 * SR), 100, 3.0)), 0.5), 0.0)
    return s


def snd_footstep(rng, kind):
    n = int(0.14 * SR)
    if kind == "grass":
        body = mul(bandpass(noise(n, rng), 200, 1400), env_ad(n, 300, 2.5))
        tail = mul(highpass(noise(n, rng), 2500), env_ad(n, 60, 6.0))
        return gain(mix(body, gain(tail, 0.15)), 1.3)
    if kind == "sand":
        return gain(mul(bandpass(noise(n, rng), 600, 3000), env_ad(n, 500, 2.0)), 1.1)
    # wood (dock)
    knock = mul(sine(120, n), env_ad(n, 40, 5.0))
    click = mul(bandpass(noise(n, rng), 700, 2500), env_ad(n, 30, 6.0))
    return gain(mix(gain(knock, 0.9), gain(click, 0.5)), 0.9)


def snd_amb_wind(rng):
    dur = 14.0
    n = int(dur * SR)
    base = lowpass(noise(n, rng), 600)
    base = lowpass(base, 400)
    gust = [0.55 + 0.45 * math.sin(2 * math.pi * 0.11 * i / SR + 1.0) * math.sin(2 * math.pi * 0.047 * i / SR) for i in range(n)]
    return loopify(mul(base, gust), 1.5)


def snd_amb_water(rng):
    dur = 12.0
    n = int(dur * SR)
    raw = bandpass(noise(n, rng), 250, 1600)
    lap = [0.35 + 0.65 * abs(math.sin(2 * math.pi * 0.37 * i / SR + 0.4 * math.sin(2 * math.pi * 0.05 * i / SR))) ** 2 for i in range(n)]
    sparkle = highpass(noise(n, rng), 3500)
    sp = [0.04 * (0.5 + 0.5 * math.sin(2 * math.pi * 0.8 * i / SR)) for i in range(n)]
    return loopify(mix(mul(raw, lap), mul(sparkle, sp)), 1.2)


def snd_amb_birds(rng):
    dur = 16.0
    s = silence(dur)
    for k in range(24):
        at = rng.uniform(0.2, dur - 1.0)
        base = rng.uniform(2600, 4800)
        for j in range(rng.randint(2, 6)):
            m = int(rng.uniform(0.05, 0.11) * SR)
            f0, f1 = base * rng.uniform(0.8, 1.0), base * rng.uniform(1.0, 1.3)
            chirp = mul(sweep(f0, f1, m), env_ad(m, 120, 2.0))
            place(s, gain(chirp, rng.uniform(0.08, 0.2)), at + j * rng.uniform(0.09, 0.14))
    return loopify(s, 0.5)


def snd_amb_rain(rng):
    dur = 10.0
    n = int(dur * SR)
    hiss = highpass(noise(n, rng), 1800)
    body = lowpass(noise(n, rng), 900)
    return loopify(mix(gain(hiss, 0.5), gain(body, 0.25)), 1.0)


def snd_boat_motor(rng):
    dur = 2.0
    n = int(dur * SR)
    saw = []
    ph = 0.0
    for i in range(n):
        f = 58 + 4 * math.sin(2 * math.pi * 5 * i / SR)
        ph = (ph + f / SR) % 1.0
        saw.append(2.0 * ph - 1.0)
    return loopify(mix(gain(lowpass(saw, 400), 0.8), gain(lowpass(noise(n, rng), 700), 0.18)), 0.1)


def snd_oar_splash(rng):
    return snd_splash(rng, 0.5, 600, 0.7)


def snd_wave_lap(rng, dur=5.5, crest=1.3, low=160, high=950):
    """One soft wave lapping at the shore: slow swell, gentle crest, long hiss-free fade (played as a one-shot at irregular intervals)."""
    n = int(dur * SR)
    body = bandpass(noise(n, rng), low, high)
    body = lowpass(body, high)
    t_c = crest * SR
    env = []
    for i in range(n):
        if i < t_c:
            e = (i / t_c) ** 2.2                       # slow rise
        else:
            e = math.exp(-(i - t_c) / (1.15 * SR))     # long soft fade
        env.append(e)
    # a second, smaller wavelet trailing the first one
    t2 = (crest + 1.6) * SR
    env2 = [0.0] * n
    for i in range(int(t2) - int(0.9 * SR), n):
        if i < 0:
            continue
        x = (i - (t2 - 0.9 * SR)) / (0.9 * SR)
        env2[i] = 0.35 * (x ** 2 if x < 1.0 else math.exp(-(i - t2) / (0.8 * SR)))
    swell = [a + b for a, b in zip(env, env2)]
    bubbles = highpass(noise(n, rng), 2200)
    bub = [0.012 * e for e in swell]                   # barely audible foam at the crest
    fade_in = [min(1.0, i / (0.25 * SR)) for i in range(n)]
    fade_out = [min(1.0, (n - i) / (0.6 * SR)) for i in range(n)]
    out = mix(mul(body, swell), mul(bubbles, bub))
    return mul(mul(out, fade_in), fade_out)


RECIPES = [
    ("ui_click", snd_ui_click, False), ("ui_open", snd_ui_open, False), ("ui_close", snd_ui_close, False),
    ("ui_confirm", snd_ui_confirm, False), ("ui_error", snd_ui_error, False), ("coin", snd_coin, False),
    ("cast_whoosh", snd_cast_whoosh, False), ("reel_loop", snd_reel_loop, True), ("line_creak_loop", snd_line_creak_loop, True),
    ("splash_lure", lambda r: snd_splash(r, 0.45, 500, 0.8), False), ("splash_big", lambda r: snd_splash(r, 1.0, 350, 1.0), False),
    ("bite_plop", snd_bite_plop, False), ("hook_set", snd_hook_set, False), ("fish_thrash", snd_fish_thrash, False),
    ("catch_fanfare", snd_catch_fanfare, False), ("level_up", snd_level_up, False), ("line_snap", snd_line_snap, False),
    ("footstep_grass_a", lambda r: snd_footstep(r, "grass"), False), ("footstep_grass_b", lambda r: snd_footstep(r, "grass"), False),
    ("footstep_sand", lambda r: snd_footstep(r, "sand"), False), ("footstep_wood", lambda r: snd_footstep(r, "wood"), False),
    ("amb_wind_loop", snd_amb_wind, True), ("amb_water_loop", snd_amb_water, True), ("amb_birds_loop", snd_amb_birds, True),
    ("amb_rain_loop", snd_amb_rain, True), ("boat_motor_loop", snd_boat_motor, True), ("oar_splash", snd_oar_splash, False),
    # calm shore waves (appended last so the seeded older sounds stay unchanged)
    ("amb_wave_lap_a", lambda r: snd_wave_lap(r, 5.5, 1.3, 160, 900), False),
    ("amb_wave_lap_b", lambda r: snd_wave_lap(r, 6.5, 1.7, 140, 800), False),
    ("amb_wave_lap_c", lambda r: snd_wave_lap(r, 4.8, 1.1, 190, 1000), False),
]


def import_wav(path, name, looping):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", ASSET_DIR)
    task.set_editor_property("destination_name", "SW_" + name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    sw = unreal.EditorAssetLibrary.load_asset("%s/SW_%s" % (ASSET_DIR, name))
    if sw is None:
        log("import FAILED for " + name)
        return False
    try:
        sw.set_editor_property("looping", bool(looping))
        unreal.EditorAssetLibrary.save_asset("%s/SW_%s" % (ASSET_DIR, name))
    except Exception as e:
        log("looping flag failed for %s: %s" % (name, e))
    return True


def main():
    rng = random.Random(20261203)
    if not unreal.EditorAssetLibrary.does_directory_exist(ASSET_DIR):
        unreal.EditorAssetLibrary.make_directory(ASSET_DIR)
    ok = 0
    for name, fn, looping in RECIPES:
        x = normalize(fn(random.Random(rng.randint(0, 10 ** 9))), 0.85)
        path = write_wav(name, x)
        if import_wav(path, name, looping):
            ok += 1
            log("%s: %.2fs %s" % (name, len(x) / float(SR), "(loop)" if looping else ""))
    log("imported %d / %d sounds into %s" % (ok, len(RECIPES), ASSET_DIR))


if __name__ == "__main__":
    try:
        main()
    except Exception as e:
        import traceback
        log("FAILED: %s" % e)
        log(traceback.format_exc())
