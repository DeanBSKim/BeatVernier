#!/usr/bin/env python3
"""Reproducible Guitar-TECHS electric guitar benchmark harness for BeatVernier.

External dataset only (CC BY 4.0, Zenodo record 14963133, Pedroza et al., ICASSP 2025).
Do NOT copy or commit any Guitar-TECHS audio, video, or MIDI files into this repository.

Usage:
  python3 tools/bench_guitar_techs.py <guitar_techs_dir> [--di-check <path>] [--gate -36] [--signals directinput,micamp]
"""

import argparse
import glob
import os
import statistics
import struct
import subprocess
import sys
import tempfile


def parse_args():
    p = argparse.ArgumentParser(
        description="Benchmark BeatVernier OnsetDetector on Guitar-TECHS (DI / amp mic)."
    )
    p.add_argument(
        "guitar_techs_dir",
        help="Root directory containing extracted subsets such as P1_scales, P1_techniques, P3_music",
    )
    p.add_argument("--di-check", default=None, help="Path to compiled tools/di_check binary")
    p.add_argument("--gate", type=int, default=-36, help="Detector gate in dBFS (default: -36)")
    p.add_argument(
        "--signals",
        default="directinput,micamp",
        help="Comma-separated signal folders to evaluate (default: directinput,micamp)",
    )
    return p.parse_args()


def parse_midi_note_ons(path):
    """Minimal pure-Python SMF (Type 0/1) parser returning sorted note-on times in ms."""
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"MThd":
        raise ValueError(f"Not a Standard MIDI File: {path}")
    hdr_len = struct.unpack(">I", data[4:8])[0]
    _, ntrks, division = struct.unpack(">HHH", data[8:14])
    if division & 0x8000:
        raise ValueError(f"SMPTE MIDI division not supported: {path}")

    pos = 8 + hdr_len
    tempo_events = []
    note_ticks = []
    for _ in range(ntrks):
        if data[pos : pos + 4] != b"MTrk":
            raise ValueError(f"Missing MTrk header in {path}")
        tlen = struct.unpack(">I", data[pos + 4 : pos + 8])[0]
        end = pos + 8 + tlen
        p = pos + 8
        tick = 0
        running = 0
        while p < end:
            delta = 0
            while True:
                b = data[p]
                p += 1
                delta = (delta << 7) | (b & 0x7F)
                if not (b & 0x80):
                    break
            tick += delta
            st = data[p]
            if st < 0x80:
                st = running
            else:
                p += 1
                if st < 0xF0:
                    running = st
            if st == 0xFF:
                meta_type = data[p]
                p += 1
                meta_len = 0
                while True:
                    b = data[p]
                    p += 1
                    meta_len = (meta_len << 7) | (b & 0x7F)
                    if not (b & 0x80):
                        break
                if meta_type == 0x51 and meta_len == 3:
                    uspq = (data[p] << 16) | (data[p + 1] << 8) | data[p + 2]
                    tempo_events.append((tick, uspq))
                p += meta_len
            elif st in (0xF0, 0xF7):
                sysex_len = 0
                while True:
                    b = data[p]
                    p += 1
                    sysex_len = (sysex_len << 7) | (b & 0x7F)
                    if not (b & 0x80):
                        break
                p += sysex_len
            else:
                ev = st & 0xF0
                if ev in (0xC0, 0xD0):
                    p += 1
                else:
                    _, vel = data[p], data[p + 1]
                    p += 2
                    if ev == 0x90 and vel > 0:
                        note_ticks.append(tick)
        pos = end

    tempo_events.sort()
    if not tempo_events or tempo_events[0][0] != 0:
        tempo_events.insert(0, (0, 500000))

    def tick_to_ms(t):
        sec = 0.0
        cur_tick = 0
        cur_uspq = tempo_events[0][1]
        for tt, uspq in tempo_events[1:]:
            if t <= tt:
                break
            sec += (tt - cur_tick) * cur_uspq / (division * 1e6)
            cur_tick, cur_uspq = tt, uspq
        sec += (t - cur_tick) * cur_uspq / (division * 1e6)
        return sec * 1000.0

    return sorted(tick_to_ms(t) for t in note_ticks)


def cluster_times(times_ms, merge_ms):
    """Keep the first onset in each merge_ms window (collapses chords/glitches)."""
    if not times_ms:
        return []
    out = [times_ms[0]]
    for t in times_ms[1:]:
        if t - out[-1] > merge_ms:
            out.append(t)
    return out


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


def match_events(dets, gts, win_lo, win_hi):
    used = set()
    errs = []
    for g in gts:
        best = None
        for i, d in enumerate(dets):
            if i in used:
                continue
            diff = d - g
            if win_lo <= diff <= win_hi:
                if best is None or abs(diff) < abs(best[1]):
                    best = (i, diff)
        if best is not None:
            used.add(best[0])
            errs.append(best[1])
    tp = len(errs)
    fp = len(dets) - tp
    miss = len(gts) - tp
    return tp, miss, fp, errs


def fmt_stats(tp, miss, fp, errs):
    gt = tp + miss
    rec = 100.0 * tp / gt if gt else 0.0
    prec = 100.0 * tp / (tp + fp) if (tp + fp) else 0.0
    f1 = 200.0 * tp / (2 * tp + miss + fp) if (2 * tp + miss + fp) else 0.0
    med = statistics.median(errs) if errs else 0.0
    return f"TP={tp:4d}/{gt:<4d} Miss={miss:3d} FP={fp:3d} | Rec={rec:5.1f}% Prec={prec:5.1f}% F1={f1:5.2f}% | MIDI_Med={med:+6.1f}ms"


def main():
    args = parse_args()
    signals = [s.strip() for s in args.signals.split(",") if s.strip()]
    root = args.guitar_techs_dir
    repo_root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

    found_any = False
    with tempfile.TemporaryDirectory(prefix="bv_gt_") as tmp:
        di_check = args.di_check
        if di_check is None:
            di_check = os.path.join(tmp, "di_check")
            cmd = [
                "c++", "-O2", "-std=c++20", f"-I{repo_root}",
                os.path.join(repo_root, "tools", "di_check.cpp"),
                "-o", di_check,
            ]
            subprocess.check_call(cmd)

        print("Guitar-TECHS Benchmark (external dataset, CC BY 4.0, Zenodo 14963133)")
        print("Citation: Pedroza et al., ICASSP 2025 (recordings/MIDI are not redistributed)")
        print(f"Gate: {args.gate} dB | Signals: {', '.join(signals)} | Channel: 1")

        # 1. Scales subsets (120 BPM quarter-note practice)
        for subset in ["P1_scales", "P2_scales"]:
            midi_files = sorted(glob.glob(os.path.join(root, subset, "midi", "midi_*.mid")))
            if not midi_files:
                continue
            found_any = True
            print(f"\n=== {subset} ({len(midi_files)} keys @ 120 BPM) ===")
            cache_midi = {
                os.path.basename(m)[5:-4]: parse_midi_note_ons(m) for m in midi_files
            }
            for sig in signals:
                sig_dir = os.path.join(root, subset, "audio", sig)
                if not os.path.isdir(sig_dir):
                    continue
                cache_det = {}
                q_iois = []
                for key in sorted(cache_midi):
                    wav = os.path.join(sig_dir, f"{sig}_{key}.wav")
                    if not os.path.exists(wav):
                        continue
                    dets = run_di_check(di_check, wav, args.gate)
                    cache_det[key] = dets
                    if sig == "directinput":
                        q_iois.extend(b - a for a, b in zip(dets, dets[1:]) if 400.0 <= b - a <= 600.0)
                if not cache_det:
                    continue
                for mode_name, merge_ms, win_lo, win_hi in [
                    ("strict(m50, -100..+50)", 50.0, -100.0, 50.0),
                    ("dedup (m120, -110..+75)", 120.0, -110.0, 75.0),
                ]:
                    tot_tp = tot_miss = tot_fp = 0
                    all_errs = []
                    for key, dets in sorted(cache_det.items()):
                        gts = cluster_times(cache_midi[key], merge_ms)
                        tp, miss, fp, errs = match_events(dets, gts, win_lo, win_hi)
                        tot_tp += tp
                        tot_miss += miss
                        tot_fp += fp
                        all_errs.extend(errs)
                    print(f"  {sig:<12} {mode_name}: {fmt_stats(tot_tp, tot_miss, tot_fp, all_errs)}")
                if sig == "directinput" and q_iois:
                    print(
                        f"  directinput  quarter-note IOI (400-600ms, n={len(q_iois)}): "
                        f"median={statistics.median(q_iois):.2f}ms mean={statistics.mean(q_iois):.2f}ms"
                    )

        # 2. Techniques subsets
        tech_order = ["PalmMute", "Vibrato", "PinchHarmonics", "Harmonics", "Bendings"]
        for subset in ["P1_techniques", "P2_techniques"]:
            midi_files = sorted(glob.glob(os.path.join(root, subset, "midi", "midi_*.mid")))
            if not midi_files:
                continue
            found_any = True
            available = {os.path.basename(m)[5:-4]: m for m in midi_files}
            ordered = [t for t in tech_order if t in available] + sorted(
                t for t in available if t not in tech_order
            )
            print(f"\n=== {subset} (merge=50ms, win=[-120, +40]ms) ===")
            print("  Note: Bendings MIDI emits extra pitch-to-MIDI note-ons per semitone bend.")
            for sig in signals:
                sig_dir = os.path.join(root, subset, "audio", sig)
                if not os.path.isdir(sig_dir):
                    continue
                print(f"  [{sig}]")
                for tech in ordered:
                    wav = os.path.join(sig_dir, f"{sig}_{tech}.wav")
                    if not os.path.exists(wav):
                        continue
                    raw_notes = parse_midi_note_ons(available[tech])
                    gts = cluster_times(raw_notes, 50.0)
                    dets = run_di_check(di_check, wav, args.gate)
                    tp, miss, fp, errs = match_events(dets, gts, -120.0, 40.0)
                    print(f"    {tech:<15} (dets={len(dets):3d}): {fmt_stats(tp, miss, fp, errs)}")

        # 3. Musical excerpts subset (P3_music)
        midi_files = sorted(glob.glob(os.path.join(root, "P3_music", "midi", "midi_*.mid")))
        if midi_files:
            found_any = True
            print(f"\n=== P3_music ({len(midi_files)} excerpts, merge=35ms, win=[-60, +60]ms) ===")
            for sig in signals:
                sig_dir = os.path.join(root, "P3_music", "audio", sig)
                if not os.path.isdir(sig_dir):
                    continue
                tot_tp = tot_miss = tot_fp = 0
                all_errs = []
                for mpath in midi_files:
                    tid = os.path.basename(mpath)[5:-4]
                    wav = os.path.join(sig_dir, f"{sig}_{tid}.wav")
                    if not os.path.exists(wav):
                        continue
                    gts = cluster_times(parse_midi_note_ons(mpath), 35.0)
                    dets = run_di_check(di_check, wav, args.gate)
                    tp, miss, fp, errs = match_events(dets, gts, -60.0, 60.0)
                    tot_tp += tp
                    tot_miss += miss
                    tot_fp += fp
                    all_errs.extend(errs)
                if tot_tp + tot_miss + tot_fp:
                    print(f"  {sig:<12}: {fmt_stats(tot_tp, tot_miss, tot_fp, all_errs)}")

    if not found_any:
        print(f"No recognized Guitar-TECHS subsets found under {root}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
