"""Prepare recorded CC0 demo sounds; development-only numpy + soundfile required.

Usage: python prepare-demo-audio.py <source-folder>
The source folder contains the public downloads listed in assets/audio-natural/README.md,
with Fantozzi's archive extracted under fantozzi/ and TinyWorlds' under tinyworlds/.
The engine consumes only the resulting PCM16 WAVs, with no Python dependency.
"""
from pathlib import Path
import hashlib
import json
import sys

import numpy as np
import soundfile as sf

root = Path(__file__).resolve().parent.parent
sources = Path(sys.argv[1]).resolve()
target = root / 'assets/audio-natural/Sounds'
target.mkdir(parents=True, exist_ok=True)
manifest = {}


def read(path, start=0, seconds=None):
    path = sources / path
    with sf.SoundFile(path) as file:
        rate = file.samplerate
        file.seek(round(start * rate))
        data = file.read(-1 if seconds is None else round(seconds * rate), always_2d=True)
    manifest.setdefault('sources', {})[path.relative_to(sources).as_posix()] = hashlib.sha256(path.read_bytes()).hexdigest()
    return data, rate


def save(name, data, rate, rms=.075, peak=.55):
    data = data - np.mean(data, axis=0)
    level = float(np.sqrt(np.mean(data * data)))
    gain = min(rms / max(level, 1e-9), peak / max(float(np.max(np.abs(data))), 1e-9))
    data *= gain
    file = target / (name + '.wav')
    sf.write(file, data, rate, subtype='PCM_16')
    manifest.setdefault('outputs', {})[file.name] = dict(
        sha256=hashlib.sha256(file.read_bytes()).hexdigest(), seconds=len(data) / rate,
        sample_rate=rate, channels=data.shape[1], rms=float(np.sqrt(np.mean(data * data))),
        peak=float(np.max(np.abs(data))), gain=gain)


def one_shot(name, path, limit, rms=.075, peak=.55, playback=1):
    data, rate = read(path)
    data = np.mean(data, axis=1, keepdims=True)
    # Remove recorded lead-in so the transient follows the animation contact.
    envelope = np.abs(data[:, 0])
    active = np.flatnonzero(envelope > envelope.max() * .045)
    begin = max(0, int(active[0]) - round(rate * .003))
    end = min(len(data), int(active[-1]) + round(rate * .04), begin + round(limit * rate))
    data = data[begin:end].copy()
    fade_in, fade_out = min(round(rate * .002), len(data)), min(round(rate * .035), len(data))
    data[:fade_in] *= np.linspace(0, 1, fade_in)[:, None]
    data[-fade_out:] *= np.linspace(1, 0, fade_out)[:, None]
    save(name, data, round(rate * playback), rms, peak)
    manifest['outputs'][name + '.wav']['source'] = path
    manifest['outputs'][name + '.wav']['trim_start_seconds'] = begin / rate


def ambience(name, path, start):
    data, rate = read(path, start, 30)
    overlap = round(1.5 * rate)
    if len(data) != rate * 30:
        raise ValueError('Ambient source shorter than the selected excerpt')
    t = np.linspace(0, 1, overlap)[:, None]
    seam = data[-overlap:] * np.cos(t * np.pi / 2) + data[:overlap] * np.sin(t * np.pi / 2)
    # Last sample of the crossfade continues directly into the beginning.
    data = np.concatenate((data[overlap:-overlap], seam))
    save(name, data, rate, rms=.055, peak=.45)
    manifest['outputs'][name + '.wav'].update(source=path, excerpt_start=start, crossfade=1.5)


steps = 'fantozzi/Fantozzi-footsteps/flac/'
one_shot('Grama', steps + 'Fantozzi-SandL2.flac', .34)
one_shot('Pedra', steps + 'Fantozzi-StoneL2.flac', .28)
one_shot('Madeira', 'tinyworlds/wood02.ogg', .28)
one_shot('Salto', steps + 'Fantozzi-SandR1.flac', .23, rms=.045, peak=.4)
one_shot('Pouso', steps + 'Fantozzi-StoneR3.flac', .4, rms=.09, peak=.6, playback=.85)
one_shot('PassoAgua', 'splash1_0.wav', .38, rms=.065, peak=.5)
one_shot('EntradaAgua', 'splash2_0.wav', .9, rms=.08, peak=.55)
one_shot('Natacao', 'splash1_0.wav', .6, rms=.055, peak=.45, playback=.9)
ambience('Passaros', 'park_birds.wav', 45)
ambience('Agua', 'park_river.wav', 60)
(target.parent / 'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
print(json.dumps(manifest['outputs'], indent=2))
