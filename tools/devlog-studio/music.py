"""Generate original instrumental music from notes and synthesized waveforms."""
from array import array
import math
import random
import sys
import wave

SAMPLE_RATE = 48000
BEAT = 0.5
STYLES = {
    "off": "Keine Musik",
    "cozy": "Cozy · weiche Pixel-Folk-Musik",
    "adventure": "Adventure · treibender Rhythmus",
    "chip": "Chiptune · Retro-Synth",
}


def synthesize(instrument, note, duration, rng):
    frequency = 440.0 * 2 ** ((note - 69) / 12)
    length = max(1, round(duration * SAMPLE_RATE))
    samples = array("f")
    phase_step = math.tau * frequency / SAMPLE_RATE
    previous_noise = 0.0
    for index in range(length):
        t = index / SAMPLE_RATE
        phase = index * phase_step
        if instrument == "kick":
            phase = math.tau * (45 * t + 95 * 0.035 * (1 - math.exp(-t / 0.035)))
            value = math.sin(phase) * math.exp(-t * 15)
        elif instrument in ("snare", "hat"):
            noise = rng.uniform(-1, 1)
            high = (noise - previous_noise) * 0.5
            previous_noise = noise
            if instrument == "snare":
                value = (high * 0.8 + math.sin(math.tau * 180 * t) * 0.2) * math.exp(-t * 22)
            else:
                value = high * math.exp(-t * 45)
        elif instrument == "pad":
            value = (math.sin(phase) + 0.22 * math.sin(phase * 2.003)
                     + 0.13 * math.sin(phase * 0.997)) / 1.35
            value *= min(1.0, t / 0.18)
        elif instrument == "bass":
            value = (math.sin(phase) + 0.2 * math.sin(phase * 3)) / 1.2
            value *= math.exp(-t * 3)
        elif instrument == "chip":
            value = (math.sin(phase) + math.sin(phase * 3) / 3
                     + math.sin(phase * 5) / 5 + math.sin(phase * 7) / 7) / 1.7
            value *= math.exp(-t * 2.4)
        elif instrument == "bright":
            value = (math.sin(phase) + 0.34 * math.sin(phase * 2)
                     + 0.17 * math.sin(phase * 3)) / 1.51
            value *= math.exp(-t * 4.5)
        else:
            # A soft pluck with a quickly decaying overtone, like a small wooden bell.
            value = (math.sin(phase) + 0.32 * math.sin(phase * 2) * math.exp(-t * 7)
                     + 0.12 * math.sin(phase * 4) * math.exp(-t * 13)) / 1.44
            value *= math.exp(-t * 5.2)
        attack = min(1.0, t / (0.004 if instrument in ("kick", "snare", "hat") else 0.012))
        release = min(1.0, (length - index - 1) / (SAMPLE_RATE * 0.045))
        samples.append(value * attack * release)
    return samples


def generate(path, seconds, style, seed, cuts, check_cancel):
    """Write a deterministic stereo WAV. The seed controls harmony and melody."""
    rng = random.Random(seed)
    sound_rng = random.Random(seed ^ 0xD3106)
    count = round(seconds * SAMPLE_RATE)
    left = array("f", [0.0]) * count
    right = array("f", [0.0]) * count
    cache = {}

    def add(instrument, time, note, duration, volume, pan=0.0):
        check_cancel()
        start = round(time * SAMPLE_RATE)
        if start >= count:
            return
        key = (instrument, note, duration)
        if key not in cache:
            cache[key] = synthesize(instrument, note, duration, sound_rng)
        samples = cache[key]
        lvol = volume * math.sqrt((1 - pan) / 2)
        rvol = volume * math.sqrt((1 + pan) / 2)
        for index in range(min(len(samples), count - start)):
            left[start + index] += samples[index] * lvol
            right[start + index] += samples[index] * rvol

    cozy = style == "cozy"
    chip = style == "chip"
    root = rng.choice((60, 62, 64, 65, 67))
    scale = (0, 2, 4, 5, 7, 9, 11) if cozy or chip else (0, 2, 3, 5, 7, 8, 10)
    progression = rng.choice(((0, 4, 5, 3), (0, 3, 5, 4), (0, 5, 3, 4)))
    lead = "pluck" if cozy else "chip" if chip else "bright"
    # Repeat a seed-dependent rhythmic motif, transposed into each chord.
    motif = [rng.choice((0, 2, 4)), rng.choice((2, 4, 7)),
             rng.choice((0, 2)), rng.choice((4, 2, 7))]
    rhythm = (0, 1, 2.5, 3.5) if cozy else (0, 0.5, 1.5, 2, 3, 3.5)

    def pitch(degree, octave=0):
        return root + scale[degree % 7] + 12 * (degree // 7 + octave)

    for bar in range(math.ceil(seconds / (4 * BEAT))):
        start = bar * 4 * BEAT
        chord = progression[bar % len(progression)]
        for position, degree in enumerate((0, 2, 4)):
            add("pad", start, pitch(chord + degree, -1), 2.14,
                0.075 if cozy else 0.055, (-0.55, 0.0, 0.55)[position])
        for beat in ((0, 2) if cozy else (0, 1, 2, 3)):
            add("bass", start + beat * BEAT, pitch(chord + (4 if beat == 3 else 0), -2),
                0.45, 0.22 if cozy else 0.28)
        for index, beat in enumerate(rhythm):
            degree = motif[(index + (bar // 4)) % len(motif)]
            if index == len(rhythm) - 1 and bar % 2:
                degree = rng.choice((0, 2, 4))
            add(lead, start + beat * BEAT, pitch(chord + degree, 1 if chord + degree < 6 else 0),
                0.42 if cozy else 0.24, 0.22, -0.18)
            if cozy:
                add("pluck", start + beat * BEAT + 0.095, pitch(chord + degree - 2),
                    0.36, 0.045, 0.5)
        for beat in range(4):
            time = start + beat * BEAT
            if beat % 2 == 0:
                add("kick", time, 0, 0.24, 0.16 if cozy else 0.25)
            else:
                add("snare", time, 0, 0.16, 0.07 if cozy else 0.15)
            add("hat", time + BEAT * 0.5, 0, 0.085, 0.035 if cozy else 0.075, 0.35)
            if not cozy:
                add("hat", time, 0, 0.07, 0.035, -0.25)

    # A small synthesized accent reinforces the edit without interrupting the music.
    for cut in cuts:
        chord = progression[int(cut / (4 * BEAT)) % len(progression)]
        add("bright", cut, pitch(chord + 4, 1), 0.20, 0.09, 0.2)

    peak = max(max(left), -min(left), max(right), -min(right), 0.001)
    rms = math.sqrt((sum(value * value for value in left) + sum(value * value for value in right)) / (2 * count))
    gain = min(0.83 / peak, 0.17 / max(rms, 0.001))
    with wave.open(str(path), "wb") as file:
        file.setnchannels(2)
        file.setsampwidth(2)
        file.setframerate(SAMPLE_RATE)
        for start in range(0, count, 4096):
            check_cancel()
            pcm = array("h")
            for index in range(start, min(start + 4096, count)):
                fade = min(1.0, index / (SAMPLE_RATE * 0.025), (count - index - 1) / (SAMPLE_RATE * 0.22))
                level = gain * fade * 32767
                pcm.append(round(left[index] * level))
                pcm.append(round(right[index] * level))
            if sys.byteorder == "big":
                pcm.byteswap()
            file.writeframesraw(pcm.tobytes())
