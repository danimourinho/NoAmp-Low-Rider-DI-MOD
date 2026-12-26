"""Tests for the MOD build of NoAmp Low Rider DI (run by mod/tools/check.sh, natively and on the
Duo build under qemu; tools/lv2test.py comes from the MOD plugin playbook).

What they prove:
  1. Same sound as the desktop plugin: if NOAMP_REF points at the desktop project's OfflineRender
     (analysis/offline_render.cpp on the desktop-original branch, real JUCE), the MOD plugin's output must null against it for every
     revision, oversampling factor and a spread of knob settings.
  2. Every revision is alive, finite and bounded at bass/guitar level and at the extremes.
  3. Bypass hands back the input unchanged, and the switch doesn't click.
  4. Switching revision while playing doesn't click (the 30 ms crossfade works).
"""
import os, subprocess, sys, tempfile
import numpy as np

sys.path.insert(0, os.environ.get('PB_TOOLS', 'tools'))
from lv2test import Plugin, check, done, db, rms, max_step  # noqa: E402

SR = 48000
ORDER = ['revision', 'drive', 'presence', 'blend', 'level', 'bass', 'treble', 'mid', 'mid_shift',
         'bass_shift', 'input_trim', 'output_trim', 'oversampling', 'hq', 'lv2_enabled']
DEFAULTS = dict(revision=0, drive=5, presence=5, blend=5, level=5, bass=5, treble=5, mid=5, mid_shift=0,
                bass_shift=0, input_trim=0, output_trim=0, oversampling=1, hq=1, lv2_enabled=1)
p = Plugin(order=ORDER, defaults=DEFAULTS, n_in=1, n_out=1)
REVS = {0: 'V1E', 1: 'V1L', 2: 'V2'}
UNDER_QEMU = 'qemu' in os.environ.get('PB_HOST', '')


def bass_line(seconds=3.0, level=0.1):
    """Bass-ish notes (E1..A2) with harmonics and smooth envelopes, peaking around -20 dBFS."""
    t = np.arange(int(SR * seconds)) / SR
    x = np.zeros_like(t)
    for k, f in enumerate([41.2, 55.0, 73.4, 98.0, 110.0, 82.4]):
        t0 = k * seconds / 6
        env = np.clip((t - t0) / 0.003, 0, 1) * np.exp(-np.clip(t - t0, 0, None) * 2.5) * (t >= t0)
        for h in range(1, 9):
            x += env * np.sin(2 * np.pi * f * h * (t - t0)) / h ** 1.3
    return (x / np.max(np.abs(x)) * level).astype(np.float32)


x = bass_line()

# --- 1. same sound as the desktop plugin --------------------------------------------------------
ref = os.environ.get('NOAMP_REF')
if ref and not UNDER_QEMU:
    from scipy.io import wavfile
    settings = [dict(), dict(drive=9, presence=8, blend=10, level=7, bass=2, treble=8),
                dict(drive=1, presence=2, blend=3, level=4, bass=9, treble=1, mid=8, mid_shift=1, bass_shift=1)]
    worst = -999.0
    with tempfile.TemporaryDirectory() as d:
        fin = os.path.join(d, 'in.wav')
        wavfile.write(fin, SR, x)
        for rev in (0, 1, 2):
            for os_idx in (0, 1, 2):
                for s in settings:
                    c = dict(DEFAULTS); c.update(s); c.update(revision=rev, oversampling=os_idx)
                    fout = os.path.join(d, 'out.wav')
                    args = [ref, fin, fout, '--rev', REVS[rev], '--os', str(1 << os_idx)]
                    for k in ('drive', 'presence', 'blend', 'level', 'bass', 'treble', 'mid'):
                        args += ['--%s' % k, '%.6f' % (c[k] / 10.0)]
                    args += ['--mid-shift', str(c['mid_shift']), '--bass-shift', str(c['bass_shift'])]
                    subprocess.run(args, check=True, stdout=subprocess.DEVNULL)
                    _, r = wavfile.read(fout)
                    y = p.run(x, sr=SR, **{k: c[k] for k in ORDER if k in c})[:, 0]
                    null = db(rms(y - r.astype(np.float64)) / max(rms(r), 1e-12))
                    worst = max(worst, null)
    check('matches the desktop plugin (27 renders, worst null %.1f dB)' % worst, worst < -90)
else:
    print('(skipping the desktop-plugin comparison: set NOAMP_REF to OfflineRender to run it)')

# --- 2. alive, finite, bounded ------------------------------------------------------------------
bypassed = p.run(x, sr=SR, lv2_enabled=0)[:, 0]
for rev in (0, 1, 2):
    y = p.run(x, sr=SR, revision=rev)[:, 0]
    ok = np.all(np.isfinite(y)) and rms(y) > 1e-4
    check('%s at noon: finite and sounding, %.1f dB vs bypass (average level)'
          % (REVS[rev], db(rms(y) / rms(bypassed))), ok)
    worst_peak = 0.0
    finite = True
    for s in (dict(drive=10, presence=10, blend=10, level=10, bass=10, treble=10, mid=10),
              dict(drive=0, presence=0, blend=0, level=0, bass=0, treble=0, mid=0),
              dict(drive=10, blend=10, level=10, input_trim=18)):
        y = p.run(x, sr=SR, revision=rev, **s)[:, 0]
        finite &= bool(np.all(np.isfinite(y)))
        worst_peak = max(worst_peak, float(np.max(np.abs(y))))
    check('%s at the extremes: finite, peak %.1f dBFS' % (REVS[rev], db(worst_peak)), finite and worst_peak < 100)

# --- 3. bypass ----------------------------------------------------------------------------------
check('bypass returns the input unchanged', np.max(np.abs(bypassed - x)) < 1e-6)
n = len(x)
ev = [(n // 3, 'lv2_enabled', 0), (2 * n // 3, 'lv2_enabled', 1)]
y = p.run(x, sr=SR, revision=2, drive=8, blend=10, events=ev)[:, 0]
steps = np.abs(np.diff(y))
base = np.percentile(steps, 99.9)
around = np.concatenate([steps[n // 3 - 512:n // 3 + 512], steps[2 * n // 3 - 512:2 * n // 3 + 512]])
check('bypass switch is smooth (largest step %.3g vs signal %.3g)' % (around.max(), base), around.max() < 2.0 * base)

# --- 4. revision switch while playing ------------------------------------------------------------
ev = [(n // 4, 'revision', 1), (n // 2, 'revision', 2), (3 * n // 4, 'revision', 0)]
y = p.run(x, sr=SR, blend=10, drive=6, events=ev)[:, 0]
steps = np.abs(np.diff(y))
base = np.percentile(steps, 99.9)
around = np.concatenate([steps[k - 512:k + 2048] for k in (n // 4, n // 2, 3 * n // 4)])
check('revision switch is smooth (largest step %.3g vs signal %.3g)' % (around.max(), base),
      np.all(np.isfinite(y)) and around.max() < 2.0 * base)

done()
