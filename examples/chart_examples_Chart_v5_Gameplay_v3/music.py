"""Pulse Weave: an eight-step score and deterministic mono synthesizer."""
from array import array
from io import BytesIO
from math import exp, sin, tanh, tau
from random import Random
import sys
import wave

KEYS = "DFJK"
# Each slot is an eighth. Lower case sustains two beats; paired letters strike together.
THEME = (
    "D - F - J - K -", "J - F J D - - -",
    "F - J - K - J F", "D - - F J - FK -",
    "DJ - F - K J F -", "D - J - FK - - -",
)
BARS = (
    *["- - - - - - - -"] * 2, *THEME,
    "d - J - - - F J", "k - F - - - J D",
    "f - - K - - D -", "j - D F - - K -",
    "dK - F - - - J -", "Dk - J - - - F -",
    "DJ - F K J D F -", "FK - J D F K J -",
    "D F J K J F D -", "K J F D F J K -",
    "DK - F J DK - J D", "FJ - D K FJ - - -",
    "d - - - - - - -", "k - - - - - - -",
    *THEME,
    "d - J K - - F -", "k - F D - - J -",
    "DJ - FK - DJ F K -", "dk - - - - - - -",
)
# Bass root and four melodic pitches, ascending from D to K.
DM = (38, 62, 65, 69, 72)
BB = (34, 62, 65, 70, 74)
F = (41, 60, 65, 69, 72)
C = (36, 60, 64, 67, 74)
G = (31, 62, 67, 70, 74)
A = (33, 61, 64, 69, 73)
HARMONY = (DM, A) + (DM, BB, F, C, G, A) * 3 + (BB, A) + (DM, BB, F, C, G, A, BB, G, A, DM)
RATE = 8000
SECONDS = 64


def notes():
    for bar, row in enumerate(BARS):
        assert len(row.split()) == 8
        for slot, token in enumerate(row.split()):
            for key in token.strip("-"):
                yield bar * 4 + slot / 2, key.upper(), (2 if key.islower() else 0)


def render():
    """Plucked glass, soft pad, bass, kick and brushed noise. Time is in quarter notes."""
    assert len(BARS) == len(HARMONY) == SECONDS // 2
    mix = [0.] * (RATE * SECONDS)
    rng = Random(420)
    cache = {}

    def play(beat, voice, gain, pitch=0, length=.25):
        key = voice, pitch, length
        if key not in cache:
            freq = 440 * 2 ** ((pitch - 69) / 12)
            samples = []
            for i in range(round(length * RATE)):
                t = i / RATE
                p = tau * freq * t
                edge = min(1, t * 600, (length - t) * 90)
                if voice == "bell":
                    v = (sin(p) + .38 * sin(2*p) * exp(-9*t) + .16 * sin(3*p)) * exp(-6*t)
                elif voice == "bow":
                    v = (sin(p) + .37*sin(2*p + .35*sin(31*t))) * min(1, (length-t)*12)
                elif voice == "pad":
                    v = (sin(p) + sin(p*1.003)) * min(1, t*5, (length-t)*3)
                elif voice == "bass":
                    v = (sin(p) + .5*sin(2*p) + .25*sin(3*p)) * exp(-3*t)
                elif voice == "kick":
                    v = sin(tau*(54*t + 2.8*(1-exp(-44*t)))) * exp(-15*t)
                elif voice == "brush":
                    v = (rng.uniform(-1, 1) + .45*sin(tau*185*t)) * exp(-23*t)
                else:
                    v = (sin(tau*1740*t) + sin(tau*2350*t) + sin(tau*3100*t)) * exp(-50*t)
                samples.append(v * edge)
            cache[key] = samples
        start = round(beat * RATE / 2)
        for j, value in enumerate(cache[key][:len(mix)-start], start):
            mix[j] += gain * value

    for bar, chord in enumerate(HARMONY):
        b = 4 * bar
        for pitch in chord[1:4]:
            play(b, "pad", .032, pitch-12, 2)
        if bar < 2:
            for step in range(4):
                play(b+step, "bell", .14, 81 if step == 0 else 76, .14)
            continue
        play(b, "bass", .23, chord[0], 1.4)
        if bar in (20, 21, 31):
            play(b, "kick", .3)
            continue
        play(b+2.5, "bass", .16, chord[0]+7, .62)
        for step in (0, 2, 3.5) if 14 <= bar < 20 else (0, 2):
            play(b+step, "kick", .32)
        for step in (1, 3):
            play(b+step, "brush", .15)
        for step in range(1, 8, 2):
            play(b+step/2, "hat", .034)
    for b, key, sustain in notes():
        pitch = HARMONY[int(b//4)][1 + KEYS.index(key)]
        play(b, "bell", .235, pitch, .63)
        if sustain:
            play(b, "bow", .14, pitch-12, sustain/2)
            play(b+sustain, "bell", .145, pitch+12, .32)
        else:
            play(b+.75, "bell", .038, pitch, .31)
    frames = array("h", (round(24500*tanh(v*1.3)) for v in mix))
    if sys.byteorder != "little":
        frames.byteswap()
    out = BytesIO()
    with wave.open(out, "wb") as wav:
        wav.setparams((1, 2, RATE, 0, "NONE", ""))
        wav.writeframes(frames.tobytes())
    return out.getvalue()
