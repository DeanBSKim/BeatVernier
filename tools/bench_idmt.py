#!/usr/bin/env python3
"""Reproducible IDMT-SMT-Bass-Single-Track benchmark harness for BeatVernier.

External dataset only (CC BY-NC-ND 4.0, Zenodo record 7544099).
Do NOT copy or commit any IDMT audio or XML annotation files into this repository.

Usage:
  python3 tools/bench_idmt.py <idmt_root_dir> [--di-check <path>] [--gate -36] [--window -50,100]
"""

import argparse
from collections import defaultdict
import glob
import os
import statistics
import struct
import subprocess
import sys
import tempfile
import wave
import xml.etree.ElementTree as ET


def parse_args():
    p = argparse.ArgumentParser(description="Benchmark BeatVernier OnsetDetector on IDMT-SMT-Bass-Single-Track.")
    p.add_argument("idmt_dir", help="Root directory containing audio/*.wav and annotation/*.xml")
    p.add_argument("--di-check", default=None, help="Path to compiled tools/di_check binary")
    p.add_argument("--gate", type=int, default=-36, help="Detector gate in dBFS (default: -36)")
    p.add_argument("--window", default="-50,100", help="Matching window in ms, e.g. -50,100 (default: -50,100)")
    return p.parse_args()


def parse_window(spec):
    if "," not in spec:
        w = float(spec)
        return -w, w
    a, b = spec.split(",", 1)
    return float(a), float(b)


def parse_xml(path):
    root = ET.parse(path).getroot()
    events = []
    for e in root.findall(".//event"):
        onset_ms = float(e.findtext("onsetSec")) * 1000.0
        offset_ms = float(e.findtext("offsetSec")) * 1000.0
        expr = e.findtext("expressionStyle") or "UNK"
        exc = e.findtext("excitationStyle") or "UNK"
        events.append((onset_ms, offset_ms, expr, exc))
    events.sort(key=lambda x: x[0])
    return events


def load_pcm16_wav(path):
    with wave.open(path, "rb") as w:
        if w.getnchannels() != 1 or w.getsampwidth() != 2:
            raise ValueError(f"Expected mono 16-bit PCM WAV: {path}")
        hz = w.getframerate()
        params = w.getparams()
        raw = w.readframes(w.getnframes())
    vals = [v / 32768.0 for v in struct.unpack(f"<{len(raw) // 2}h", raw)]
    return hz, params, vals


def write_normalized_wav(out_path, params, vals, target_db):
    pk = max((abs(v) for v in vals), default=0.0)
    gain = (10.0 ** (target_db / 20.0)) / max(pk, 1e-9)
    scaled = [max(-32768, min(32767, int(round(max(-1.0, min(1.0, v * gain)) * 32767.0)))) for v in vals]
    with wave.open(out_path, "wb") as w:
        w.setparams(params)
        w.writeframes(struct.pack(f"<{len(scaled)}h", *scaled))


def compute_physical_t15(hz, vals, events):
    """Estimate acoustic rise onset (15% of note peak) for isolated notes (>=30 ms gap)."""
    n = len(vals)
    result = []
    for idx, (on_ms, off_ms, _, _) in enumerate(events):
        prev_off = events[idx - 1][1] if idx > 0 else -1e9
        if on_ms - prev_off < 30.0:
            result.append(None)
            continue
        i0 = max(0, int((on_ms - 10.0) * hz / 1000.0))
        i1 = min(n, int(min(off_ms, on_ms + 100.0) * hz / 1000.0))
        if i1 <= i0 + 10:
            result.append(None)
            continue
        pk = max(abs(vals[k]) for k in range(i0, i1))
        if pk < 0.01:
            result.append(None)
            continue
        thr = 0.15 * pk
        t15 = None
        for k in range(i0, i1):
            if abs(vals[k]) >= thr:
                t15 = k * 1000.0 / hz
                break
        result.append(t15)
    return result


def run_di_check(di_check, wav_path, gate):
    proc = subprocess.run(
        [di_check, wav_path, "1", "--gate", str(gate)],
        capture_output=True,
        text=True,
        check=True,
    )
    dets = []
    for line in proc.stdout.splitlines():
        if not line or line.startswith("sample,"):
            continue
        _, t_ms = line.split(",", 1)
        dets.append(float(t_ms))
    return dets


def main():
    args = parse_args()
    win_lo, win_hi = parse_window(args.window)
    xml_files = sorted(glob.glob(os.path.join(args.idmt_dir, "annotation", "*.xml")))
    if not xml_files:
        print(f"No annotation/*.xml files found under {args.idmt_dir}", file=sys.stderr)
        return 2

    repo_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    with tempfile.TemporaryDirectory(prefix="bv_idmt_") as tmp:
        di_check = args.di_check
        if di_check is None:
            di_check = os.path.join(tmp, "di_check")
            cmd = [
                "c++", "-O2", "-std=c++20", f"-I{repo_root}",
                os.path.join(repo_root, "tools", "di_check.cpp"),
                "-o", di_check,
            ]
            subprocess.check_call(cmd)

        tracks = []
        for xml_path in xml_files:
            tid = os.path.splitext(os.path.basename(xml_path))[0]
            wav_path = os.path.join(args.idmt_dir, "audio", f"{tid}.wav")
            if not os.path.exists(wav_path):
                print(f"Missing audio file: {wav_path}", file=sys.stderr)
                return 2
            events = parse_xml(xml_path)
            hz, params, vals = load_pcm16_wav(wav_path)
            phys_t15 = compute_physical_t15(hz, vals, events)
            paths = {"RAW": wav_path}
            for target_db, label in [(-12.0, "-12 dBFS"), (-6.0, "-6 dBFS")]:
                out_wav = os.path.join(tmp, f"{tid}_{int(abs(target_db))}db.wav")
                write_normalized_wav(out_wav, params, vals, target_db)
                paths[label] = out_wav
            tracks.append((tid, events, phys_t15, paths))

        total_notes = sum(len(t[1]) for t in tracks)
        print("IDMT-SMT-Bass-Single-Track Benchmark (external dataset, CC BY-NC-ND 4.0, Zenodo 7544099)")
        print(f"Tracks: {len(tracks)} | Notes: {total_notes} | Gate: {args.gate} dB | Window: [{win_lo:+.0f}, {win_hi:+.0f}] ms")
        print()
        print(f"{'Level':<10} | {'TP/Total':<9} | {'Miss':>4} | {'FP':>4} | {'Rec%':>6} | {'Prec%':>6} | {'F1%':>6} | {'XML Med':>8} | {'Phys t15 Med':>12}")
        print("-" * 89)

        style_reports = {}
        for level in ["RAW", "-12 dBFS", "-6 dBFS"]:
            tot_gt = tot_tp = tot_fp = 0
            xml_errs = []
            phys_errs = []
            exc_tot, exc_tp = defaultdict(int), defaultdict(int)
            exp_tot, exp_tp = defaultdict(int), defaultdict(int)

            for tid, events, phys_t15, paths in tracks:
                dets = run_di_check(di_check, paths[level], args.gate)
                used = set()
                for e_idx, (on_ms, _, expr, exc) in enumerate(events):
                    exc_tot[exc] += 1
                    exp_tot[expr] += 1
                    best = None
                    for i, d in enumerate(dets):
                        if i in used:
                            continue
                        diff = d - on_ms
                        if win_lo <= diff <= win_hi:
                            if best is None or abs(diff) < abs(best[1]):
                                best = (i, diff, d)
                    if best is not None:
                        used.add(best[0])
                        tot_tp += 1
                        exc_tp[exc] += 1
                        exp_tp[expr] += 1
                        xml_errs.append(best[1])
                        if phys_t15[e_idx] is not None:
                            phys_errs.append(best[2] - phys_t15[e_idx])
                tot_gt += len(events)
                tot_fp += len(dets) - len(used)

            miss = tot_gt - tot_tp
            rec = 100.0 * tot_tp / tot_gt if tot_gt else 0.0
            prec = 100.0 * tot_tp / (tot_tp + tot_fp) if (tot_tp + tot_fp) else 0.0
            f1 = 200.0 * tot_tp / (2 * tot_tp + miss + tot_fp) if (2 * tot_tp + miss + tot_fp) else 0.0
            xml_med = statistics.median(xml_errs) if xml_errs else 0.0
            phys_med = statistics.median(phys_errs) if phys_errs else 0.0
            print(f"{level:<10} | {tot_tp:3d}/{tot_gt:<5d} | {miss:4d} | {tot_fp:4d} | {rec:5.1f}% | {prec:5.1f}% | {f1:5.2f}% | {xml_med:+6.2f}ms | {phys_med:+10.2f}ms")
            if level in ("RAW", "-6 dBFS"):
                style_reports[level] = (exc_tp, exc_tot, exp_tp, exp_tot)

        for level in ["RAW", "-6 dBFS"]:
            exc_tp, exc_tot, exp_tp, exp_tot = style_reports[level]
            print()
            print(f"[{level}] By excitationStyle: " + "  ".join(
                f"{k} {exc_tp[k]}/{exc_tot[k]} ({100.0 * exc_tp[k] / exc_tot[k]:.1f}%)"
                for k in sorted(exc_tot)
            ))
            print(f"[{level}] By expressionStyle: " + "  ".join(
                f"{k} {exp_tp[k]}/{exp_tot[k]} ({100.0 * exp_tp[k] / exp_tot[k]:.1f}%)"
                for k in sorted(exp_tot)
            ))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
