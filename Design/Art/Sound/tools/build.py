"""Make the sound effects and the music of Vector:Dawn as WAV files.

  python Design/Art/Sound/tools/build.py

Needs numpy and scipy. Writes VectorDawn/Assets/Sounds. Everything is synthesized from fixed seeds; nothing
is recorded or licensed. See Design/Art/Sound/README.md.
"""
import wave
from pathlib import Path

import numpy as np
from scipy.signal import butter, sosfilt

RATE = 48000


def time(seconds):
  return np.arange(int(round(seconds * RATE))) / RATE


def hiss(count, seed):
  return np.random.default_rng(seed).uniform(-1, 1, count)


def band(x, low, high, order=2):
  """Keep what lies between two frequencies; None leaves that side open."""
  if low is None:
    sos = butter(order, high, "lowpass", fs=RATE, output="sos")
  elif high is None:
    sos = butter(order, low, "highpass", fs=RATE, output="sos")
  else:
    sos = butter(order, [low, high], "bandpass", fs=RATE, output="sos")
  return sosfilt(sos, x)


def sweep(t, start, end, rate, shape=np.sin):
  """A tone that falls from start to end hertz, closing the gap by `rate` times itself a second."""
  hertz = end + (start - end) * np.exp(-t * rate)
  return shape(2 * np.pi * np.cumsum(hertz) / RATE)


def modes(t, base, ratios, decays, gains):
  """A struck object: partials that ring out each at their own speed."""
  return sum(g * np.sin(2 * np.pi * base * r * t) * np.exp(-t * d) for r, d, g in zip(ratios, decays, gains))


def at(total, start, x, gain=1.0):
  first = int(round(start * RATE))
  end = min(len(total), first + len(x))
  if end > first:
    total[first:end] += gain * x[: end - first]


def finish(x, peak=0.9, drive=1.0, fade_out=0.02, bright=0.0):
  """Saturate, lift the treble that tells a listener where a sound is, and fade both ends."""
  x = np.tanh(drive * x / np.max(np.abs(x))) if drive > 1 else x
  x = band(x, 45, None) + bright * band(x, 1800, None)
  x = np.tanh(1.8 * x / np.max(np.abs(x)))
  rise, fall = int(0.0005 * RATE), int(fade_out * RATE)
  x[:rise] *= np.linspace(0, 1, rise)
  x[-fall:] *= np.linspace(1, 0, fall) ** 2
  return peak * x / np.max(np.abs(x))


# --- Effects -------------------------------------------------------------------------------------

PLATE = (1, 2.32, 4.25, 6.63, 9.38)  # an evenly thick slab, struck


def pulse_shot(variant):
  """A coil letting go: snap, a falling tone with weight under it, and a short ring on D."""
  t = time(0.34)
  shift = 1 + 0.025 * (variant - 1)
  snap = band(hiss(len(t), 10 + variant), 2500, 11000) * np.exp(-t * 170)
  wobble = 1.8 * np.exp(-t * 30) * np.sin(2 * np.pi * 310 * shift * t)
  hertz = 170 + 1350 * shift * np.exp(-t * 34)
  zap = np.sin(2 * np.pi * np.cumsum(hertz) / RATE + wobble) * np.exp(-t * 17)
  weight = sweep(t, 150 * shift, 52, 26) * np.exp(-t * 15)
  coil = modes(t, 587.33 * shift, (1, 2, 3.01), (13, 19, 30), (0.16, 0.10, 0.06)) * (1 - np.exp(-t * 90))
  spit = band(hiss(len(t), 20 + variant), 900, 4200) * np.exp(-t * 28) * 0.35
  return finish(1.5 * snap + 0.9 * zap + 0.55 * weight + 1.3 * coil + 2.0 * spit, drive=1.8, bright=1.2)


def autorifle_shot(variant):
  """A slug: a hard crack, a chest thump, and the action closing behind it."""
  t = time(0.30)
  shift = 1 + 0.03 * (variant - 1)
  crack = band(hiss(len(t), 30 + variant), 1500, None) * np.exp(-t * 130)
  body = band(hiss(len(t), 40 + variant), 220, 1500) * np.exp(-t * 34) * 2.2
  thump = sweep(t, 190 * shift, 56, 40) * np.exp(-t * 22)
  out = 1.5 * crack + 1.4 * body + 0.65 * thump
  out = np.tanh(2.6 * out / np.max(np.abs(out)))
  for start, base, gain in ((0.038 + 0.002 * variant, 1450, 0.16), (0.068, 980, 0.20)):
    c = time(0.09)
    click = modes(c, base * shift, PLATE, (60, 75, 95, 130, 170), (1, 0.7, 0.5, 0.35, 0.2))
    at(out, start, click + band(hiss(len(c), 50 + variant), 3000, None) * np.exp(-c * 300), gain)
  return finish(out, bright=1.2)


def hit_shield(variant):
  """Energy answering: a glassy ping, no weight, two pure tones a fifth apart."""
  t = time(0.22)
  ping = modes(t, 1174.66 * (1 + 0.02 * (variant - 1)), (1, 1.5, 3, 4.02), (24, 30, 48, 70), (1, 0.6, 0.35, 0.2))
  ripple = 1 + 0.4 * np.sin(2 * np.pi * 62 * t) * np.exp(-t * 12)
  return finish(ping * ripple + 0.5 * band(hiss(len(t), 130 + variant), 5000, None) * np.exp(-t * 220), 0.8)


def hit_plating(variant):
  """Metal taking it: a dull clank with a thud."""
  t = time(0.20)
  clank = modes(t, 415 * (1 + 0.05 * (variant - 1)), PLATE, (34, 42, 60, 85, 110), (1, 0.85, 0.6, 0.4, 0.25))
  thud = sweep(t, 210, 85, 50) * np.exp(-t * 38)
  return finish(clank + 0.9 * thud + 0.9 * band(hiss(len(t), 140 + variant), 800, 6000) * np.exp(-t * 150), 0.8, drive=1.6, bright=1.5)


def shield_break():
  """The hexagons letting go one after another over a tone that drops out from under them."""
  t = time(0.85)
  fall = sweep(t, 1760, 73.4, 7.5) * np.exp(-t * 6.5)
  grit = np.sign(np.sin(2 * np.pi * 47 * t)) * 0.25 + 0.75
  out = 0.8 * fall * grit + 0.4 * sweep(t, 160, 45, 14) * np.exp(-t * 11)
  out += 0.9 * band(hiss(len(t), 70), 1800, 9000) * np.exp(-t * 26)
  random = np.random.default_rng(71)
  for shard in range(18):
    start = 0.02 + 0.55 * (shard / 18) ** 1.5
    s = time(0.18)
    base = random.choice([1174.66, 1396.91, 1760.0, 2349.32, 2637.02, 3520.0])
    at(out, start, modes(s, base, (1, 2.76, 5.4), (28, 40, 60), (1, 0.4, 0.2)), 0.24 * (1 - shard / 24))
  return finish(out, drive=1.5, fade_out=0.08, bright=0.8)


def footstep(variant):
  """An armored boot on printed paving: heel, sole, and a plate settling."""
  t = time(0.24)
  shift = 1 + 0.06 * (variant - 1)
  out = 0.28 * sweep(t, 140 * shift, 70, 45) * np.exp(-t * 30)
  out += 1.0 * band(hiss(len(t), 80 + variant), 250, 3500) * np.exp(-t * 60)
  s = time(0.12)
  at(out, 0.055, band(hiss(len(s), 90 + variant), 700, 5000) * np.exp(-s * 55), 0.8)
  at(out, 0.075, modes(s, 760 * shift, PLATE, (50, 60, 80, 110, 150), (1, 0.6, 0.4, 0.2, 0.1)), 0.10)
  return finish(out, 0.6, bright=0.8)


def dash():
  """A quarter of a second of push: a kick, then air pulled past the helmet."""
  t = time(0.45)
  push = np.clip(t / 0.03, 0, 1) * np.exp(-np.clip(t - 0.12, 0, None) * 13)
  low = band(hiss(len(t), 100), 180, 900)
  high = band(hiss(len(t), 101), 1600, 6500)
  lean = np.clip(t / 0.25, 0, 1)
  out = push * (1.5 * low * (1 - 0.6 * lean) + 0.7 * high * lean)
  out += 0.45 * sweep(t, 130, 50, 16) * np.exp(-t * 14)
  out += 0.22 * push * sweep(t, 146.83, 440, 6)
  return finish(out, 0.85, drive=1.5, fade_out=0.08, bright=1.0)


def runner_step(variant):
  """A misprint's foot: no boot and no heel, two hard points landing almost together, and a thin plate that rattles."""
  t = time(0.16)
  shift = 1 + 0.07 * (variant - 1)
  out = 0.9 * band(hiss(len(t), 120 + variant), 1200, 7000) * np.exp(-t * 110)
  s = time(0.10)
  at(out, 0.022, band(hiss(len(s), 130 + variant), 1800, 8000) * np.exp(-s * 120), 0.7)
  at(out, 0.0, modes(s, 1180 * shift, PLATE, (70, 90, 120, 160, 200), (1, 0.5, 0.35, 0.2, 0.1)), 0.22)
  out += 0.18 * sweep(t, 210 * shift, 110, 60) * np.exp(-t * 45)
  return finish(out, 0.55, bright=1.0)


def runner_wind_up():
  """A blow being drawn back. The same rasp five times, faster and higher each time, and the fourth is missing:
  a print that repeats itself and drops a copy. It has to be heard through gunfire, since it is the warning."""
  total = time(0.5)
  out = np.zeros(len(total))
  starts = (0.0, 0.13, 0.24, 0.33, 0.40)
  for index, start in enumerate(starts):
    if index == 3:
      continue  # the copy that was dropped
    t = time(0.085)
    rise = 1 + 0.22 * index
    rasp = np.sign(np.sin(2 * np.pi * 293.66 * rise * t)) * 0.5 + np.sin(2 * np.pi * 587.33 * rise * t) * 0.5
    grit = band(hiss(len(t), 140 + index), 2000, 9000) * 0.5
    shape = np.clip(t / 0.004, 0, 1) * np.exp(-t * 26)
    at(out, start, band((rasp + grit) * shape, 400, 9000), 0.45 + 0.18 * index)
  out += 0.25 * sweep(total, 90, 260, 4) * np.clip(total / 0.5, 0, 1) ** 2
  return finish(out, 0.9, drive=1.4, fade_out=0.03, bright=1.0)


def runner_strike():
  """The blow itself: the arm through the air, and the edge arriving."""
  t = time(0.26)
  swish = band(hiss(len(t), 150), 900, 6000) * np.exp(-((t - 0.05) / 0.035) ** 2)
  out = 0.8 * swish
  s = time(0.18)
  at(out, 0.075, band(hiss(len(s), 151), 2500, 11000) * np.exp(-s * 140), 1.0)
  at(out, 0.075, sweep(s, 320, 70, 40) * np.exp(-s * 26), 0.7)
  at(out, 0.08, modes(s, 880, PLATE, (40, 55, 75, 100, 140), (1, 0.6, 0.4, 0.2, 0.1)), 0.16)
  return finish(out, 0.85, drive=1.3, bright=0.8)


def latch(base, starts, weights):
  """Two strokes of a lock on its frame, at `starts` seconds: the light one of the hook and the heavy one of the bolt."""
  t = time(0.24)
  out = np.zeros(len(t))
  for start, (pitch, gain, thud), seed in zip(starts, weights, (190, 191)):
    s = time(0.12)
    stroke = modes(s, base * pitch, PLATE, (55, 70, 90, 120, 160), (1, 0.7, 0.45, 0.25, 0.12))
    stroke += 0.8 * band(hiss(len(s), seed), 1200, 5000) * np.exp(-s * 260)
    stroke += thud * sweep(s, 0.3 * base, 0.12 * base, 45) * np.exp(-s * 40)
    at(out, start, stroke, gain)
  return finish(out, 0.8, drive=1.3, bright=0.6)


HOOK = (1.45, 0.65, 0.1)
BOLT = (1.0, 1.0, 0.5)


def case_latched():
  """The case locking onto the harness: the hook, then the bolt home."""
  return latch(720, (0.0, 0.09), (HOOK, BOLT))


def case_released():
  """The same lock the other way round and lower: the bolt out, then the hook."""
  return latch(504, (0.0, 0.09), (BOLT, HOOK))


def printer_activation():
  """A fabricator waking up far off: a relay drops, and two long passes of the head follow, the second a fifth higher.
  Low and slow, so that it carries through a hill and is nothing like the fast, bright rasp of a runner."""
  t = time(1.5)
  out = 1.0 * sweep(t, 190, 62, 22) * np.exp(-t * 11) + 0.5 * band(hiss(len(t), 192), 250, 1600) * np.exp(-t * 45)
  for start, hertz, seconds in ((0.16, 146.83, 0.52), (0.74, 220.0, 0.74)):
    p = time(seconds)
    tone = sum(np.sin(2 * np.pi * hertz * n * p) / n**0.35 for n in range(1, 9))
    steps = 0.7 + 0.3 * np.sin(2 * np.pi * 18 * p)  # the head going to and fro
    shape = np.clip(p / 0.05, 0, 1) * np.clip((seconds - p) / (0.45 * seconds), 0, 1)
    at(out, start, tone * steps * shape, 0.42)
  return finish(out, 0.9, drive=1.3, fade_out=0.1)


def generator_attacked():
  """A generator being shut off: two notes that do not agree, twice over, each sagging as the power goes."""
  out = np.zeros(int(0.66 * RATE))
  for index, hertz in enumerate((880.0, 622.25, 880.0, 622.25)):
    t = time(0.12)  # short enough to leave a gap after each, for what else has to be heard
    sag = 2 * np.pi * np.cumsum(hertz * (1 - 0.35 * t)) / RATE
    tone = np.sin(sag) + 0.35 * np.sin(2 * sag) + 0.15 * np.sin(3 * sag)
    at(out, 0.17 * index, tone * np.clip(t / 0.006, 0, 1) * np.clip((0.12 - t) / 0.04, 0, 1), 1.0 if index % 2 == 0 else 0.85)
  return finish(out, 0.85, fade_out=0.04)


def bolt_strike(variant):
  """A bolt ending on ground or cover: a spit, a tone that drops, and a chip of the slab."""
  t = time(0.24)
  shift = 1 + 0.05 * (variant - 1)
  out = 1.3 * band(hiss(len(t), 150 + variant), 1200, 9000) * np.exp(-t * 60)
  out += 0.7 * sweep(t, 900 * shift, 130, 42) * np.exp(-t * 26)
  out += 0.5 * band(hiss(len(t), 160 + variant), 200, 900) * np.exp(-t * 32)
  chip = time(0.08)
  at(out, 0.05 + 0.012 * variant, modes(chip, 1900 * shift, PLATE, (70, 90, 120, 160, 200), (1, 0.6, 0.4, 0.2, 0.1)), 0.18)
  return finish(out, 0.85, bright=0.8)


def bolt_hum():
  """A bolt in flight, played round and round: every partial fits a whole number of times, so there is no seam."""
  seconds = 0.5
  t = time(seconds)
  random = np.random.default_rng(170)
  out = sum(g * np.sin(2 * np.pi * h * t) for h, g in ((146, 0.5), (294, 0.6), (588, 0.3), (882, 0.22), (1470, 0.1)))
  out *= 0.78 + 0.22 * np.sin(2 * np.pi * 24 * t)
  for hertz in range(1800, 6000, 14):  # a hiss that repeats exactly, for the ears to place it by
    out += 0.011 * np.sin(2 * np.pi * hertz * t + random.uniform(0, 2 * np.pi))
  return 0.8 * out / np.max(np.abs(out))


def death():
  """A frame losing power: the tone runs down in steps, then the plates meet the ground."""
  t = time(1.15)
  steps = np.floor(np.clip(t / 0.09, 0, 6))
  hertz = 440 * 2 ** (-steps * 5 / 12)
  out = 0.8 * np.sin(2 * np.pi * np.cumsum(hertz) / RATE) * np.exp(-t * 4.5)
  out += 0.25 * np.sin(4 * np.pi * np.cumsum(hertz) / RATE) * np.exp(-t * 6)
  out += 0.8 * band(hiss(len(t), 180), 400, 5000) * np.exp(-t * 45)
  fall = time(0.55)
  body = 0.7 * sweep(fall, 150, 55, 30) * np.exp(-fall * 13) + 1.0 * band(hiss(len(fall), 181), 200, 2500) * np.exp(-fall * 30)
  at(out, 0.5, body, 1.0)
  for start, base, gain in ((0.51, 330, 0.30), (0.60, 520, 0.22), (0.68, 440, 0.15), (0.79, 610, 0.08)):
    clatter = time(0.3)
    at(out, start, modes(clatter, base, PLATE, (16, 22, 34, 50, 80), (1, 0.8, 0.6, 0.4, 0.25)), gain)
  return finish(out, fade_out=0.12, bright=0.8)


# --- Music ---------------------------------------------------------------------------------------

BEAT = 32000  # samples; 90 beats a minute
BARS = 32
LENGTH = BARS * 4 * BEAT
SECONDS_PER_BEAT = BEAT / RATE


def note(midi):
  return 440.0 * 2 ** ((midi - 69) / 12)


class Track:
  """A stereo loop. What runs past the end comes back in at the start, so there is no seam."""

  def __init__(self):
    self.mix = np.zeros((2, LENGTH))

  def add(self, beat, x, gain=1.0, pan=0.0):
    place = (int(round(beat * BEAT)) + np.arange(len(x))) % LENGTH
    angle = (pan + 1) * np.pi / 4
    np.add.at(self.mix[0], place, gain * np.cos(angle) * x)
    np.add.at(self.mix[1], place, gain * np.sin(angle) * x)

  def hall(self, wet, seconds, seed, dark=3500):
    """Reverb, folded round like everything else."""
    t = time(seconds * 1.5)
    for side in range(2):
      tail = band(hiss(len(t), seed + side), 180, dark) * np.exp(-6.9 * t / seconds)
      tail[: int(0.015 * RATE)] = 0
      tail /= np.sqrt(np.sum(tail**2))
      wave_in = np.fft.rfft(self.mix[side])
      self.mix[side] += wet * np.fft.irfft(wave_in * np.fft.rfft(tail, LENGTH), LENGTH)


def pad(midi, beats, seed, brightness):
  """A slow, wide tone of seven slightly mistuned saws built from partials."""
  t = time((beats + 3) * SECONDS_PER_BEAT)
  random = np.random.default_rng(seed)
  out = np.zeros(len(t))
  for cents in (-11, -5, 0, 6, 12):
    hertz = note(midi) * 2 ** (cents / 1200)
    for partial in range(1, 9):
      if hertz * partial > 5000:
        break
      slow = 1 + 0.3 * np.sin(2 * np.pi * random.uniform(0.04, 0.16) * t + random.uniform(0, 6.28))
      level = np.exp(-(partial - 1) / brightness) / partial
      out += level * slow * np.sin(2 * np.pi * hertz * partial * t + random.uniform(0, 6.28))
  rise = np.clip(t / (2.5 * SECONDS_PER_BEAT), 0, 1)
  fall = np.clip((t[-1] - t) / (3 * SECONDS_PER_BEAT), 0, 1)
  return out * np.sin(rise * np.pi / 2) ** 2 * np.sin(fall * np.pi / 2) ** 2 / 5


def bell(midi, seconds=1.8, slip=0.0):
  t = time(seconds)
  base = note(midi) * 2 ** (slip / 1200)
  return modes(t, base, (1, 2, 3.01, 5.43), (3.2, 4.5, 8, 16), (1, 0.4, 0.22, 0.12)) * np.clip(t / 0.002, 0, 1)


# Four bars each. First D minor 9, B flat major 7, G minor 9, A suspended; then F, C, B flat and A, which leads home.
CHORDS = (
  (38, (57, 60, 64, 65)),
  (34, (57, 58, 62, 65)),
  (31, (57, 58, 62, 65)),
  (33, (57, 59, 62, 64)),
  (41, (57, 60, 64, 67)),
  (36, (55, 60, 62, 64)),
  (34, (53, 57, 60, 62)),
  (33, (52, 57, 59, 62)),
)
# The bells over each. Where there are none the chord stands alone, so that the figure does not wear out.
FIGURES = (
  (74, 81, 77, 76),
  (74, 77, 81, 76),
  (70, 77, 74, 81),
  None,
  (72, 81, 79, 76),
  (76, 79, 74, 72),
  (74, 81, 77, 72),
  None,
)


def calm():
  """The hub and the walk out: wide, ordered chords, and a bell figure that prints itself slightly wrong."""
  track = Track()
  for index, (root, voices) in enumerate(CHORDS):
    first = index * 16
    track.add(first, pad(root, 16, 200 + index, 2.2), 0.20)
    track.add(first, pad(root + 12, 16, 210 + index, 2.0), 0.14)
    for voice, midi in enumerate(voices):
      track.add(first, pad(midi, 16, 220 + 10 * index + voice, 2.6), 0.13, (-0.7, 0.4, -0.3, 0.7)[voice])
    for bar in range(4) if FIGURES[index] else ():
      for step, midi in enumerate(FIGURES[index]):
        beat = first + bar * 4 + (0, 1.5, 2.5, 3.0)[step]
        wrong = bar == 3 and step == 2  # the misprint: late and flat, every fourth bar
        track.add(beat + (0.11 if wrong else 0), bell(midi, slip=-38 if wrong else 0), 0.085, (-0.45, 0.45)[step % 2])
        if wrong:
          track.add(beat + 0.36, bell(midi, slip=-38), 0.045, -0.7)
  track.hall(0.9, 3.4, 300)
  return track.mix


# --- Files ---------------------------------------------------------------------------------------


def save(path, x):
  """16-bit PCM with triangular dither."""
  x = np.atleast_2d(x)
  random = np.random.default_rng(1)
  noise = random.random(x.shape) - random.random(x.shape)
  data = np.clip(np.round(x * 32767 + noise), -32768, 32767).astype("<i2")
  with wave.open(str(path), "wb") as file:
    file.setnchannels(len(x))
    file.setsampwidth(2)
    file.setframerate(RATE)
    file.writeframes(data.T.tobytes())


VARIED = {
  "PulseShot": (pulse_shot, 3),
  "AutorifleShot": (autorifle_shot, 3),
  "HitShield": (hit_shield, 3),
  "HitPlating": (hit_plating, 3),
  "BoltStrike": (bolt_strike, 3),
  "Footstep": (footstep, 4),
  "RunnerStep": (runner_step, 3),
}
SINGLE = {
  "ShieldBreak": shield_break,
  "Death": death,
  "Dash": dash,
  "BoltHum": bolt_hum,
  "RunnerWindUp": runner_wind_up,
  "RunnerStrike": runner_strike,
  "CaseLatched": case_latched,
  "CaseReleased": case_released,
  "PrinterActivation": printer_activation,
  "GeneratorAttacked": generator_attacked,
}


def main():
  folder = Path(__file__).resolve().parents[4] / "VectorDawn" / "Assets" / "Sounds"
  folder.mkdir(parents=True, exist_ok=True)
  for name, (make, count) in VARIED.items():
    for variant in range(count):
      save(folder / f"{name}{variant + 1}.wav", make(variant))
  for name, make in SINGLE.items():
    save(folder / f"{name}.wav", make())
  music = calm()
  save(folder / "MusicCalm.wav", 0.5 * music / np.max(np.abs(music)))


if __name__ == "__main__":
  main()
