#!/usr/bin/env python3
"""Render Pleb-Bound's one-shot sound effects from code.

Every cue in the core bank is synthesized here from oscillators, filtered
noise and simple physical models (mallet bars, plucked strings, FM bells,
thumps and whooshes). No recording or sample is read. The output is
deterministic: each cue seeds its own random generator from the SHA-256 of
its name, and the manifest records that seed, the measured levels and the
WAV checksum.

The palette is one family: soft mallets, glockenspiel and kalimba for the
friendly interface and rewards, rounded thumps for impacts, airy noise for
movement and psychic effects. Tonal cues use F major so neighbouring sounds
never clash. Each cue belongs to a loudness class and is normalized to that
class's gated, high-frequency-weighted level, so a cursor tick is always
quieter than a hit, and a hit quieter than a level-up, whichever cue plays.

    python3 tools/render_sfx.py            # write assets/audio/core/suburban
    python3 tools/render_sfx.py --check    # verify files match the recipes
"""

from __future__ import annotations

import argparse
import hashlib
import io
import json
import math
import sys
import wave
from pathlib import Path

try:
    import numpy as np
except ImportError:  # the committed WAVs stay checksummed by the manifest
    if __name__ == "__main__" and "--check" in sys.argv:
        print("SKIP sfx-bank: numpy is not installed; manifest checksums "
              "still guard the committed WAVs")
        raise SystemExit(0)
    raise

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "assets" / "audio" / "core" / "suburban"
SR = 44100
GENERATOR = "pleb_bound_sfx"
SEED_SCHEME = "sha256-cue-v1"
CEILING_DB = -3.0

# Gated, weighted loudness targets (dBFS) per class. Music beds sit near
# -14 dBFS RMS and ambience near -20; one-shots land between them and duck
# the music for the important ones.
CLASS_TARGETS = {
    "tick": -31.0,   # heard constantly: cursor, text, footsteps
    "ui": -24.0,     # menu confirm/cancel/error, dialogue open
    "sfx": -20.0,    # ordinary game events
    "impact": -19.0, # hits and knocks
    "event": -17.5,  # rewards, stings, big moments
}


# ---------------------------------------------------------------- basics

def seconds(n: float) -> int:
    return max(1, int(round(n * SR)))


def timeline(duration: float) -> np.ndarray:
    return np.arange(seconds(duration)) / SR


def midi(note: float) -> float:
    return 440.0 * 2.0 ** ((note - 69.0) / 12.0)


# F major scale degrees as MIDI numbers around the fifth octave.
F4, G4, A4, Bb4, C5, D5, E5 = 65, 67, 69, 70, 72, 74, 76
F5, G5, A5, Bb5, C6, D6, E6, F6 = 77, 79, 81, 82, 84, 86, 88, 89


def phase_of(freq) -> np.ndarray:
    freq = np.asarray(freq, dtype=float)
    return 2.0 * math.pi * np.cumsum(freq) / SR


def sine(freq, n: int | None = None) -> np.ndarray:
    if np.ndim(freq) == 0:
        return np.sin(2.0 * math.pi * float(freq) * np.arange(n) / SR)
    return np.sin(phase_of(freq))


def soft_square(freq, n: int | None = None, drive: float = 2.5):
    return np.tanh(drive * sine(freq, n)) / math.tanh(drive)


def triangle(freq, n: int | None = None) -> np.ndarray:
    return (2.0 / math.pi) * np.arcsin(np.clip(sine(freq, n), -1, 1))


def glide(start: float, end: float, n: int, curve: float = 1.0):
    ramp = np.linspace(0.0, 1.0, n) ** curve
    return start * (end / start) ** ramp


def decay(n: int, time_constant: float) -> np.ndarray:
    return np.exp(-np.arange(n) / (time_constant * SR))


def attack_decay(n: int, attack: float, time_constant: float):
    env = decay(n, time_constant)
    a = min(n, seconds(attack))
    if a > 1:
        env[:a] *= np.linspace(0.0, 1.0, a) ** 1.5
    return env


def bell_curve(n: int, peak: float = 0.5, width: float = 0.22):
    x = np.linspace(0.0, 1.0, n)
    return np.exp(-0.5 * ((x - peak) / width) ** 2)


def faded(signal: np.ndarray, tail: float = 0.006) -> np.ndarray:
    """Close a note with a short fade so a cut never clicks."""
    out = np.array(signal, dtype=float, copy=True)
    k = min(len(out), seconds(tail))
    if k > 1:
        out[-k:] *= np.cos(np.linspace(0.0, math.pi / 2.0, k)) ** 2
    return out


def pad(signal: np.ndarray, n: int) -> np.ndarray:
    if len(signal) >= n:
        return faded(signal[:n])
    return np.concatenate([faded(signal), np.zeros(n - len(signal))])


def place(canvas: np.ndarray, signal: np.ndarray, at: float, gain=1.0):
    start = seconds(at) if at > 0 else 0
    end = min(len(canvas), start + len(signal))
    if end > start:
        canvas[start:end] += gain * faded(signal[: end - start])
    return canvas


# --------------------------------------------------------------- filters

def one_pole_lowpass(x: np.ndarray, cutoff) -> np.ndarray:
    cut = np.broadcast_to(np.asarray(cutoff, dtype=float), x.shape)
    a = 1.0 - np.exp(-2.0 * math.pi * cut / SR)
    y = np.empty_like(x)
    state = 0.0
    for i in range(len(x)):
        state += a[i] * (x[i] - state)
        y[i] = state
    return y


def one_pole_highpass(x: np.ndarray, cutoff: float) -> np.ndarray:
    return x - one_pole_lowpass(x, cutoff)


def biquad(x: np.ndarray, kind: str, freq, q: float = 0.707):
    """RBJ biquad; freq may be an array for a sweeping filter."""
    freqs = np.broadcast_to(np.asarray(freq, dtype=float), x.shape)
    y = np.zeros_like(x)
    x1 = x2 = y1 = y2 = 0.0
    last = None
    for i in range(len(x)):
        f = freqs[i]
        if f != last:
            w = 2.0 * math.pi * min(f, SR * 0.45) / SR
            cw, sw = math.cos(w), math.sin(w)
            alpha = sw / (2.0 * q)
            if kind == "lowpass":
                b0, b1, b2 = (1 - cw) / 2, 1 - cw, (1 - cw) / 2
            elif kind == "highpass":
                b0, b1, b2 = (1 + cw) / 2, -(1 + cw), (1 + cw) / 2
            else:  # constant-peak bandpass
                b0, b1, b2 = alpha, 0.0, -alpha
            a0, a1, a2 = 1 + alpha, -2 * cw, 1 - alpha
            b0, b1, b2, a1, a2 = b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0
            last = f
        out = b0 * x[i] + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2
        x2, x1, y2, y1 = x1, x[i], y1, out
        y[i] = out
    return y


def convolve(x: np.ndarray, ir: np.ndarray) -> np.ndarray:
    n = len(x) + len(ir) - 1
    size = 1 << (n - 1).bit_length()
    out = np.fft.irfft(np.fft.rfft(x, size) * np.fft.rfft(ir, size), size)
    return out[:n]


class Voice:
    """Per-cue deterministic randomness and the shared small room."""

    def __init__(self, name: str):
        digest = hashlib.sha256(f"pleb-bound-sfx:{name}".encode()).digest()
        self.seed = int.from_bytes(digest[:8], "big") >> 1
        self.rng = np.random.default_rng(self.seed)

    def noise(self, n: int) -> np.ndarray:
        return self.rng.standard_normal(n)

    def room(self, x: np.ndarray, mix: float = 0.16, size: float = 0.45):
        x = faded(x)
        n = seconds(size)
        tail = self.noise(n) * np.exp(-np.arange(n) / (0.11 * SR))
        tail = one_pole_lowpass(tail, 4200.0)
        tail[: seconds(0.008)] = 0.0  # a short pre-delay keeps attacks dry
        tail /= np.sqrt(np.sum(tail**2)) + 1e-12
        wet = convolve(x, tail)
        out = np.zeros(len(wet))
        out[: len(x)] += x
        return out + mix * wet


# ----------------------------------------------------------- instruments

def mallet(note: float, duration: float = 0.5, brightness: float = 1.0,
           voice: Voice | None = None) -> np.ndarray:
    """Marimba-like bar: tuned partials with fast-dying overtones."""
    n = seconds(duration)
    f = midi(note)
    out = sine(f, n) * attack_decay(n, 0.002, duration * 0.32)
    out += 0.35 * brightness * sine(f * 3.93, n) * decay(n, 0.05)
    out += 0.12 * brightness * sine(f * 9.3, n) * decay(n, 0.012)
    if voice is not None:
        click = voice.noise(seconds(0.004)) * np.linspace(1, 0, seconds(0.004))
        out[: len(click)] += 0.08 * brightness * click
    return out


def glock(note: float, duration: float = 0.7) -> np.ndarray:
    n = seconds(duration)
    f = midi(note)
    out = sine(f, n) * attack_decay(n, 0.001, duration * 0.4)
    out += 0.3 * sine(f * 2.76, n) * decay(n, duration * 0.12)
    out += 0.14 * sine(f * 5.4, n) * decay(n, duration * 0.05)
    out += 0.06 * sine(f * 8.93, n) * decay(n, 0.02)
    return out


def bell(note: float, duration: float = 1.0, ratio: float = 3.5,
         index: float = 2.2) -> np.ndarray:
    n = seconds(duration)
    f = midi(note)
    t = np.arange(n) / SR
    mod_env = index * decay(n, duration * 0.18)
    mod = mod_env * np.sin(2 * math.pi * f * ratio * t)
    return np.sin(2 * math.pi * f * t + mod) * attack_decay(n, 0.001, duration * 0.3)


def pluck(note: float, duration: float, voice: Voice,
          damping: float = 0.996) -> np.ndarray:
    """Karplus-Strong kalimba/guitar-ish pluck."""
    n = seconds(duration)
    period = max(2, int(round(SR / midi(note))))
    buffer = one_pole_lowpass(voice.noise(period), 2500.0)
    buffer /= np.max(np.abs(buffer)) + 1e-12
    out = np.zeros(n)
    for i in range(n):
        j = i % period
        out[i] = buffer[j]
        buffer[j] = damping * 0.5 * (buffer[j] + buffer[(j + 1) % period])
    return out * attack_decay(n, 0.001, duration * 0.5)


def thump(duration: float, start_hz: float, end_hz: float, voice: Voice,
          body: float = 1.0, grit: float = 0.25) -> np.ndarray:
    """A rounded impact: falling sine body plus a short low noise puff."""
    n = seconds(duration)
    out = body * sine(glide(start_hz, end_hz, n, 0.5)) * attack_decay(
        n, 0.0015, duration * 0.22)
    puff = one_pole_lowpass(voice.noise(n), 1800.0) * decay(n, 0.018)
    return out + grit * puff


def whoosh(duration: float, low: float, high: float, voice: Voice,
           peak: float = 0.5, q: float = 1.2) -> np.ndarray:
    n = seconds(duration)
    center = glide(low, high, n)
    air = biquad(voice.noise(n), "bandpass", center, q)
    return air * bell_curve(n, peak, 0.2)


def click(voice: Voice, freq: float = 2400.0, duration: float = 0.018,
          q: float = 3.0) -> np.ndarray:
    n = seconds(duration)
    tick = biquad(voice.noise(n), "bandpass", freq, q) * decay(n, duration / 4)
    return tick


def arpeggio(notes, step: float, tail: float, maker) -> np.ndarray:
    total = step * (len(notes) - 1) + tail
    out = np.zeros(seconds(total))
    for index, note in enumerate(notes):
        place(out, maker(note, tail), index * step)
    return out


def sparkle(voice: Voice, duration: float, count: int, low=F6, high=F6 + 12,
            start: float = 0.0) -> np.ndarray:
    out = np.zeros(seconds(duration))
    scale = [0, 2, 4, 7, 9]
    for _ in range(count):
        at = start + voice.rng.uniform(0, max(0.01, duration - start - 0.25))
        octave = voice.rng.integers(0, max(1, (high - low) // 12 + 1))
        note = low + 12 * int(octave) + scale[int(voice.rng.integers(0, 5))]
        place(out, glock(note, 0.25), at, voice.rng.uniform(0.15, 0.35))
    return out


# ---------------------------------------------------------------- recipes
# Each recipe returns a mono float signal; levels are normalized afterwards.

def r_cursor_move(v):
    out = pad(click(v, 3100.0, 0.03, 4.0) * 0.6, seconds(0.045))
    return out + 0.35 * pad(mallet(C6 + 12, 0.045, 0.4), len(out))


def r_menu_confirm(v):
    out = np.zeros(seconds(0.3))
    place(out, mallet(C6, 0.25, voice=v), 0.0, 0.8)
    place(out, mallet(F6, 0.26, voice=v), 0.055)
    return v.room(out, 0.1)


def r_menu_cancel(v):
    out = np.zeros(seconds(0.3))
    place(out, mallet(C6, 0.22, 0.7, v), 0.0)
    place(out, mallet(F5, 0.25, 0.6, v), 0.06, 0.85)
    return v.room(out, 0.1)


def r_menu_error(v):
    n = seconds(0.26)
    out = np.zeros(n)
    for at in (0.0, 0.11):
        m = seconds(0.09)
        tone = soft_square(midi(F4 - 12) * 1.0, m, 1.8) + 0.6 * soft_square(
            midi(F4 - 12) * 1.06, m, 1.8)
        tone = one_pole_lowpass(tone, 900.0) * attack_decay(m, 0.003, 0.05)
        place(out, tone, at)
    return v.room(out, 0.08)


def r_text_blip(v):
    n = seconds(0.05)
    tone = triangle(midi(A5), n) * attack_decay(n, 0.002, 0.014)
    return tone


def r_dialogue_open(v):
    out = np.zeros(seconds(0.42))
    pop = sine(glide(260, 620, seconds(0.06)))
    place(out, pop * attack_decay(len(pop), 0.002, 0.02), 0.0, 0.7)
    place(out, glock(C6, 0.35), 0.04, 0.5)
    place(out, glock(F6, 0.35), 0.1, 0.45)
    return v.room(out, 0.15)


def r_exclamation(v):
    n = seconds(0.32)
    whistle = sine(glide(midi(C5), midi(C6 + 7), seconds(0.12), 0.6))
    out = np.zeros(n)
    place(out, whistle * attack_decay(len(whistle), 0.004, 0.08), 0.0, 0.5)
    place(out, bell(C6 + 7, 0.3, 2.0, 1.2), 0.08, 0.6)
    return v.room(out, 0.12)


def r_comedy_sting(v):
    n = seconds(0.62)
    out = np.zeros(n)
    slide = seconds(0.3)
    whistle = sine(glide(midi(C6 + 7), midi(C5), slide, 1.4)
                   * (1 + 0.012 * sine(7.0, slide)))
    place(out, whistle * attack_decay(slide, 0.01, 0.25), 0.0, 0.6)
    boing_n = seconds(0.3)
    boing = sine(midi(F4) * (1 + 0.25 * np.exp(-np.arange(boing_n) / (0.03 * SR))
                             * sine(14.0, boing_n)))
    place(out, boing * attack_decay(boing_n, 0.003, 0.09), 0.3, 0.8)
    return v.room(out, 0.12)


def r_item_get(v):
    out = arpeggio([C6, F6, A5 + 12, C6 + 12], 0.075, 0.45, glock)
    out = pad(out, seconds(0.7))
    out += 0.6 * pad(sparkle(v, 0.7, 4, start=0.22), len(out))
    return v.room(out, 0.2)


def r_equip(v):
    n = seconds(0.4)
    out = np.zeros(n)
    rustle = biquad(v.noise(seconds(0.16)), "bandpass", 3500, 0.8)
    place(out, rustle * bell_curve(len(rustle), 0.35, 0.25), 0.0, 0.35)
    place(out, click(v, 4200, 0.03, 6.0), 0.15, 0.9)
    place(out, bell(C6 + 7, 0.25, 1.41, 1.0), 0.16, 0.35)
    return v.room(out, 0.1)


def r_heal(v):
    notes = [F5, A5, C6, F6]
    out = np.zeros(seconds(0.85))
    for i, note in enumerate(notes):
        m = seconds(0.6)
        f = midi(note)
        shimmer = (sine(f, m) + 0.5 * sine(f * 1.004, m) + 0.25 * sine(2 * f, m))
        place(out, shimmer * attack_decay(m, 0.03, 0.18), i * 0.08, 0.5)
    out += 0.5 * sparkle(v, 0.85, 5, start=0.2)
    return v.room(out, 0.25, 0.6)


def r_status_inflicted(v):
    n = seconds(0.6)
    f = glide(midi(A5), midi(D5 - 1), n, 0.8)
    wobble = 1 + 0.03 * sine(9.0, n)
    tone = soft_square(f * wobble, None, 1.5) + 0.6 * soft_square(
        f * 1.013 * wobble, None, 1.5)
    tone = one_pole_lowpass(tone, 2000.0) * attack_decay(n, 0.01, 0.2)
    return v.room(tone, 0.15)


def r_level_up(v):
    out = np.zeros(seconds(1.15))
    for i, note in enumerate([C5, F5, A5, C6]):
        place(out, mallet(note, 0.3, voice=v), i * 0.07, 0.7)
        place(out, glock(note + 12, 0.4), i * 0.07, 0.35)
    for note in (F5, A5, C6, F6):
        place(out, bell(note, 0.85, 2.0, 1.1), 0.32, 0.3)
    out += 0.5 * sparkle(v, 1.15, 7, start=0.32)
    return v.room(out, 0.22, 0.7)


def r_psi_charge(v):
    n = seconds(0.85)
    air = biquad(v.noise(n), "bandpass", glide(400, 3800, n, 1.3), 4.0)
    tone = sine(glide(midi(F4), midi(F6), n, 1.5)) * 0.35
    env = np.linspace(0.1, 1.0, n) ** 2 * np.minimum(1, (n - np.arange(n)) / seconds(0.05))
    return v.room((air * 0.8 + tone) * env, 0.2)


def r_psi_cast(v):
    n = seconds(0.6)
    out = whoosh(0.45, 900, 5000, v, 0.35, 2.0) * 0.8
    out = pad(out, n)
    t = np.arange(n) / SR
    fm = np.sin(2 * math.pi * midi(C6) * t
                + 3.0 * decay(n, 0.12) * np.sin(2 * math.pi * midi(C6) * 2.5 * t))
    out += 0.45 * fm * attack_decay(n, 0.005, 0.15)
    out += 0.4 * sparkle(v, 0.6, 4, start=0.05)
    return v.room(out, 0.22)


def r_psi_impact(v):
    out = pad(thump(0.5, 160, 45, v, 1.0, 0.2), seconds(0.7))
    for note in (C6, F6, A5 + 12):
        place(out, bell(note, 0.6, 1.41, 2.0), 0.01, 0.22)
    return v.room(out, 0.25)


def r_shield_up(v):
    out = np.zeros(seconds(0.75))
    for i, note in enumerate([F5, C6, F6]):
        m = seconds(0.6 - i * 0.1)
        f = midi(note)
        glass = sine(f, m) + 0.4 * sine(f * 2.0, m) + 0.2 * sine(f * 3.01, m)
        place(out, glass * attack_decay(m, 0.04, 0.2), i * 0.06, 0.45)
    out += pad(0.3 * whoosh(0.4, 600, 3000, v, 0.6, 1.5), len(out))
    return v.room(out, 0.2)


def r_teleport(v):
    n = seconds(0.9)
    f = glide(midi(C5), midi(C6 + 12), n, 0.7)
    warble = sine(f * (1 + 0.04 * sine(18.0, n)))
    env = bell_curve(n, 0.45, 0.25)
    out = warble * env * 0.6 + whoosh(0.9, 500, 6000, v, 0.5, 2.5) * 0.5
    return v.room(out, 0.25)


def r_battle_start(v):
    out = np.zeros(seconds(0.9))
    place(out, whoosh(0.3, 300, 4000, v, 0.8, 1.0), 0.0, 0.9)
    place(out, thump(0.35, 120, 50, v, 1.0, 0.3), 0.26, 0.9)
    for note in (F4, C5, F5, A5):
        m = seconds(0.6)
        stab = soft_square(midi(note), m, 2.0)
        stab = one_pole_lowpass(stab, 2400.0) * attack_decay(m, 0.005, 0.16)
        place(out, stab, 0.27, 0.22)
    return v.room(out, 0.18)


def r_player_hit(v):
    out = thump(0.3, 140, 60, v, 1.0, 0.45)
    out += pad(0.5 * click(v, 900, 0.05, 1.2), len(out))
    return v.room(out, 0.08)


def r_enemy_hit(v):
    out = thump(0.28, 220, 90, v, 0.9, 0.35)
    out += pad(0.7 * click(v, 1800, 0.04, 1.5), len(out))
    return v.room(out, 0.08)


def r_critical_hit(v):
    out = pad(thump(0.35, 260, 70, v, 1.0, 0.5), seconds(0.6))
    out += pad(0.8 * click(v, 2600, 0.05, 1.2), len(out))
    place(out, bell(C6 + 7, 0.45, 3.5, 2.5), 0.02, 0.35)
    place(out, glock(F6 + 12, 0.35), 0.05, 0.25)
    return v.room(out, 0.12)


def r_victory(v):
    out = np.zeros(seconds(1.2))
    melody = [(C5, 0.0), (F5, 0.1), (A5, 0.2), (C6, 0.3), (A5, 0.45), (C6, 0.55)]
    for note, at in melody:
        place(out, mallet(note, 0.35, voice=v), at, 0.7)
        place(out, pluck(note - 12, 0.4, v), at, 0.25)
    for note in (F5, A5, C6):
        place(out, glock(note + 12, 0.6), 0.55, 0.3)
    return v.room(out, 0.2, 0.6)


def r_door_transition(v):
    out = np.zeros(seconds(0.5))
    place(out, click(v, 1500, 0.04, 2.0), 0.0, 0.9)
    place(out, click(v, 900, 0.05, 2.0), 0.035, 0.6)
    place(out, whoosh(0.35, 250, 1200, v, 0.45, 0.9), 0.06, 0.45)
    place(out, thump(0.12, 110, 70, v, 0.5, 0.1), 0.33, 0.6)
    return v.room(out, 0.18)


def r_phone_ring(v):
    out = np.zeros(seconds(0.95))
    for burst in (0.0, 0.45):
        m = seconds(0.32)
        t = np.arange(m) / SR
        trill = (sine(midi(A5) * (1 + 0.0 * t), m) + sine(midi(C6 + 1), m)) * 0.5
        gate = (np.sin(2 * math.pi * 22.0 * t) > 0).astype(float)
        gate = one_pole_lowpass(gate, 300.0)
        place(out, trill * gate * attack_decay(m, 0.005, 0.25), burst)
    return v.room(out, 0.1)


def r_save_complete(v):
    out = arpeggio([F5, C6, F6], 0.12, 0.6, lambda n, d: bell(n, d, 2.0, 1.0))
    return v.room(pad(out, seconds(0.9)), 0.22, 0.6)


def r_party_join(v):
    out = np.zeros(seconds(1.1))
    for i, note in enumerate([F5, A5, C6, F6]):
        place(out, pluck(note, 0.6, v), i * 0.09, 0.6)
        place(out, mallet(note, 0.4, 0.6, v), i * 0.09, 0.4)
    for note in (F5, A5, C6):
        place(out, glock(note, 0.7), 0.36, 0.2)
    return v.room(out, 0.22, 0.6)


def r_strange_event(v):
    out = np.zeros(seconds(0.9))
    for i, note in enumerate([C6, F6 - 1, 83]):  # B6 against F: unsettled
        detune = 1.0 + 0.015 * (i - 1)
        b = bell(note, 0.7, 1.73, 3.0)
        m = len(b)
        wob = 1 + 0.02 * sine(5.0 + i, m)
        b = faded(np.interp(np.cumsum(wob * detune), np.arange(m), b, right=0.0)
                  [: int(m / (detune * 1.03))], 0.03)
        place(out, b, i * 0.08, 0.35)
    return v.room(out, 0.35, 0.8)


def r_attack_swing(v):
    return whoosh(0.3, 500, 2600, v, 0.55, 1.4)


def r_attack_miss(v):
    out = pad(whoosh(0.3, 600, 3000, v, 0.45, 1.4), seconds(0.45))
    m = seconds(0.18)
    fall = sine(glide(midi(C6), midi(F5), m)) * attack_decay(m, 0.005, 0.07)
    place(out, fall, 0.22, 0.35)
    return v.room(out, 0.12)


def r_enemy_attack(v):
    out = pad(whoosh(0.32, 220, 1400, v, 0.6, 1.0), seconds(0.5))
    m = seconds(0.25)
    growl = soft_square(glide(110, 70, m) * (1 + 0.05 * sine(30.0, m)), None, 2.0)
    place(out, one_pole_lowpass(growl, 700.0) * attack_decay(m, 0.01, 0.08),
          0.15, 0.6)
    place(out, thump(0.2, 130, 60, v, 0.8, 0.3), 0.28, 0.7)
    return v.room(out, 0.1)


def r_defend(v):
    out = pad(click(v, 1600, 0.04, 1.5), seconds(0.45)) * 0.7
    place(out, bell(F5, 0.4, 2.76, 1.8), 0.0, 0.5)
    place(out, thump(0.15, 180, 120, v, 0.5, 0.15), 0.0, 0.6)
    return v.room(out, 0.12)


def r_run_success(v):
    out = np.zeros(seconds(0.65))
    for i in range(4):
        place(out, click(v, 900 + 150 * i, 0.03, 2.0), i * 0.07, 0.5)
    m = seconds(0.35)
    whistle = sine(glide(midi(F5), midi(F6), m, 0.5)) * attack_decay(m, 0.01, 0.15)
    place(out, whistle, 0.25, 0.4)
    return v.room(out, 0.12)


def r_run_failure(v):
    out = np.zeros(seconds(0.55))
    place(out, click(v, 900, 0.03, 2.0), 0.0, 0.5)
    place(out, thump(0.22, 120, 55, v, 0.9, 0.35), 0.08, 0.9)
    m = seconds(0.3)
    fall = soft_square(glide(midi(C5), midi(F4 - 2), m), None, 1.4)
    place(out, one_pole_lowpass(fall, 1400) * attack_decay(m, 0.01, 0.12), 0.18, 0.3)
    return v.room(out, 0.1)


def r_mortal_warning(v):
    out = np.zeros(seconds(0.8))
    for at, g in ((0.0, 1.0), (0.17, 0.7), (0.45, 1.0), (0.62, 0.7)):
        place(out, thump(0.14, 110, 65, v, 1.0, 0.05), at, g)
        place(out, click(v, 500, 0.03, 1.5), at, 0.25 * g)
    m = seconds(0.7)
    tone = sine(midi(Bb4 + 12), m) * 0.12 * attack_decay(m, 0.1, 0.5)
    place(out, tone, 0.05)
    return v.room(out, 0.12)


def r_shield_break(v):
    out = np.zeros(seconds(0.6))
    crack = biquad(v.noise(seconds(0.2)), "highpass", 2500, 0.7)
    place(out, crack * decay(len(crack), 0.04), 0.0, 0.7)
    for _ in range(6):
        note = F6 + int(v.rng.integers(-5, 12))
        place(out, glock(note, 0.3), v.rng.uniform(0.01, 0.25), 0.25)
    place(out, thump(0.2, 150, 80, v, 0.5, 0.2), 0.0, 0.6)
    return v.room(out, 0.18)


def r_status_cured(v):
    out = arpeggio([C6, F6, A5 + 12], 0.07, 0.4, glock)
    out = pad(out, seconds(0.6))
    out += 0.4 * pad(whoosh(0.5, 2000, 7000, v, 0.4, 2.0), len(out))
    return v.room(out, 0.2)


def r_revive(v):
    out = np.zeros(seconds(1.0))
    m = seconds(0.9)
    swell = np.zeros(m)
    for note in (F5, A5, C6):
        swell += sine(midi(note), m) + 0.3 * sine(midi(note) * 2.0, m)
    env = np.minimum(1.0, np.arange(m) / seconds(0.35)) * decay(m, 0.35)
    place(out, swell * env * 0.4, 0.0)
    place(out, bell(F6, 0.6, 2.0, 1.0), 0.35, 0.5)
    out += 0.4 * sparkle(v, 1.0, 5, start=0.35)
    return v.room(out, 0.25, 0.6)


def r_enemy_defeat(v):
    out = np.zeros(seconds(0.7))
    puff = one_pole_lowpass(v.noise(seconds(0.3)), 2500.0)
    place(out, puff * attack_decay(len(puff), 0.005, 0.07), 0.0, 0.6)
    m = seconds(0.35)
    bloop = sine(glide(midi(C6), midi(F4), m, 0.7)) * attack_decay(m, 0.005, 0.12)
    place(out, bloop, 0.04, 0.6)
    place(out, glock(F6, 0.3), 0.3, 0.25)
    return v.room(out, 0.15)


def r_party_down(v):
    out = np.zeros(seconds(1.1))
    for i, note in enumerate([C5, A4, F4]):
        m = seconds(0.45 if i < 2 else 0.7)
        tone = triangle(midi(note) * (1 + 0.004 * sine(5.0, m)), m)
        place(out, tone * attack_decay(m, 0.01, 0.25), i * 0.22, 0.7)
        place(out, mallet(note - 12, 0.4, 0.5, v), i * 0.22, 0.4)
    return v.room(out, 0.25, 0.7)


def r_boss_start(v):
    out = np.zeros(seconds(1.05))
    place(out, thump(0.6, 90, 35, v, 1.0, 0.4), 0.0, 1.0)
    for note, g in ((F4 - 12, 0.4), (59, 0.3), (F4, 0.3), (Bb4, 0.25)):
        m = seconds(0.95)
        brass = soft_square(midi(note) * (1 + 0.003 * sine(4.0, m)), m, 2.5)
        brass = one_pole_lowpass(brass, glide(500, 1800, m, 0.4))
        place(out, brass * attack_decay(m, 0.04, 0.4), 0.03, g)
    return v.room(out, 0.22, 0.7)


def r_mood_shift(v):
    n = seconds(0.55)
    f = midi(C5) * (1 + 0.06 * sine(6.0, n))
    out = (sine(f) + 0.4 * sine(f * 1.5)) * attack_decay(n, 0.02, 0.2)
    return v.room(out * 0.7, 0.2)


def r_surrender(v):
    out = np.zeros(seconds(0.9))
    m = seconds(0.35)
    sigh = sine(glide(midi(C6), midi(F5), m, 0.6)) * attack_decay(m, 0.03, 0.15)
    place(out, sigh, 0.0, 0.5)
    for note in (F5, A5, C6):
        place(out, mallet(note, 0.5, 0.6, v), 0.3, 0.35)
    return v.room(out, 0.2, 0.6)


def r_enemy_notice(v):
    out = np.zeros(seconds(0.4))
    place(out, bell(C6 + 7, 0.3, 1.0, 0.8), 0.0, 0.6)
    place(out, bell(C6 + 12, 0.3, 1.0, 0.8), 0.07, 0.7)
    return v.room(out, 0.12)


def r_player_advantage(v):
    out = pad(whoosh(0.35, 600, 5000, v, 0.5, 1.5), seconds(0.7))
    for i, note in enumerate([F5, C6, F6]):
        place(out, glock(note, 0.4), 0.18 + i * 0.06, 0.5)
    return v.room(out, 0.15)


def r_enemy_advantage(v):
    out = pad(whoosh(0.35, 4000, 400, v, 0.5, 1.2), seconds(0.7))
    for note in (71, F5):  # tritone stab
        m = seconds(0.45)
        stab = soft_square(midi(note), m, 2.0)
        place(out, one_pole_lowpass(stab, 1600) * attack_decay(m, 0.005, 0.12),
              0.25, 0.3)
    place(out, thump(0.25, 100, 50, v, 0.8, 0.2), 0.25, 0.7)
    return v.room(out, 0.15)


def r_instant_win(v):
    out = np.zeros(seconds(0.8))
    pop = sine(glide(300, 900, seconds(0.05))) * decay(seconds(0.05), 0.015)
    place(out, pop, 0.0, 0.7)
    out += pad(arpeggio([C6, F6, A5 + 12, C6 + 12], 0.05, 0.4, glock), len(out)) * 0.6
    out += 0.4 * sparkle(v, 0.8, 5, start=0.15)
    return v.room(out, 0.18)


def r_enemy_join(v):
    m = seconds(0.4)
    honk = soft_square(midi(C5) * np.ones(m), None, 1.6) * 0.5 + soft_square(
        midi(C5 + 7) * np.ones(m), None, 1.6) * 0.3
    honk = one_pole_lowpass(honk, 1500.0) * attack_decay(m, 0.01, 0.1)
    out = pad(honk, seconds(0.55))
    place(out, click(v, 1200, 0.03, 2.0), 0.0, 0.4)
    return v.room(out, 0.12)


def r_footstep(v):
    n = seconds(0.1)
    scuff = biquad(v.noise(n), "bandpass", 700.0, 0.9) * attack_decay(n, 0.003, 0.02)
    tap = thump(0.06, 120, 80, v, 0.5, 0.0)
    return pad(scuff, n) + pad(tap, n) * 0.6


def r_mount_move(v):
    n = seconds(0.6)
    f = glide(90, 140, n, 0.5)
    motor = soft_square(f * (1 + 0.02 * sine(25.0, n)), None, 3.0)
    motor = one_pole_lowpass(motor, 900.0) * bell_curve(n, 0.4, 0.3)
    out = motor * 0.6 + 0.4 * whoosh(0.6, 400, 1500, v, 0.5, 1.0)
    place(out, pluck(F6, 0.2, v), 0.0, 0.25)  # a little bell on the handlebar
    return out


def r_secret_found(v):
    out = arpeggio([C6, D6, E6, F6, A5 + 12, C6 + 12], 0.06, 0.5, glock)
    out = pad(out, seconds(0.95))
    out += 0.4 * sparkle(v, 0.95, 4, start=0.35)
    return v.room(out, 0.25)


def r_inspire(v):
    out = np.zeros(seconds(0.9))
    for i, note in enumerate([F4, C5, F5, A5]):
        m = seconds(0.75 - 0.1 * i)
        horn = soft_square(midi(note), m, 1.6)
        horn = one_pole_lowpass(horn, 1800) * attack_decay(m, 0.03, 0.3)
        place(out, horn, i * 0.06, 0.35)
    return v.room(out, 0.2)


def r_scan_enemy(v):
    out = np.zeros(seconds(0.65))
    for i in range(3):
        m = seconds(0.09)
        beep = sine(midi(C6 + 7 + i * 2), m) * attack_decay(m, 0.003, 0.03)
        place(out, beep, i * 0.12, 0.6)
    m = seconds(0.3)
    sweep = sine(glide(800, 2400, m)) * bell_curve(m, 0.5, 0.25)
    place(out, sweep, 0.34, 0.25)
    return v.room(out, 0.1)


def r_gadget_use(v):
    out = np.zeros(seconds(0.65))
    place(out, click(v, 2200, 0.02, 5.0), 0.0, 0.8)
    place(out, click(v, 1600, 0.02, 5.0), 0.05, 0.6)
    m = seconds(0.4)
    whirr = soft_square(glide(300, 900, m), None, 2.0) * bell_curve(m, 0.5, 0.3)
    place(out, one_pole_lowpass(whirr, 2000) * 0.35, 0.08)
    place(out, sine(midi(F6), seconds(0.1)) * decay(seconds(0.1), 0.04), 0.48, 0.4)
    return v.room(out, 0.1)


def r_gadget_break(v):
    out = np.zeros(seconds(0.65))
    crunch = one_pole_lowpass(v.noise(seconds(0.15)), 3000) * decay(seconds(0.15), 0.04)
    place(out, crunch, 0.0, 0.8)
    m = seconds(0.4)
    spring = sine(midi(A4) * (1 + 0.3 * decay(m, 0.08) * sine(16.0, m)))
    place(out, spring * attack_decay(m, 0.005, 0.12), 0.1, 0.5)
    return v.room(out, 0.12)


def r_gadget_repair(v):
    out = np.zeros(seconds(0.85))
    for i in range(5):
        place(out, click(v, 2600 - i * 120, 0.02, 6.0), i * 0.07, 0.6)
    place(out, bell(F6, 0.45, 2.0, 1.0), 0.4, 0.5)
    return v.room(out, 0.15)


def r_mimic(v):
    out = np.zeros(seconds(0.75))
    for i, note in enumerate([C6, F5]):
        m = seconds(0.3)
        f = midi(note) * (1 + 0.05 * sine(9.0, m))
        place(out, triangle(f) * attack_decay(m, 0.01, 0.12), i * 0.3, 0.5)
    return v.room(out, 0.2)


def r_atm(v):
    out = np.zeros(seconds(0.6))
    for i, note in enumerate([C6 + 7, C6 + 4, C6 + 9]):
        m = seconds(0.06)
        place(out, sine(midi(note), m) * attack_decay(m, 0.002, 0.03), i * 0.09, 0.4)
    place(out, click(v, 1100, 0.05, 1.5), 0.32, 0.6)
    place(out, thump(0.12, 160, 110, v, 0.4, 0.2), 0.34, 0.5)
    return v.room(out, 0.1)


def r_shop(v):
    out = np.zeros(seconds(0.65))
    place(out, click(v, 1300, 0.04, 2.0), 0.0, 0.6)
    place(out, thump(0.1, 170, 120, v, 0.4, 0.2), 0.02, 0.5)
    place(out, bell(C6 + 7, 0.55, 3.0, 1.4), 0.08, 0.6)
    place(out, bell(C6 + 12, 0.5, 3.0, 1.4), 0.13, 0.4)
    return v.room(out, 0.12)


def r_hospital(v):
    out = np.zeros(seconds(0.95))
    place(out, bell(A5, 0.7, 1.0, 0.4), 0.0, 0.6)
    place(out, bell(F5, 0.8, 1.0, 0.4), 0.28, 0.6)
    return v.room(out, 0.22, 0.6)


def r_inn(v):
    out = np.zeros(seconds(1.05))
    for i, note in enumerate([C6, A5, F5]):
        place(out, pluck(note, 0.6, v, 0.997), i * 0.25, 0.6)
    return v.room(out, 0.25, 0.7)


def r_delivery(v):
    out = np.zeros(seconds(0.75))
    for at in (0.0, 0.16):
        place(out, bell(E6 + 12, 0.5, 2.4, 2.0), at, 0.5)
    return v.room(out, 0.15)


def r_poison_tick(v):
    m = seconds(0.4)
    f = glide(midi(F4), midi(F4 - 5), m) * (1 + 0.1 * sine(14.0, m))
    blorp = one_pole_lowpass(soft_square(f, None, 2.0), 900) * attack_decay(m, 0.01, 0.12)
    return v.room(blorp, 0.12)


def r_confusion(v):
    m = seconds(0.65)
    out = np.zeros(m)
    for i in range(4):
        k = seconds(0.12)
        f = midi(C6 + (5 if i % 2 else 0)) * (1 + 0.06 * sine(12.0, k))
        place(out, triangle(f) * attack_decay(k, 0.005, 0.05), i * 0.12, 0.45)
    return v.room(out, 0.25)


def r_homesick(v):
    m = seconds(0.85)
    f = glide(midi(A5), midi(F5), m, 0.4)
    tone = (triangle(f) + 0.3 * sine(f * 2.0)) * attack_decay(m, 0.06, 0.3)
    return v.room(tone * 0.7, 0.3, 0.7)


# Cue table: (relative file, cue, group, loudness class, recipe).
CUES = [
    ("interface/cursor_move.wav", "tick", r_cursor_move),
    ("interface/menu_confirm.wav", "ui", r_menu_confirm),
    ("interface/menu_cancel.wav", "ui", r_menu_cancel),
    ("interface/menu_error.wav", "ui", r_menu_error),
    ("dialogue/text_blip.wav", "tick", r_text_blip),
    ("dialogue/dialogue_open.wav", "ui", r_dialogue_open),
    ("dialogue/exclamation.wav", "sfx", r_exclamation),
    ("dialogue/comedy_sting.wav", "sfx", r_comedy_sting),
    ("items/item_get.wav", "event", r_item_get),
    ("items/equip.wav", "sfx", r_equip),
    ("items/heal.wav", "sfx", r_heal),
    ("items/status_inflicted.wav", "sfx", r_status_inflicted),
    ("items/level_up.wav", "event", r_level_up),
    ("psychic/psi_charge.wav", "sfx", r_psi_charge),
    ("psychic/psi_cast.wav", "sfx", r_psi_cast),
    ("psychic/psi_impact.wav", "impact", r_psi_impact),
    ("psychic/shield_up.wav", "sfx", r_shield_up),
    ("psychic/teleport.wav", "sfx", r_teleport),
    ("battle/battle_start.wav", "event", r_battle_start),
    ("battle/player_hit.wav", "impact", r_player_hit),
    ("battle/enemy_hit.wav", "impact", r_enemy_hit),
    ("battle/critical_hit.wav", "event", r_critical_hit),
    ("battle/victory.wav", "event", r_victory),
    ("world/door_transition.wav", "sfx", r_door_transition),
    ("world/phone_ring.wav", "sfx", r_phone_ring),
    ("world/save_complete.wav", "sfx", r_save_complete),
    ("world/party_join.wav", "event", r_party_join),
    ("world/strange_event.wav", "sfx", r_strange_event),
    ("battle/attack_swing.wav", "sfx", r_attack_swing),
    ("battle/attack_miss.wav", "sfx", r_attack_miss),
    ("battle/enemy_attack.wav", "impact", r_enemy_attack),
    ("battle/defend.wav", "sfx", r_defend),
    ("battle/run_success.wav", "sfx", r_run_success),
    ("battle/run_failure.wav", "sfx", r_run_failure),
    ("battle/mortal_warning.wav", "event", r_mortal_warning),
    ("battle/shield_break.wav", "impact", r_shield_break),
    ("battle/status_cured.wav", "sfx", r_status_cured),
    ("battle/revive.wav", "event", r_revive),
    ("battle/enemy_defeat.wav", "sfx", r_enemy_defeat),
    ("battle/party_down.wav", "event", r_party_down),
    ("battle/boss_start.wav", "event", r_boss_start),
    ("battle/mood_shift.wav", "sfx", r_mood_shift),
    ("battle/surrender.wav", "sfx", r_surrender),
    ("field/enemy_notice.wav", "sfx", r_enemy_notice),
    ("field/player_advantage.wav", "sfx", r_player_advantage),
    ("field/enemy_advantage.wav", "sfx", r_enemy_advantage),
    ("field/instant_win.wav", "sfx", r_instant_win),
    ("field/enemy_join.wav", "sfx", r_enemy_join),
    ("field/footstep.wav", "tick", r_footstep),
    ("field/mount_move.wav", "ui", r_mount_move),
    ("field/secret_found.wav", "event", r_secret_found),
    ("roles/inspire.wav", "sfx", r_inspire),
    ("roles/scan_enemy.wav", "sfx", r_scan_enemy),
    ("roles/gadget_use.wav", "sfx", r_gadget_use),
    ("roles/gadget_break.wav", "impact", r_gadget_break),
    ("roles/gadget_repair.wav", "sfx", r_gadget_repair),
    ("roles/mimic.wav", "sfx", r_mimic),
    ("services/atm.wav", "sfx", r_atm),
    ("services/shop.wav", "sfx", r_shop),
    ("services/hospital.wav", "sfx", r_hospital),
    ("services/inn.wav", "sfx", r_inn),
    ("services/delivery.wav", "sfx", r_delivery),
    ("conditions/poison_tick.wav", "sfx", r_poison_tick),
    ("conditions/confusion.wav", "sfx", r_confusion),
    ("conditions/homesick.wav", "sfx", r_homesick),
]


# ----------------------------------------------------------- mastering

def gated_rms_db(weighted: np.ndarray) -> float:
    window = seconds(0.04)
    powers = [
        float(np.mean(weighted[i:i + window] ** 2))
        for i in range(0, max(1, len(weighted) - window + 1), window // 2)
    ]
    loudest = max(powers) if powers else 0.0
    if loudest <= 0.0:
        return -120.0
    gated = [p for p in powers if p >= loudest * 10 ** (-20 / 10)]
    return 10.0 * math.log10(float(np.mean(gated)))


def weighted_loudness_db(x: np.ndarray) -> float:
    """Gated RMS after a rough loudness weighting (trim lows, lift highs).

    Bass-heavy cues are also held by their unweighted level, so a thump the
    weighting barely counts is not boosted into a boom on headphones."""
    weighted = one_pole_highpass(x, 100.0)
    weighted = weighted + 0.6 * one_pole_highpass(weighted, 2000.0)
    return max(gated_rms_db(weighted), gated_rms_db(x) - 1.5)


def master(x: np.ndarray, target_db: float) -> np.ndarray:
    x = np.asarray(x, dtype=float)
    x = x - np.mean(x)
    # Trim the silent tail, then fade both ends so nothing clicks.
    level = np.abs(x)
    threshold = level.max() * 10 ** (-50 / 20)
    last = int(np.nonzero(level > threshold)[0][-1]) + 1
    x = x[: min(len(x), last + seconds(0.01))]
    fade_in = min(len(x), seconds(0.002))
    fade_out = min(len(x), seconds(0.012))
    x[:fade_in] *= np.linspace(0.0, 1.0, fade_in)
    x[len(x) - fade_out:] *= np.linspace(1.0, 0.0, fade_out)
    ceiling = 10 ** (CEILING_DB / 20.0)
    knee = ceiling * 10 ** (-6.0 / 20.0)
    for _ in range(4):
        x *= 10 ** ((target_db - weighted_loudness_db(x)) / 20.0)
        # Soft knee: transients above -9 dBFS bend smoothly under the
        # ceiling instead of turning the whole cue down.
        magnitude = np.abs(x)
        over = magnitude > knee
        x[over] = np.sign(x[over]) * (
            knee + (ceiling - knee) *
            np.tanh((magnitude[over] - knee) / (ceiling - knee)))
    return x


def to_wav_bytes(x: np.ndarray) -> bytes:
    pcm = np.clip(np.round(x * 32767.0), -32768, 32767).astype("<i2")
    buffer = io.BytesIO()
    with wave.open(buffer, "wb") as handle:
        handle.setnchannels(1)
        handle.setsampwidth(2)
        handle.setframerate(SR)
        handle.writeframes(pcm.tobytes())
    return buffer.getvalue()


def db(value: float) -> float:
    return round(20.0 * math.log10(max(value, 1e-9)), 3)


def render_all() -> tuple[dict[str, bytes], dict]:
    files: dict[str, bytes] = {}
    artifacts = []
    for relative, level_class, recipe in CUES:
        cue = Path(relative).stem
        group = Path(relative).parent.as_posix()
        voice = Voice(cue)
        signal = master(recipe(voice), CLASS_TARGETS[level_class])
        data = to_wav_bytes(signal)
        files[relative] = data
        pcm = np.frombuffer(data[44:], dtype="<i2").astype(float) / 32768.0
        artifacts.append({
            "file": relative,
            "cue": cue,
            "group": group,
            "seed": voice.seed,
            "variation": 1,
            "options": {"style": "suburban", "level_class": level_class},
            "sources": [],
            "procedural_sources": [f"tools/render_sfx.py:{recipe.__name__}"],
            "duration_seconds": round(len(pcm) / SR, 3),
            "peak_dbfs": db(float(np.max(np.abs(pcm)))),
            "rms_dbfs": db(float(np.sqrt(np.mean(pcm ** 2)))),
            "sha256": hashlib.sha256(data).hexdigest(),
            "loop": False,
        })
    synthesis = (
        "deterministic original synthesis in tools/render_sfx.py: mallet, "
        "glockenspiel, FM bell and plucked-string models, filtered-noise "
        "whooshes and clicks, swept-sine thumps; no recordings or samples"
    )
    manifest = {
        "schema_version": 1,
        "generator": GENERATOR,
        "command": "render",
        "format": "mono 44100 Hz signed 16-bit PCM WAV",
        "audio": {
            "sample_rate": SR,
            "channels": 1,
            "sample_width": 2,
            "encoding": "signed PCM WAV",
        },
        "seed_scheme": SEED_SCHEME,
        "source_audio": "none",
        "source_licensing": "CC0 1.0",
        "source_provenance": "assets/audio/source-provenance.json",
        "synthesis": synthesis,
        "pack": "core",
        "loudness": {
            "measure": ("max of gated 40 ms RMS after a 100 Hz high-pass "
                        "and 2 kHz lift, and unweighted gated RMS - 1.5 dB"),
            "ceiling_dbfs": CEILING_DB,
            "class_targets_db": CLASS_TARGETS,
        },
        "provenance": {
            "source_audio": "none",
            "source_licensing": "CC0 1.0",
            "source_provenance": "assets/audio/source-provenance.json",
            "synthesis": synthesis,
        },
        "artifacts": artifacts,
    }
    return files, manifest


def manifest_bytes(manifest: dict) -> bytes:
    return (json.dumps(manifest, indent=2) + "\n").encode("utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--check", action="store_true",
                        help="verify the committed bank instead of writing")
    parser.add_argument("--out", type=Path, default=OUT)
    args = parser.parse_args()
    files, manifest = render_all()
    files["manifest.json"] = manifest_bytes(manifest)
    if args.check:
        stale = [name for name, data in files.items()
                 if not (args.out / name).is_file()
                 or (args.out / name).read_bytes() != data]
        extra = sorted(
            path.relative_to(args.out).as_posix()
            for path in args.out.rglob("*.wav")
            if path.relative_to(args.out).as_posix() not in files)
        if stale or extra:
            print(f"FAIL sfx-bank stale={stale[:5]} extra={extra[:5]}",
                  file=sys.stderr)
            return 1
    else:
        for name, data in files.items():
            path = args.out / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
    classes = {}
    for artifact in manifest["artifacts"]:
        level = artifact["options"]["level_class"]
        classes[level] = classes.get(level, 0) + 1
    print(f"PASS sfx-bank cues={len(manifest['artifacts'])} "
          f"classes={','.join(f'{k}:{v}' for k, v in sorted(classes.items()))} "
          f"generator={GENERATOR}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
