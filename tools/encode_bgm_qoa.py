#!/usr/bin/env python3
"""Encode local BGM audio/video tracks into compact AQB1 QOA (16 kHz mono, 3.2 bits/sample)
for ESP32-S3 Flash XIP streaming alongside 24 FPS AQD6 animation.

Usage:
    python3 tools/encode_bgm_qoa.py bgm/ firmware/apps/tank/main/duo/bgm.qoa
"""
import math
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

SAMPLE_RATE = 16000
MAX_TRACKS = 16
MAX_PAYLOAD = 0xBF0000 - 3 * 4096  # Shared pool before reserving the animation
TARGET_LUFS = -16.0
TARGET_TP = -1.5

# Fast C99 QOA encoder + reference decoder for exact SNR verification
QOA_TOOL_C = r"""
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static const int qoa_dequant_tab[16][8] = {
    {   1,    -1,    3,    -3,    5,    -5,     7,     -7},
    {   5,    -5,   18,   -18,   32,   -32,    49,    -49},
    {  16,   -16,   53,   -53,   95,   -95,   147,   -147},
    {  34,   -34,  113,  -113,  203,  -203,   315,   -315},
    {  63,   -63,  210,  -210,  378,  -378,   588,   -588},
    { 104,  -104,  345,  -345,  621,  -621,   966,   -966},
    { 158,  -158,  528,  -528,  950,  -950,  1477,  -1477},
    { 228,  -228,  760,  -760, 1368, -1368,  2128,  -2128},
    { 316,  -316, 1053, -1053, 1895, -1895,  2947,  -2947},
    { 422,  -422, 1405, -1405, 2529, -2529,  3934,  -3934},
    { 548,  -548, 1828, -1828, 3290, -3290,  5117,  -5117},
    { 696,  -696, 2320, -2320, 4176, -4176,  6496,  -6496},
    { 868,  -868, 2893, -2893, 5207, -5207,  8099,  -8099},
    {1064, -1064, 3548, -3548, 6386, -6386,  9933,  -9933},
    {1286, -1286, 4288, -4288, 7718, -7718, 12005, -12005},
    {1536, -1536, 5120, -5120, 9216, -9216, 14336, -14336},
};

typedef struct {
    int32_t history[4];
    int32_t weights[4];
} QoaLms;

static inline int32_t qoa_clamp(int32_t v, int32_t lo, int32_t hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

static inline int32_t lms_predict(const QoaLms *lms) {
    int32_t p = 0;
    for (int i = 0; i < 4; i++) p += lms->weights[i] * lms->history[i];
    return p >> 13;
}

static inline void lms_update(QoaLms *lms, int32_t sample, int32_t residual) {
    int32_t delta = residual >> 4;
    for (int i = 0; i < 4; i++) {
        lms->weights[i] += lms->history[i] < 0 ? -delta : delta;
    }
    lms->history[0] = lms->history[1];
    lms->history[1] = lms->history[2];
    lms->history[2] = lms->history[3];
    lms->history[3] = sample;
}

int main(int argc, char **argv) {
    if (argc != 4) return 2;
    FILE *fin = fopen(argv[1], "rb");
    if (!fin) return 3;
    fseek(fin, 0, SEEK_END);
    long bytes = ftell(fin);
    rewind(fin);
    size_t n_samples = (size_t)(bytes / 2);
    int16_t *pcm = malloc(n_samples * 2);
    if (!pcm || fread(pcm, 2, n_samples, fin) != n_samples) return 4;
    fclose(fin);

    size_t n_slices = (n_samples + 19) / 20;
    uint64_t *slices = malloc(n_slices * 8);
    int16_t *decoded = malloc(n_samples * 2);
    if (!slices || !decoded) return 5;

    QoaLms lms = {{0, 0, 0, 0}, {0, 0, -8192, 16384}};
    int prev_sf = 0;
    double sig_pow = 0.0, err_pow = 0.0;

    for (size_t s = 0; s < n_slices; s++) {
        size_t base = s * 20;
        size_t len = (base + 20 <= n_samples) ? 20 : (n_samples - base);
        uint64_t best_err = UINT64_MAX;
        uint64_t best_slice = 0;
        QoaLms best_lms = lms;
        int best_sf = 0;
        int16_t best_rec[20];

        for (int sfi = 0; sfi < 16; sfi++) {
            int sf = (sfi + prev_sf) & 15;
            QoaLms cur = lms;
            uint64_t slice = (uint64_t)sf;
            uint64_t current_rank = 0;
            int16_t rec[20];

            for (size_t i = 0; i < len; i++) {
                int32_t sample = pcm[base + i];
                int32_t predicted = lms_predict(&cur);
                int32_t quantized = 0, dequantized = 0, reconstructed = predicted;
                int32_t best_d = 0x7fffffff;
                for (int q = 0; q < 8; q++) {
                    int32_t dq = qoa_dequant_tab[sf][q];
                    int32_t rec_s = qoa_clamp(predicted + dq, -32768, 32767);
                    int32_t d = sample - rec_s;
                    if (d < 0) d = -d;
                    if (d < best_d) {
                        best_d = d;
                        quantized = q;
                        dequantized = dq;
                        reconstructed = rec_s;
                    }
                }

                int64_t wp = ((int64_t)cur.weights[0]*cur.weights[0] +
                              (int64_t)cur.weights[1]*cur.weights[1] +
                              (int64_t)cur.weights[2]*cur.weights[2] +
                              (int64_t)cur.weights[3]*cur.weights[3]) >> 18;
                uint64_t weights_penalty = wp > 0x3ff ? (uint64_t)(wp - 0x3ff) : 0;
                int64_t err = (int64_t)sample - (int64_t)reconstructed;
                current_rank += (uint64_t)(err * err) + weights_penalty * weights_penalty;
                if (current_rank >= best_err) break;

                lms_update(&cur, reconstructed, dequantized);
                slice |= ((uint64_t)quantized << (4 + i * 3));
                rec[i] = (int16_t)reconstructed;
            }
            if (current_rank < best_err) {
                best_err = current_rank;
                best_slice = slice;
                best_lms = cur;
                best_sf = sf;
                memcpy(best_rec, rec, len * 2);
            }
        }
        prev_sf = best_sf;
        lms = best_lms;
        slices[s] = best_slice;
        for (size_t i = 0; i < len; i++) {
            decoded[base + i] = best_rec[i];
            double orig = pcm[base + i];
            double diff = orig - best_rec[i];
            sig_pow += orig * orig;
            err_pow += diff * diff;
        }
    }

    FILE *fout = fopen(argv[2], "wb");
    if (!fout || fwrite(slices, 8, n_slices, fout) != n_slices) return 6;
    fclose(fout);

    FILE *fdec = fopen(argv[3], "wb");
    if (!fdec || fwrite(decoded, 2, n_samples, fdec) != n_samples) return 7;
    fclose(fdec);

    double snr = 10.0 * log10((sig_pow + 1.0) / (err_pow + 1.0));
    printf("samples=%zu slices=%zu bytes=%zu snr=%.2f\n", n_samples, n_slices, n_slices * 8, snr);
    free(decoded); free(slices); free(pcm);
    return 0;
}
"""


def extract_normalized_pcm(src: Path, out_pcm: Path):
    """Extract 16 kHz mono s16le PCM with 2-pass EBU R128 loudness normalization
    and gentle 110 Hz highpass tailored for the 8-ohm miniature desktop speaker."""
    # Pass 1: measure loudness
    af_meas = "highpass=f=110,loudnorm=I=-16:TP=-1.5:LRA=11:print_format=json"
    p1 = subprocess.run(
        ["ffmpeg", "-hide_banner", "-i", str(src), "-vn", "-ac", "1", "-ar", str(SAMPLE_RATE),
         "-af", af_meas, "-f", "null", "-"],
        capture_output=True, text=True, check=True,
    )
    js_s = p1.stderr.rfind("{")
    js_e = p1.stderr.rfind("}") + 1
    import json
    m = json.loads(p1.stderr[js_s:js_e])
    # Pass 2: normalize with the measured loudness values.
    af_norm = (
        f"highpass=f=110,"
        f"loudnorm=I={TARGET_LUFS}:TP={TARGET_TP}:LRA=11:linear=true"
        f":measured_I={m['input_i']}:measured_TP={m['input_tp']}"
        f":measured_LRA={m['input_lra']}:measured_thresh={m['input_thresh']}"
        f":offset={m['target_offset']}"
    )
    subprocess.run(
        ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y", "-i", str(src),
         "-vn", "-ac", "1", "-ar", str(SAMPLE_RATE), "-af", af_norm,
         "-f", "s16le", "-acodec", "pcm_s16le", str(out_pcm)],
        check=True,
    )


def main():
    import numpy as np
    if len(sys.argv) != 3:
        print("Usage: encode_bgm_qoa.py <input_dir> <output_bgm_qoa>", file=sys.stderr)
        sys.exit(2)
    in_dir = Path(sys.argv[1])
    out_path = Path(sys.argv[2])
    inputs = sorted(
        p for p in in_dir.iterdir()
        if p.is_file() and p.suffix.lower() in (".mp4", ".mp3", ".wav", ".m4a", ".ogg", ".flac")
    )
    if not 1 <= len(inputs) <= MAX_TRACKS:
        sys.exit(f"需提供 1–{MAX_TRACKS} 首曲目，当前找到 {len(inputs)} 首。")

    with tempfile.TemporaryDirectory() as td:
        td = Path(td)
        c_src = td / "qoa_enc.c"
        c_bin = td / "qoa_enc"
        c_src.write_text(QOA_TOOL_C, encoding="utf-8")
        subprocess.check_call(["gcc", "-O3", "-std=c11", "-Wall", "-Wextra", str(c_src), "-lm", "-o", str(c_bin)])

        tracks = []
        size = 16 + len(inputs) * 16
        for idx, src in enumerate(inputs):
            raw_pcm = td / f"t{idx}.pcm"
            qoa_bin = td / f"t{idx}.qoa"
            dec_pcm = td / f"t{idx}_dec.pcm"
            extract_normalized_pcm(src, raw_pcm)
            pcm_arr = np.fromfile(raw_pcm, dtype=np.int16)
            n_samples = int(len(pcm_arr))
            size += ((n_samples + 19) // 20) * 8
            if not n_samples:
                sys.exit(f"未解码到音频采样：{src.name}")
            if size > MAX_PAYLOAD:
                sys.exit(f"歌单超过共享资源区总上限 {MAX_PAYLOAD:,} 字节，请缩短曲目或减少数量。")
            dur_ms = int(round(n_samples * 1000.0 / SAMPLE_RATE))
            # Run C QOA encoder
            info = subprocess.check_output([str(c_bin), str(raw_pcm), str(qoa_bin), str(dec_pcm)], text=True).strip()
            blob = qoa_bin.read_bytes()
            n_slices = len(blob) // 8
            assert n_slices * 8 == len(blob)
            dec_arr = np.fromfile(dec_pcm, dtype=np.int16)
            peak = int(np.max(np.abs(dec_arr.astype(np.int32))))
            rms_db = 20.0 * math.log10(max(1.0, float(np.sqrt(np.mean(dec_arr.astype(np.float64) ** 2)))) / 32768.0)
            print(f"Track {idx+1}: {src.name} | {dur_ms/1000:.2f}s | {info} | rms={rms_db:.1f}dBFS peak={peak}/32767")
            tracks.append((blob, n_slices, n_samples, dur_ms))

        # Assemble AQB1 container: 16B header + N*16B directory + payloads
        header_size = 16 + len(tracks) * 16
        offset = header_size
        dir_entries = bytearray()
        payloads = bytearray()
        for blob, n_slices, n_samples, dur_ms in tracks:
            dir_entries += struct.pack("<IIII", offset, n_slices, n_samples, dur_ms)
            payloads += blob
            offset += len(blob)
        total_bytes = offset
        header = struct.pack("<4sHHII", b"AQB1", SAMPLE_RATE, len(tracks), total_bytes, 0)
        out_path.parent.mkdir(parents=True, exist_ok=True)
        out_path.write_bytes(header + dir_entries + payloads)
        print(f"\nWrote {out_path} ({total_bytes:,} B = {total_bytes/1048576:.2f} MiB, {len(tracks)} tracks @ {SAMPLE_RATE} Hz QOA)")


if __name__ == "__main__":
    main()
