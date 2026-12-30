#!/usr/bin/env python3
"""Generate 100% royalty-free procedural demo assets (AQD6 reef.rle + AQB1 bgm.qoa)
for clean-tree (1C) builds, host unit tests, and DIY hardware bring-up.

Contains ZERO proprietary character sprites or copyrighted music:
  - reef.rle: AQD6 multi-resolution (50/60/70/480x480) procedural coral seabed,
              rising bubble trajectories, 11-track timeline, and cute geometric
              cyber-capsule demo sprites compatible with the C99 vector world engine.
  - bgm.qoa : AQB1 16 kHz mono QOA 4-track soothing ocean-chord ambient synth.
"""
import argparse
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parent))
from encode_bgm_qoa import QOA_TOOL_C, SAMPLE_RATE

PALETTE_16 = [
    0x2AEE, 0x44ED, 0x6773, 0x3ED8, 0x128D, 0x1412, 0x2657, 0xC432,
    0x66FF, 0xFF49, 0xB4E6, 0xFCE8, 0xAB26, 0xFACC, 0xA1A8, 0x4D59,
]

BANKS = [
    (50, 300, 308, 5),
    (60, 366, 376, 6),
    (70, 432, 444, 7),
    (80, 480, 480, 8),
]

TRACK_SPECS = [
    (2143,  0x000000E7),
    (58120, 0x0000330B),
    (56740, 0x77D6F67B),
    (63268, 0xCD182EA7),
    (61750, 0x75A058AD),
    (62615, 0x0BE241C3),
    (60592, 0x7C581733),
    (60687, 0x0B5BCB5F),
    (61954, 0xBE236ED5),
    (235,   0xFEED0001),
    (235,   0xFEED0002),
]

# Guest (visitor) 1-based sprite IDs from reef_clips.h
GUEST_IDS = (
    {2, 3, 4, 5, 6, 7, 8, 23, 24, 25, 26, 27, 28, 53, 54, 55, 65, 66, 68, 145, 146, 149}
    | set(range(29, 36))
    | set(range(41, 48))
    | set(range(101, 107))
    | set(range(111, 125))
    | set(range(151, 157))
    | set(range(159, 162))
    | set(range(228, 254))
    | set(range(269, 281))
    | set(range(301, 311))
    | set(range(334, 343))
    | {422, 423, 424}
)
GUEST_RIGHT_IDS = {26, 27, 28, 53, 54, 55, 159, 160, 161, 422, 423, 424} | set(range(41, 48))
HERO_LEFT_IDS = (
    {10, 11}
    | set(range(12, 23))
    | set(range(169, 186))
    | set(range(330, 334))
    | set(range(346, 389))
    | set(range(405, 422))
)


def lz4_raw_literal_block(raw: bytes) -> bytes:
    """Valid freestanding LZ4 raw block encoder (pure Python, zero third-party deps)."""
    n = len(raw)
    if n < 15:
        return bytes([n << 4]) + raw
    out = bytearray([0xF0])
    rem = n - 15
    while rem >= 255:
        out.append(255)
        rem -= 255
    out.append(rem)
    out.extend(raw)
    return bytes(out)


def encode_rle_grid(pixels, total_px: int) -> bytes:
    """Encode pixel list (-1=transparent, 0=black occlusion, 1..16=palette 0..15) into AQD6 RLE."""
    assert len(pixels) == total_px
    out = bytearray()
    i = 0
    while i < total_px:
        v = pixels[i]
        if v < 0:
            j = i + 1
            while j < total_px and pixels[j] < 0 and (j - i) < 65535:
                j += 1
            skip = j - i
            if skip < 122:
                out.append(skip)
            else:
                out.append(0)
                out.extend(struct.pack("<H", skip))
            i = j
        elif v == 0:
            j = i + 1
            while j < total_px and pixels[j] == 0 and (j - i) < 16:
                j += 1
            run = j - i
            out.append(239 + run)
            i = j
        else:
            pal_idx = v - 1
            j = i + 1
            while j < total_px and pixels[j] == v and (j - i) < 7:
                j += 1
            run = j - i
            out.append(128 + pal_idx * 7 + (run - 1))
            i = j
    return bytes(out)


def build_static_layers(w: int, h: int) -> tuple[bytes, bytes]:
    """Subtle procedural seabed arch & foreground pebbles (leaves >94% transparent for C vector world)."""
    bg = [-1] * (w * h)
    fg = [-1] * (w * h)
    y_sand = int(h * 246 / 308)
    for y in range(y_sand, min(h, y_sand + max(3, h // 90))):
        for x in range(int(w * 0.08), int(w * 0.92)):
            if ((x + y) % 5) != 0:
                bg[y * w + x] = 1  # deep slate-teal sand ridge (palette 0 -> code 1)
    # Two small foreground reef pebbles near bottom corners
    for cx_f, rad_f, col in ((0.18, 0.025, 5), (0.82, 0.022, 6)):
        cx = int(w * cx_f)
        cy = int(h * 254 / 308)
        rx = max(3, int(w * rad_f))
        ry = max(2, rx * 2 // 3)
        for dy in range(-ry, ry + 1):
            for dx in range(-rx, rx + 1):
                if (dx * dx) * (ry * ry) + (dy * dy) * (rx * rx) <= (rx * rx) * (ry * ry):
                    px, py = cx + dx, cy + dy
                    if 0 <= px < w and 0 <= py < h:
                        fg[py * w + px] = col
    return encode_rle_grid(bg, w * h), encode_rle_grid(fg, w * h)


def make_capsule_sprite(w: int, h: int, kind: int) -> bytes:
    """Create a crisp geometric cyber-pet capsule sprite in tight-bbox RLE format.
    kind 0: teal cyber-pod (facing right, open eye)
    kind 1: teal cyber-pod (facing right, happy blink)
    kind 2: golden sponge-cube (facing left, open eyes)
    kind 3: golden sponge-cube (facing left, cheerful smile)
    """
    sx = w / 300.0
    sy = h / 308.0
    if kind in (0, 1):
        bw = max(14, int(round(22 * sx)))
        bh = max(20, int(round(34 * sy)))
        x0 = int(round(150 * sx)) - bw // 2
        y0 = int(round(236 * sy)) - bh
        grid = [-1] * (bw * bh)
        for ry in range(bh):
            ny = (ry - bh * 0.5) / (bh * 0.48)
            for rx in range(bw):
                nx = (rx - bw * 0.5) / (bw * 0.46)
                if nx * nx + ny * ny <= 1.0:
                    col = 3 if nx * nx + ny * ny < 0.72 else 2  # emerald/teal body
                    # Cyclops eye facing right (+x)
                    ex, ey = (rx - bw * 0.62) / (bw * 0.20), (ry - bh * 0.38) / (bh * 0.14)
                    if ex * ex + ey * ey <= 1.0:
                        if kind == 1 and abs(ey) > 0.32:
                            col = 3
                        else:
                            col = 15 if (ex > 0.1 and abs(ey) < 0.55 and kind == 0) else 10
                    grid[ry * bw + rx] = col
    else:
        bw = max(20, int(round(34 * sx)))
        bh = max(24, int(round(40 * sy)))
        x0 = int(round(150 * sx)) - bw // 2
        y0 = int(round(236 * sy)) - bh
        grid = [-1] * (bw * bh)
        for ry in range(bh):
            for rx in range(bw):
                margin = 1 if (ry in (0, bh - 1) and rx in (0, bw - 1)) else 0
                if margin:
                    continue
                if ry >= int(bh * 0.76):
                    col = 11 if ry < int(bh * 0.86) else 13  # neat shirt/pants band
                    if abs(rx - int(bw * 0.38)) <= max(1, bw // 16):
                        col = 14  # red tie accent
                else:
                    col = 10 if ((rx + ry) % 7 != 0) else 12  # warm golden geometric body
                    # Friendly dual eyes facing left (-x)
                    for ecx in (0.30, 0.54):
                        ex = (rx - bw * ecx) / (bw * 0.11)
                        ey = (ry - bh * 0.34) / (bh * 0.11)
                        if ex * ex + ey * ey <= 1.0:
                            col = 9 if (ex < 0.1 and abs(ey) < 0.55 and kind == 2) else 8
                    if kind == 3 and int(bh * 0.54) <= ry <= int(bh * 0.60) and int(bw * 0.26) <= rx <= int(bw * 0.58):
                        col = 14
                grid[ry * bw + rx] = col

    x0 = max(0, min(w - bw, x0))
    y0 = max(0, min(h - bh, y0))
    return struct.pack("<4H", x0, y0, bw, bh) + encode_rle_grid(grid, bw * bh)


def transpose_cmds(cmds: list[tuple[int, int, int, int, int]]) -> bytes:
    """Pack (at, hero, guest, x, gx) tuples into AQD5/AQD6 SoA delta/XOR transposed format."""
    m = len(cmds)
    dthi = bytearray(m)
    dghi = bytearray(m)
    dhhi = bytearray(m)
    dgx = bytearray(m)
    dx = bytearray(m)
    dtlo = bytearray(m)
    dhlo = bytearray(m)
    dglo = bytearray(m)

    pat = ph = pg = px = pgx = 0
    for i, (at, h, g, x, gx) in enumerate(cmds):
        dt = (at - pat) & 0xFFFF
        dh = (h ^ ph) & 0xFFFF
        dg = (g ^ pg) & 0xFFFF
        d_x = (x - px) & 0xFF
        d_gx = (gx - pgx) & 0xFF
        dthi[i] = (dt >> 8) & 0xFF
        dtlo[i] = dt & 0xFF
        dhhi[i] = (dh >> 8) & 0xFF
        dhlo[i] = dh & 0xFF
        dghi[i] = (dg >> 8) & 0xFF
        dglo[i] = dg & 0xFF
        dx[i] = d_x
        dgx[i] = d_gx
        pat, ph, pg, px, pgx = at, h, g, x, gx

    return bytes(dthi + dghi + dhhi + dgx + dx + dtlo + dhlo + dglo)


def build_demo_reef(out_path: Path):
    nb = 1320
    n_sprites = 424
    nf = 2 + 2 * nb + n_sprites  # 3066
    nt = len(TRACK_SPECS)        # 11
    n_uspr = 4
    bub_k = 120
    n_bc = (nb + bub_k - 1) // bub_k
    n_cc = nt  # 1 command chunk per track

    # 1. Build 11 track command chunks
    HERO, LOOK, CHEER, CLAP = 0x1000, 0x2000, 0x4000, 0x8000
    cues = HERO | LOOK | CHEER | CLAP
    track_entries = bytearray()
    cmd_entries = []
    cmd_blobs = []

    for k, (dur, tag) in enumerate(TRACK_SPECS):
        guest_id = 2 if (k % 2 == 1 or k == 10) else 0
        if dur == 235:
            ats = list(range(0, 235, 8))
        else:
            step = max(16, dur // 64)
            ats = list(range(0, dur, step))
        cmds = []
        for idx, at in enumerate(ats):
            hero_id = (1 if (idx % 3) != 2 else 90) | cues
            g_field = guest_id
            hx = 96 + (idx % 5) * 2
            gx = 30
            cmds.append((at, hero_id, g_field, hx, gx))
        raw_soa = transpose_cmds(cmds)
        comp_soa = lz4_raw_literal_block(raw_soa)
        track_entries.extend(struct.pack("<HHIII", k, 1, dur, len(cmds), tag))
        cmd_entries.append((comp_soa, 0, len(cmds), 0))
        cmd_blobs.append(comp_soa)

    # 2. Logical sprite map (424 entries -> 4 unique sprites + mirror/guest flags)
    spr_lmap = bytearray()
    for sid in range(1, n_sprites + 1):
        is_guest = sid in GUEST_IDS
        if is_guest:
            mirror = 1 if sid in GUEST_RIGHT_IDS else 0
            uid = 3 if sid in (8, 55) else 2
            lflags = (2 | mirror)
        else:
            mirror = 1 if sid in HERO_LEFT_IDS else 0
            uid = 1 if (12 <= sid <= 22 or 90 <= sid <= 100) else 0
            lflags = mirror
        spr_lmap.extend(struct.pack("<HBB", uid, lflags, 0))

    # 3. Precomputed rising bubble chunks (11 chunks x 120 frames, 3 gentle bubbles/frame)
    bub_blobs = []
    for bc in range(n_bc):
        m = min(bub_k, nb - bc * bub_k)
        offs = bytearray()
        recs = bytearray()
        cur = 0
        for lf in range(m):
            gf = bc * bub_k + lf
            offs.extend(struct.pack("<H", cur))
            for bi, (bx0, src_id, period) in enumerate(((48, 0, 96), (148, 1, 120), (248, 3, 110))):
                ph = (gf + bi * 31) % period
                u = ph / float(period)
                bx = bx0 + 3.5 * math.sin(u * math.tau * 2.0 + bi)
                by = 236.0 - u * 212.0
                r = 2.2 + 0.6 * (bi % 2)
                recs.extend(struct.pack(
                    "<hhBBBB",
                    int(round(bx * 16)),
                    int(round(by * 16)),
                    int(round(r * 16)),
                    230,
                    src_id,
                    2 if by < 36.0 else 0,
                ))
                cur += 1
        offs.extend(struct.pack("<H", cur))
        raw_bub = bytes(offs + recs)
        bub_blobs.append((lz4_raw_literal_block(raw_bub), len(raw_bub)))

    # 4. Per-bank static layers & 4-slot sprite chunk
    bank_data = []
    for lens, w, h, shift in BANKS:
        sbg, sfg = build_static_layers(w, h)
        s_comp = lz4_raw_literal_block(sbg + sfg)
        sprs = [make_capsule_sprite(w, h, u) for u in range(n_uspr)]
        spr_chunk_raw = struct.pack("<H", n_uspr) + b"".join(struct.pack("<H", len(s)) for s in sprs) + b"".join(sprs)
        spr_chunk_comp = lz4_raw_literal_block(spr_chunk_raw)
        spr_map = b"".join(struct.pack("<HH", 0, u) for u in range(n_uspr))
        bank_data.append((lens, w, h, shift, len(sbg), len(sfg), s_comp, spr_map, spr_chunk_comp, len(spr_chunk_raw)))

    # 5. Layout exact file offsets
    off_tdir = 64
    off_cdir = off_tdir + nt * 16
    off_lmap = off_cdir + n_cc * 12
    off_bdir = off_lmap + n_sprites * 4
    off_bkdir = off_bdir + n_bc * 8
    cursor = off_bkdir + len(BANKS) * 32

    payload = bytearray()

    def alloc(blob: bytes) -> int:
        nonlocal cursor
        off = cursor
        payload.extend(blob)
        cursor += len(blob)
        return off

    cdir_bytes = bytearray()
    for comp_soa, first_at, cnt, has_prev in cmd_entries:
        coff = alloc(comp_soa)
        cdir_bytes.extend(struct.pack("<IHHHH", coff, len(comp_soa), first_at, cnt, has_prev))

    bdir_bytes = bytearray()
    for comp_bub, rlen in bub_blobs:
        coff = alloc(comp_bub)
        bdir_bytes.extend(struct.pack("<IHH", coff, len(comp_bub), rlen))

    bkdir_bytes = bytearray()
    for lens, w, h, shift, sbg_l, sfg_l, s_comp, spr_map, sc_comp, sc_rlen in bank_data:
        off_static = alloc(s_comp)
        off_smap = alloc(spr_map)
        off_sc = alloc(sc_comp)
        sdir = struct.pack("<IHH", off_sc, len(sc_comp), sc_rlen)
        off_sdir = alloc(sdir)
        bkdir_bytes.extend(struct.pack(
            "<8H4I",
            lens, w, h, shift, 1, sbg_l, sfg_l, len(s_comp),
            off_static, off_smap, off_sdir, 0,
        ))

    total_size = cursor
    pal_bytes = b"".join(struct.pack("<H", c) for c in PALETTE_16)
    header = (
        struct.pack("<4s6H", b"AQD6", 300, 308, 24, nt, nf, nb)
        + pal_bytes
        + struct.pack("<4HII", len(BANKS), n_uspr, n_cc, bub_k, 0x4C072920, total_size)
    )
    assert len(header) == 64

    full_blob = bytes(header + track_entries + cdir_bytes + spr_lmap + bdir_bytes + bkdir_bytes + payload)
    assert len(full_blob) == total_size
    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_bytes(full_blob)
    print(f"Generated royalty-free AQD6 demo reef : {out_path} ({len(full_blob):,} B)")


def synthesize_ocean_chord_pcm(chords: list[tuple[float, ...]], duration_sec: float = 3.2) -> bytes:
    """Synthesize a warm, soothing royalty-free ambient marimba/ocean chord progression
    at 16 kHz mono s16le, normalized to ~-16 LUFS (peak ~19,500 / 32,767)."""
    n = int(round(SAMPLE_RATE * duration_sec))
    fade = int(0.05 * SAMPLE_RATE)
    samples = bytearray(n * 2)
    n_steps = len(chords) * 4
    step_len = n / float(n_steps)
    for i in range(n):
        t = i / float(SAMPLE_RATE)
        chord = chords[(int(i / step_len) // 4) % len(chords)]
        note_idx = int(i / step_len) % len(chord)
        local_t = (i % int(step_len)) / float(SAMPLE_RATE)
        # Soft ambient pad + gentle plucked arpeggio harmonic
        pad = sum(math.sin(math.tau * f * t) for f in chord) / len(chord)
        pluck_f = chord[note_idx] * 2.0
        pluck = math.exp(-local_t * 5.5) * (
            0.75 * math.sin(math.tau * pluck_f * t) + 0.25 * math.sin(math.tau * pluck_f * 2.0 * t)
        )
        val = 0.52 * pad + 0.48 * pluck
        env = 1.0
        if i < fade:
            env = i / float(fade)
        elif i > n - fade:
            env = (n - i) / float(fade)
        pcm = int(round(max(-1.0, min(1.0, val * env)) * 19500.0))
        struct.pack_into("<h", samples, i * 2, pcm)
    return bytes(samples)


def build_demo_bgm(out_path: Path):
    progressions = [
        [(261.63, 329.63, 392.00), (293.66, 369.99, 440.00)],  # Track 1: Cmaj -> Dmaj
        [(220.00, 261.63, 329.63), (196.00, 246.94, 392.00)],  # Track 2: Amin -> Gmaj
        [(349.23, 440.00, 523.25), (329.63, 392.00, 493.88)],  # Track 3: Fmaj -> Emin
        [(293.66, 349.23, 440.00), (261.63, 329.63, 493.88)],  # Track 4: Dmin -> Cmaj7
    ]
    with tempfile.TemporaryDirectory() as td:
        td = Path(td)
        c_src = td / "qoa_enc.c"
        c_bin = td / "qoa_enc"
        c_src.write_text(QOA_TOOL_C, encoding="utf-8")
        subprocess.check_call(["gcc", "-O2", "-std=c11", str(c_src), "-lm", "-o", str(c_bin)])

        tracks = []
        for idx, prog in enumerate(progressions):
            pcm_bytes = synthesize_ocean_chord_pcm(prog, duration_sec=3.2 + idx * 0.2)
            n_samples = len(pcm_bytes) // 2
            dur_ms = int(round(n_samples * 1000.0 / SAMPLE_RATE))
            raw_pcm = td / f"t{idx}.pcm"
            qoa_bin = td / f"t{idx}.qoa"
            dec_pcm = td / f"t{idx}_dec.pcm"
            raw_pcm.write_bytes(pcm_bytes)
            subprocess.check_output([str(c_bin), str(raw_pcm), str(qoa_bin), str(dec_pcm)], text=True)
            blob = qoa_bin.read_bytes()
            n_slices = len(blob) // 8
            tracks.append((blob, n_slices, n_samples, dur_ms))

        offset = 16 + len(tracks) * 16
        dir_entries = bytearray()
        payloads = bytearray()
        for blob, n_slices, n_samples, dur_ms in tracks:
            dir_entries += struct.pack("<IIII", offset, n_slices, n_samples, dur_ms)
            payloads += blob
            offset += len(blob)
        header = struct.pack("<4sHHII", b"AQB1", SAMPLE_RATE, len(tracks), offset, 0)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_bytes(header + dir_entries + payloads)
        print(f"Generated royalty-free AQB1 demo BGM  : {out_path} ({offset:,} B, 4 tracks @ 16 kHz QOA)")


def main():
    repo_root = Path(__file__).resolve().parents[1]
    default_dir = repo_root / "firmware/apps/tank/main/duo"
    p = argparse.ArgumentParser(description="生成无版权几何示例动画 reef.rle 与海洋和弦示例配乐 bgm.qoa")
    p.add_argument("--out-dir", type=Path, default=default_dir, help="输出目录（默认写入 firmware/apps/tank/main/duo，已被 .gitignore 忽略）")
    args = p.parse_args()

    build_demo_reef(args.out_dir / "reef.rle")
    build_demo_bgm(args.out_dir / "bgm.qoa")


if __name__ == "__main__":
    main()
