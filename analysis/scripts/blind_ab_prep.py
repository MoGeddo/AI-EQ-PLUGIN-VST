#!/usr/bin/env python3
"""Create anonymous, LUFS-matched listening files from two or more render folders.

Example (folders must contain matching WAV basenames):
  .venv/bin/python analysis/scripts/blind_ab_prep.py \
    --input dry=/private/session/dry --input geddo=/private/session/geddo \
    --output /private/blind/session-01 --key /private/keys/session-01.csv \\
    --levels-report /private/level-audits/session-01.csv

The output folder and the separate key file must both be outside this repository.
The key maps randomized audio filenames back to input group/take and A/B order;
it is never printed or copied into the listening folder. This utility handles local
renders only and does not inspect or control any plug-in.
"""
from __future__ import annotations

import argparse
import csv
import itertools
import json
import math
import os
from pathlib import Path
import secrets
import shutil
import sys
import tempfile

import numpy as np
import soundfile as sf
from scipy.signal import resample_poly

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT))
from analysis.aeq.loudness import integrated_lufs  # noqa: E402

TRUE_PEAK_CEILING_DBTP = -1.0
LOUDNESS_TOLERANCE_LU = 0.1


def outside_repo(path: Path, label: str) -> Path:
    resolved = path.expanduser().resolve()
    try:
        resolved.relative_to(ROOT)
    except ValueError:
        return resolved
    raise ValueError(f"{label} must be outside the Git repository: {resolved}")


def parse_input(spec: str) -> tuple[str, Path]:
    if "=" not in spec:
        raise ValueError(f"input must have LABEL=FOLDER form: {spec}")
    label, folder = spec.split("=", 1)
    label = label.strip()
    if not label or not folder:
        raise ValueError(f"input must have non-empty LABEL and FOLDER: {spec}")
    directory = outside_repo(Path(folder), "render input folder")
    if not directory.is_dir():
        raise ValueError(f"render input folder does not exist: {directory}")
    return label, directory


def wav_manifest(folder: Path) -> dict[str, Path]:
    files = sorted((p for p in folder.iterdir() if p.is_file() and p.suffix.lower() == ".wav"),
                   key=lambda p: p.name.casefold())
    if not files:
        raise ValueError(f"no WAV render files in {folder}")
    result: dict[str, Path] = {}
    for path in files:
        key = path.stem.casefold()
        if key in result:
            raise ValueError(f"duplicate WAV basename in {folder}: {path.stem}")
        result[key] = path
    return result


def read_checked(path: Path) -> tuple[np.ndarray, int]:
    audio, sr = sf.read(str(path), dtype="float64", always_2d=True)
    if audio.size == 0 or not np.isfinite(audio).all():
        raise ValueError(f"empty or non-finite audio: {path}")
    if len(audio) < int(0.4 * sr):
        raise ValueError(f"audio is shorter than the minimum 400 ms LUFS block: {path}")
    if audio.shape[1] > 2:
        raise ValueError(f"more than two channels are not supported: {path}")
    return audio, int(sr)


def align_channels(a: np.ndarray, b: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    if a.shape[1] == b.shape[1]:
        return a, b
    if a.shape[1] == 1 and b.shape[1] == 2:
        return np.repeat(a, 2, axis=1), b
    if a.shape[1] == 2 and b.shape[1] == 1:
        return a, np.repeat(b, 2, axis=1)
    raise ValueError("only mono/stereo render pairs can be channel-aligned")


def true_peak_db(audio: np.ndarray) -> float:
    # 4x oversampling provides a practical inter-sample peak check for this prep utility.
    oversampled = resample_poly(audio, 4, 1, axis=0)
    peak = float(np.max(np.abs(oversampled)))
    return 20.0 * math.log10(max(peak, 1e-15))


def analyse_pair(paths: list[Path], target_lufs: float) -> list[dict]:
    decoded = [read_checked(path) for path in paths]
    base_sr = decoded[0][1]
    base_frames = len(decoded[0][0])
    if any(sr != base_sr for _, sr in decoded):
        raise ValueError(f"sample-rate mismatch in pair: {[sr for _, sr in decoded]}")
    if any(len(audio) != base_frames for audio, _ in decoded):
        raise ValueError("render lengths differ; align/export the same program region before blind prep")
    # A mono source and a stereo render are allowed: mono is copied into L/R, never downmixed.
    widest = max(audio.shape[1] for audio, _ in decoded)
    aligned = [np.repeat(audio, 2, axis=1) if widest == 2 and audio.shape[1] == 1 else audio
               for audio, _ in decoded]
    info = []
    for audio, path in zip(aligned, paths):
        measured = integrated_lufs(audio, base_sr)
        if not math.isfinite(measured):
            raise ValueError(f"could not measure integrated LUFS: {path}")
        gain_db = target_lufs - measured
        normalized = audio * (10.0 ** (gain_db / 20.0))
        peak = true_peak_db(normalized)
        if peak > TRUE_PEAK_CEILING_DBTP:
            raise ValueError(
                f"{path.name}: matching {target_lufs:.1f} LUFS-I would reach {peak:.2f} dBTP "
                f"(limit {TRUE_PEAK_CEILING_DBTP:.1f}); lower the one shared session target, "
                "then rerun for every group")
        info.append({"audio": normalized, "sample_rate": base_sr, "channels": widest,
                     "lufs_before": measured, "gain_db": gain_db, "true_peak_dbTP": peak})
    if max(x["lufs_before"] for x in info) - min(x["lufs_before"] for x in info) < 1e-9:
        # Still normalize/write each file; this branch is informational, not a special case.
        pass
    return info


def make_jobs(inputs: list[tuple[str, Path]], target_lufs: float) -> tuple[list[dict], list[dict]]:
    labels = [label for label, _ in inputs]
    if len(labels) < 2 or len(set(labels)) != len(labels):
        raise ValueError("provide at least two input folders with distinct labels")
    manifests = [(label, folder, wav_manifest(folder)) for label, folder in inputs]
    first_stems = set(manifests[0][2])
    for label, folder, manifest in manifests[1:]:
        if set(manifest) != first_stems:
            missing = sorted(first_stems - set(manifest))
            extra = sorted(set(manifest) - first_stems)
            raise ValueError(f"WAV basenames in {folder} ({label}) do not match; missing={missing}, extra={extra}")

    jobs: list[dict] = []
    key_rows: list[dict] = []
    rng = secrets.SystemRandom()
    for stem_key in sorted(first_stems):
        stem_paths = [(label, manifest[stem_key]) for label, _, manifest in manifests]
        for (label_a, path_a), (label_b, path_b) in itertools.combinations(stem_paths, 2):
            metrics = analyse_pair([path_a, path_b], target_lufs)
            pair_id = secrets.token_hex(8)
            a_first = bool(rng.getrandbits(1))
            ordered = [(label_a, path_a, metrics[0]), (label_b, path_b, metrics[1])]
            if not a_first:
                ordered.reverse()
            coded = []
            for label, path, metric in ordered:
                code = secrets.token_hex(10)
                coded.append({"code": code, **metric})
                key_rows.append({
                    "pair_id": pair_id,
                    "take_file": path.name,
                    "input_group": label,
                    "blind_code": code,
                    "blind_side": "A" if len(coded) == 1 else "B",
                    "target_lufs_i": f"{target_lufs:.1f}",
                    "measured_lufs_i": f"{metric['lufs_before']:.3f}",
                    "gain_db": f"{metric['gain_db']:.3f}",
                    "true_peak_dbtp": f"{metric['true_peak_dbTP']:.3f}",
                })
            jobs.append({"pair_id": pair_id, "files": coded})
    rng.shuffle(jobs)
    return jobs, key_rows


def write_blind_package(jobs: list[dict], output_stage: Path, target_lufs: float) -> list[dict]:
    output_stage.mkdir(parents=True, exist_ok=False)
    selection_path = output_stage / "selection_sheet.csv"
    with selection_path.open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=["pair_id", "file_A", "file_B", "choice_A_B_no_preference",
                                                "confidence_1_to_5", "artifact_or_note"])
        writer.writeheader()
        for job in jobs:
            writer.writerow({"pair_id": job["pair_id"], "file_A": job["files"][0]["code"] + ".wav",
                             "file_B": job["files"][1]["code"] + ".wav"})
    level_rows: list[dict] = []
    for job in jobs:
        for item in job["files"]:
            sf.write(str(output_stage / (item["code"] + ".wav")), item["audio"],
                     item["sample_rate"], format="WAV", subtype="PCM_24")
            check, sr = read_checked(output_stage / (item["code"] + ".wav"))
            measured = integrated_lufs(check, sr)
            encoded_true_peak = true_peak_db(check)
            if abs(measured - target_lufs) > LOUDNESS_TOLERANCE_LU:
                raise ValueError(f"PCM WAV level-match check failed: {item['code']} is {measured:.3f} LUFS-I")
            if encoded_true_peak > TRUE_PEAK_CEILING_DBTP:
                raise ValueError(f"PCM WAV true-peak check failed: {item['code']} is {encoded_true_peak:.2f} dBTP")
            level_rows.append({
                "blind_code": item["code"],
                "integrated_lufs_i": f"{measured:.9f}",
                "target_lufs_i": f"{target_lufs:.1f}",
                "delta_lu": f"{measured - target_lufs:+.9f}",
                "true_peak_dbtp": f"{encoded_true_peak:.6f}",
            })
    session = {
        "schema": "blind-ab-prep/v1",
        "files_are_anonymous_wav_copies": True,
        "integrated_loudness_standard": "ITU-R BS.1770 integrated loudness via analysis.aeq.loudness",
        "target_lufs_i": target_lufs,
        "pair_count": len(jobs),
        "audio_file_count": 2 * len(jobs),
        "per_pair_loudness_tolerance_lu": LOUDNESS_TOLERANCE_LU,
        "true_peak_ceiling_dbtp": TRUE_PEAK_CEILING_DBTP,
        "metadata": "fresh PCM-24 WAV written; source metadata is not copied",
        "key_location": "separately selected path; not present in this folder",
    }
    (output_stage / "session.json").write_text(json.dumps(session, indent=2) + "\n", encoding="utf-8")
    return level_rows


def write_key_temp(rows: list[dict], key_temp: Path) -> None:
    with key_temp.open("x", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=["pair_id", "take_file", "input_group", "blind_code",
                                                "blind_side", "target_lufs_i", "measured_lufs_i",
                                                "gain_db", "true_peak_dbtp"])
        writer.writeheader()
        writer.writerows(rows)
    try:
        os.chmod(key_temp, 0o600)
    except OSError:
        pass


def write_levels_temp(rows: list[dict], levels_temp: Path) -> None:
    # This report is intentionally anonymous: no take, group, pair, or A/B mapping.
    with levels_temp.open("x", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=["blind_code", "integrated_lufs_i", "target_lufs_i",
                                                "delta_lu", "true_peak_dbtp"])
        writer.writeheader()
        writer.writerows(rows)
    try:
        os.chmod(levels_temp, 0o600)
    except OSError:
        pass


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input", action="append", required=True, metavar="LABEL=FOLDER",
                        help="render directory; repeat at least twice, with matching WAV basenames")
    parser.add_argument("--output", required=True, type=Path,
                        help="new listening-package directory, outside this repository")
    parser.add_argument("--key", required=True, type=Path,
                        help="separate mapping CSV path, outside repo and not inside --output")
    parser.add_argument("--levels-report", required=True, type=Path,
                        help="anonymous post-write LUFS report; separate from key and --output, outside repo")
    parser.add_argument("--target-lufs", type=float, default=-23.0,
                        help="one integrated LUFS-I target for every anonymous clip (default -23.0)")
    args = parser.parse_args()

    try:
        if not math.isfinite(args.target_lufs) or args.target_lufs >= 0.0:
            raise ValueError("target LUFS must be a finite negative value")
        output = outside_repo(args.output, "blind output directory")
        key_path = outside_repo(args.key, "blind key file")
        levels_path = outside_repo(args.levels_report, "anonymous levels report")
        if output == key_path.parent or output in key_path.parents or key_path.parent in output.parents:
            raise ValueError("blind listening files and key must be in separate directories")
        if (levels_path == key_path or levels_path.parent == output or output in levels_path.parents
                or levels_path == output):
            raise ValueError("anonymous levels report must be a separate file outside listening output and distinct from the key")
        if output.exists() and any(output.iterdir()):
            raise ValueError(f"output directory must be new or empty: {output}")
        if key_path.exists():
            raise ValueError(f"key file already exists; refusing to overwrite: {key_path}")
        if levels_path.exists():
            raise ValueError(f"levels report already exists; refusing to overwrite: {levels_path}")
        inputs = [parse_input(spec) for spec in args.input]
        jobs, key_rows = make_jobs(inputs, args.target_lufs)
        if not jobs:
            raise ValueError("no pairwise listening trials were generated")
        output.parent.mkdir(parents=True, exist_ok=True)
        key_path.parent.mkdir(parents=True, exist_ok=True)
        levels_path.parent.mkdir(parents=True, exist_ok=True)
        stage = Path(tempfile.mkdtemp(prefix=".blind-ab-prep-", dir=output.parent))
        key_temp = key_path.parent / ("." + key_path.name + "." + secrets.token_hex(6) + ".tmp")
        levels_temp = levels_path.parent / ("." + levels_path.name + "." + secrets.token_hex(6) + ".tmp")
        key_created = False
        levels_created = False
        try:
            shutil.rmtree(stage)
            level_rows = write_blind_package(jobs, stage, args.target_lufs)
            write_key_temp(key_rows, key_temp)
            write_levels_temp(level_rows, levels_temp)
            if output.exists():
                output.rmdir()
            stage.rename(output)
            try:
                if key_path.exists() or levels_path.exists():
                    raise ValueError("key or levels report appeared during preparation; refusing to overwrite")
                key_temp.rename(key_path)
                key_created = True
                levels_temp.rename(levels_path)
                levels_created = True
            except Exception:
                shutil.rmtree(output, ignore_errors=True)
                if key_created:
                    key_path.unlink(missing_ok=True)
                if levels_created:
                    levels_path.unlink(missing_ok=True)
                raise
        except Exception:
            shutil.rmtree(stage, ignore_errors=True)
            key_temp.unlink(missing_ok=True)
            levels_temp.unlink(missing_ok=True)
            raise
    except (OSError, ValueError, RuntimeError) as exc:
        parser.error(str(exc))

    print(json.dumps({"listening_package": str(output), "private_key_path": str(key_path),
                      "anonymous_levels_report": str(levels_path),
                      "target_lufs_i": args.target_lufs, "pair_count": len(jobs),
                      "anonymous_audio_files": 2 * len(jobs),
                      "key_contents_printed": False}, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
