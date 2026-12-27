#!/usr/bin/env python3
"""GANUPI: frame generation against the game's own frames (DM_FG_CHECK, vka_framegen.c).

fg_check.py <folder> [--sheet out.jpg]: the folder holds a check's pictures pulled from the DM_CTL folder: for each chain frame <count>
lsfg-<count>-truth.png (the game frame the chain did not get), lsfg-<count>-gen0.png (the chain's picture of it; gen1 and gen2: the same with other settings) and lsfg-<count>-in.png (the game frame after it;
the one before it is the frame of <count - 1>). Per frame and in all, over the pixels that move (the two game frames differ by 16 of 255 or more in luma):
  error   the mean difference in luma between the generated frame and the frame left out
  broken  the share of those pixels that differ by 32 or more
for each generated picture, and the same two numbers for the two things a generator can always do instead: show the frame before as it is (nearest), or the mean of both (mix).
A generated frame is worth showing where it beats both. Needs ffmpeg on the PATH; no Python packages. --sheet writes, for the worst frame, the frame left out
beside the generated ones."""
import re
import subprocess
import sys
from pathlib import Path

MOVE, BROKEN = 16, 32


def size(p):
    o = subprocess.run(['ffprobe', '-v', 'error', '-select_streams', 'v:0', '-show_entries', 'stream=width,height', '-of', 'csv=p=0', str(p)], capture_output=True, text=True).stdout
    w, h = o.strip().split(',')[:2]
    return int(w), int(h)


def grey_diffs(truth, pics, a, b, w, h):
    """|pic - truth| for every pic, then |a - truth|, |mix - truth| and |a - b|, as planes of w*h bytes (luma), everything at the generated frame's size"""
    sc = f'scale={w}:{h}:flags=bilinear,format=gray'
    n = len(pics)
    fc = f'[0:v]{sc},split={n + 2}' + ''.join(f'[t{i}]' for i in range(n + 2)) + f';[1:v]{sc},split=3[a0][a1][a2];[2:v]{sc},split=2[b0][b1];'
    fc += ''.join(f'[{3 + i}:v]{sc}[g{i}];[g{i}][t{i}]blend=all_mode=difference[d{i}];' for i in range(n))
    fc += f'[a0][t{n}]blend=all_mode=difference[da];[a1][b0]blend=all_mode=average[m];[m][t{n + 1}]blend=all_mode=difference[dm];[a2][b1]blend=all_mode=difference[mv];'
    fc += ''.join(f'[d{i}]' for i in range(n)) + f'[da][dm][mv]vstack=inputs={n + 3}[o]'
    cmd = ['ffmpeg', '-v', 'error', '-i', str(truth), '-i', str(a), '-i', str(b)]
    for g in pics:
        cmd += ['-i', str(g)]
    r = subprocess.run(cmd + ['-filter_complex', fc, '-map', '[o]', '-frames:v', '1', '-f', 'rawvideo', '-pix_fmt', 'gray', '-'], capture_output=True)
    k = w * h
    if r.returncode or len(r.stdout) != (n + 3) * k:
        raise SystemExit(f'ffmpeg failed on {pics[0]}: {r.stderr.decode()[:300]}')
    return [r.stdout[i * k:(i + 1) * k] for i in range(n + 3)]


def measure(planes):
    """(moving pixels, then for every plane but the last: the sum of the differences and the count of broken pixels there)"""
    mv = planes[-1]
    idx = [i for i, v in enumerate(mv) if v >= MOVE]
    s, k = [], []
    for pl in planes[:-1]:
        vals = [pl[i] for i in idx]
        s.append(sum(vals))
        k.append(sum(1 for v in vals if v >= BROKEN))
    return len(idx), s, k


def main(argv):
    if len(argv) < 2:
        raise SystemExit(__doc__)
    d = Path(argv[1])
    sheet = argv[argv.index('--sheet') + 1] if '--sheet' in argv else None
    counts = sorted(int(m.group(1)) for p in d.glob('lsfg-*-truth.png') if (m := re.match(r'lsfg-(\d+)-truth\.png', p.name)))
    tot_n, tot_s, tot_k, worst, names = 0, None, None, (-1.0, None), None
    for c in counts:
        pics = [p for g in range(3) if (p := d / f'lsfg-{c}-gen{g}.png').exists()]
        f = {'truth': d / f'lsfg-{c}-truth.png', 'in0': d / f'lsfg-{c - 1}-in.png', 'in1': d / f'lsfg-{c}-in.png'}
        if not pics or not all(p.exists() for p in f.values()):
            continue
        if names is None:
            names = [f'gen{g}' for g in range(len(pics))] + ['nearest', 'mix']
            tot_s, tot_k = [0] * len(names), [0] * len(names)
            print('frame    moving   error ' + '/'.join(names) + '      broken % ' + '/'.join(names))
        if len(pics) + 2 != len(names):
            continue
        w, h = size(pics[0])
        n, s, k = measure(grey_diffs(f['truth'], pics, f['in0'], f['in1'], w, h))
        if not n:
            continue
        print(f'{c:6d} {100.0 * n / (w * h):6.1f} %   ' + ' '.join(f'{x / n:5.1f}' for x in s) + '        ' + ' '.join(f'{100.0 * x / n:5.1f}' for x in k))
        tot_n += n
        for i in range(len(names)):
            tot_s[i] += s[i]
            tot_k[i] += k[i]
        if k[0] > worst[0]:
            worst = (k[0], f, pics)
    if not tot_n:
        raise SystemExit('no frame with moving pixels and all its pictures')
    print('   all            ' + ' '.join(f'{x / tot_n:5.1f}' for x in tot_s) + '        ' + ' '.join(f'{100.0 * x / tot_n:5.1f}' for x in tot_k))
    if sheet and worst[1]:
        f, pics = worst[1], worst[2]
        w, h = size(pics[0])
        cmd = ['ffmpeg', '-v', 'error', '-y', '-i', str(f['truth'])]
        for g in pics:
            cmd += ['-i', str(g)]
        subprocess.run(cmd + ['-filter_complex', f'[0:v]scale={w}:{h}[t];[t]' + ''.join(f'[{i + 1}:v]' for i in range(len(pics))) + f'hstack=inputs={len(pics) + 1}',
                              '-frames:v', '1', sheet], check=True)
        print(f'worst frame: {pics[0].name} (left: the frame left out, then the generated ones) -> {sheet}')


if __name__ == '__main__':
    main(sys.argv)
