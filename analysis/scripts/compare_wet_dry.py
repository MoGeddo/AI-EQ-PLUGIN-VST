#!/usr/bin/env python3
"""Compare two rendered audio files without making assumptions about their source.

Measures mean wet/dry power-spectrum ratio on a shared logarithmic frequency grid,
plus broadband RMS and peak changes. This is an external, black-box render comparison;
it does not inspect a plug-in, read its state, or identify its maker.

Usage:
  python analysis/scripts/compare_wet_dry.py dry.wav wet.wav
  python analysis/scripts/compare_wet_dry.py dry.wav wet.wav --json out.json --plot out.png
  python analysis/scripts/compare_wet_dry.py dry.wav wet.wav --dry-start-samples 512 --wet-start-samples 1024

Dependencies are already listed in analysis/requirements.txt (numpy, soundfile, Pillow).
"""
from __future__ import annotations

import argparse
import json
import math
from pathlib import Path

import numpy as np
import soundfile as sf
from PIL import Image, ImageDraw, ImageFont

EPS = 1e-30


def read_audio(path: Path) -> tuple[np.ndarray, int]:
    audio, sample_rate = sf.read(str(path), dtype="float64", always_2d=True)
    if audio.size == 0:
        raise ValueError(f"empty audio file: {path}")
    if not np.isfinite(audio).all():
        raise ValueError(f"audio contains NaN or infinity: {path}")
    return audio, int(sample_rate)


def mean_power_spectrum(audio: np.ndarray, sample_rate: int, n_fft: int, hop: int) -> tuple[np.ndarray, np.ndarray, int]:
    """Return channel-averaged Welch power and frequencies, in bounded frame batches."""
    if len(audio) < n_fft:
        raise ValueError(f"aligned audio has {len(audio)} samples; need at least n_fft={n_fft}")
    window = np.hanning(n_fft).astype(np.float64)
    window_energy = float(np.sum(window * window))
    starts = np.arange(0, len(audio) - n_fft + 1, hop, dtype=np.int64)
    total = np.zeros(n_fft // 2 + 1, dtype=np.float64)
    frame_count = 0
    for batch_start in range(0, len(starts), 128):
        batch = starts[batch_start:batch_start + 128]
        frames = np.stack([audio[s:s + n_fft] for s in batch], axis=0)
        transformed = np.fft.rfft(frames * window[None, :, None], axis=1)
        power = np.mean(np.abs(transformed) ** 2, axis=2) / window_energy
        total += np.sum(power, axis=0)
        frame_count += len(batch)
    frequencies = np.fft.rfftfreq(n_fft, d=1.0 / sample_rate)
    return total / max(1, frame_count), frequencies, frame_count


def log_grid_ratio(dry_power: np.ndarray, wet_power: np.ndarray, freqs: np.ndarray,
                   sample_rate: int, points_per_octave: int) -> tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray]:
    upper = min(20000.0, sample_rate / 2.0)
    if upper <= 20.0:
        raise ValueError("sample rate must exceed 40 Hz")
    count = int(math.floor(math.log2(upper / 20.0) * points_per_octave)) + 1
    grid = 20.0 * 2.0 ** (np.arange(count, dtype=np.float64) / points_per_octave)
    usable = freqs > 0.0
    log_freqs = np.log(freqs[usable])
    # Interpolate each mean-power curve in log-frequency onto the exact same grid.
    dry_grid = np.interp(np.log(grid), log_freqs, dry_power[usable])
    wet_grid = np.interp(np.log(grid), log_freqs, wet_power[usable])
    delta_db = 10.0 * np.log10((wet_grid + EPS) / (dry_grid + EPS))
    return grid, delta_db, dry_grid, wet_grid


def smooth_log_curve(curve_db: np.ndarray, points_per_octave: int) -> np.ndarray:
    # Gaussian whose FWHM is 1/6 octave, for stable peak/range reporting.
    sigma = points_per_octave / 12.0
    radius = max(1, int(math.ceil(3.0 * sigma)))
    x = np.arange(-radius, radius + 1, dtype=np.float64)
    kernel = np.exp(-0.5 * (x / sigma) ** 2)
    kernel /= kernel.sum()
    padded = np.pad(curve_db, (radius, radius), mode="edge")
    return np.convolve(padded, kernel, mode="valid")


def rms_db(audio: np.ndarray) -> float:
    return float(20.0 * np.log10(np.sqrt(np.mean(audio * audio)) + EPS))


def dbfs_peak(audio: np.ndarray) -> float:
    return float(20.0 * np.log10(np.max(np.abs(audio)) + EPS))


def make_plot(path: Path, frequencies: np.ndarray, raw: np.ndarray, smooth: np.ndarray,
              metric_valid: np.ndarray, low_hz: float, high_hz: float) -> None:
    width, height = 1500, 850
    image = Image.new("RGB", (width, height), "white")
    draw = ImageDraw.Draw(image)
    try:
        font = ImageFont.truetype("DejaVuSans.ttf", 18)
        small = ImageFont.truetype("DejaVuSans.ttf", 14)
    except OSError:
        font = ImageFont.load_default()
        small = font
    left, right, top, bottom = 100, width - 45, 45, height - 85
    xlo, xhi = math.log10(low_hz), math.log10(high_hz)
    view = smooth[(frequencies >= low_hz) & (frequencies <= high_hz) & metric_valid]
    extent = max(3.0, float(np.max(np.abs(view))) if view.size else 3.0)
    yextent = min(24.0, max(6.0, math.ceil(extent / 3.0) * 3.0))

    def xy(f: float, db: float) -> tuple[int, int]:
        px = left + (math.log10(f) - xlo) / (xhi - xlo) * (right - left)
        py = top + (yextent - db) / (2.0 * yextent) * (bottom - top)
        return round(px), round(py)

    for db in np.arange(-yextent, yextent + 0.1, 3.0):
        y = xy(low_hz, float(db))[1]
        draw.line((left, y, right, y), fill="#e6e9ed", width=1)
        draw.text((left - 58, y - 9), f"{db:+g} dB", fill="#46505a", font=small)
    ticks = [f for f in (20, 30, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000)
             if low_hz <= f <= high_hz]
    for f in ticks:
        x = xy(f, 0.0)[0]
        draw.line((x, top, x, bottom), fill="#f0f1f3", width=1)
        label = f"{f / 1000:g} kHz" if f >= 1000 else f"{f:g} Hz"
        draw.text((x - 24, bottom + 12), label, fill="#46505a", font=small)
    zero_y = xy(low_hz, 0.0)[1]
    draw.line((left, zero_y, right, zero_y), fill="#4c5661", width=2)
    indices = np.flatnonzero((frequencies >= low_hz) & (frequencies <= high_hz) & metric_valid)
    # Break the line across masked low-input-energy bins rather than implying a reliable ratio there.
    segments: list[list[int]] = []
    for idx in indices:
        if not segments or idx != segments[-1][-1] + 1:
            segments.append([int(idx)])
        else:
            segments[-1].append(int(idx))
    for segment in segments:
        if len(segment) < 2:
            continue
        raw_points = [xy(float(frequencies[i]), float(raw[i])) for i in segment]
        smooth_points = [xy(float(frequencies[i]), float(smooth[i])) for i in segment]
        draw.line(raw_points, fill="#8aa5c0", width=1)
        draw.line(smooth_points, fill="#1261a0", width=4)
    draw.rectangle((left, top, right, bottom), outline="#4c5661", width=1)
    draw.text((left, 12), "Mean wet / dry power-spectrum difference", fill="#17212b", font=font)
    draw.text((left, height - 42), "thin: unsmoothed     bold: 1/6-octave FWHM smoothing",
              fill="#46505a", font=small)
    path.parent.mkdir(parents=True, exist_ok=True)
    image.save(path)


def compare(args: argparse.Namespace) -> dict:
    dry, dry_sr = read_audio(args.dry)
    wet, wet_sr = read_audio(args.wet)
    if dry_sr != wet_sr:
        raise ValueError(f"sample-rate mismatch: dry={dry_sr} Hz, wet={wet_sr} Hz; resample both identically first")
    if args.dry_start_samples < 0 or args.wet_start_samples < 0:
        raise ValueError("start offsets must be non-negative")
    dry = dry[args.dry_start_samples:]
    wet = wet[args.wet_start_samples:]
    common = min(len(dry), len(wet))
    if common <= 0:
        raise ValueError("no overlapping audio remains after the requested start offsets")
    dry = dry[:common]
    wet = wet[:common]
    if float(np.max(np.abs(dry))) <= 1e-12:
        raise ValueError("dry reference is silent; a wet/dry spectral ratio would not be meaningful")
    n_fft = args.n_fft
    if n_fft < 256 or n_fft & (n_fft - 1):
        raise ValueError("--n-fft must be a power of two and at least 256")
    hop = args.hop if args.hop else n_fft // 2
    if hop <= 0 or hop > n_fft:
        raise ValueError("--hop must be between 1 and n-fft")
    if args.points_per_octave < 6:
        raise ValueError("--points-per-octave must be at least 6")

    if args.min_hz <= 0.0 or args.max_hz <= args.min_hz:
        raise ValueError("frequency limits must satisfy 0 < min-hz < max-hz")
    dry_power, freqs, dry_frames = mean_power_spectrum(dry, dry_sr, n_fft, hop)
    wet_power, wet_freqs, wet_frames = mean_power_spectrum(wet, wet_sr, n_fft, hop)
    if not np.array_equal(freqs, wet_freqs):
        raise RuntimeError("internal FFT grids differ")
    frequencies, curve, dry_grid_power, wet_grid_power = log_grid_ratio(
        dry_power, wet_power, freqs, dry_sr, args.points_per_octave)
    smooth = smooth_log_curve(curve, args.points_per_octave)
    # Extrema in a bin with practically no dry energy are a ratio of numerical/noise floors,
    # not a meaningful correction amount. Keep those bins in the exported raw curve, but
    # flag them and omit them from extrema and the chart trace.
    dry_spectrum_db = 10.0 * np.log10(dry_grid_power + EPS)
    dry_spectrum_smooth_db = smooth_log_curve(dry_spectrum_db, args.points_per_octave)
    input_floor_db = float(np.max(dry_spectrum_smooth_db) - args.input_floor_db)
    input_valid = dry_spectrum_smooth_db >= input_floor_db
    rms_change = rms_db(wet) - rms_db(dry)
    peak_change = dbfs_peak(wet) - dbfs_peak(dry)
    valid = ((frequencies >= args.min_hz)
             & (frequencies <= min(args.max_hz, dry_sr / 2.0)) & input_valid)
    if not valid.any():
        raise ValueError("no frequencies in range exceed the dry input-spectrum validity floor")
    ids = np.flatnonzero(valid)
    cut_idx = int(ids[np.argmin(smooth[valid])])
    boost_idx = int(ids[np.argmax(smooth[valid])])
    result = {
        "schema": "compare-wet-dry/v1",
        "method": "ratio of mean Welch power spectra; log-frequency interpolation; channel-averaged; 1/6-octave FWHM smoothing for extrema; extrema exclude bins more than input_floor_db below the smoothed dry-spectrum peak",
        "inputs": {"dry": args.dry.name, "wet": args.wet.name},
        "alignment": {
            "dry_start_samples": args.dry_start_samples,
            "wet_start_samples": args.wet_start_samples,
            "aligned_samples": int(common),
            "duration_seconds": common / dry_sr,
            "trim_rule": "start offsets applied, then truncated to the shorter remaining input",
        },
        "analysis": {
            "sample_rate_hz": dry_sr,
            "dry_channels": int(sf.info(str(args.dry)).channels),
            "wet_channels": int(sf.info(str(args.wet)).channels),
            "n_fft": n_fft,
            "hop_samples": hop,
            "frames_per_input": {"dry": dry_frames, "wet": wet_frames},
            "points_per_octave": args.points_per_octave,
            "extrema_range_hz": [args.min_hz, min(args.max_hz, dry_sr / 2.0)],
            "input_floor_below_peak_db": args.input_floor_db,
        },
        "levels": {
            "dry_rms_dbfs": rms_db(dry),
            "wet_rms_dbfs": rms_db(wet),
            "wet_minus_dry_rms_db": rms_change,
            "dry_sample_peak_dbfs": dbfs_peak(dry),
            "wet_sample_peak_dbfs": dbfs_peak(wet),
            "wet_minus_dry_sample_peak_db": peak_change,
        },
        "spectral_difference": {
            "definition": "10*log10(mean_wet_power / mean_dry_power), dB",
            "frequency_hz": frequencies.tolist(),
            "delta_db": curve.tolist(),
            "smoothed_1_6_oct_fwhm_db": smooth.tolist(),
            "dry_input_spectrum_db_relative_to_peak": (dry_spectrum_db - float(np.max(dry_spectrum_db))).tolist(),
            "valid_for_extrema": valid.tolist(),
            "maximum_cut_db": float(smooth[cut_idx]),
            "maximum_cut_frequency_hz": float(frequencies[cut_idx]),
            "maximum_boost_db": float(smooth[boost_idx]),
            "maximum_boost_frequency_hz": float(frequencies[boost_idx]),
        },
        "caveat": "This is an input-specific render ratio, not an isolated linear EQ transfer function; dynamics, time variation, noise, alignment, and content can affect it.",
    }
    return result


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dry", type=Path, help="unprocessed/source render")
    parser.add_argument("wet", type=Path, help="processed render from any system")
    parser.add_argument("--json", type=Path, help="JSON output (default: <wet stem>.comparison.json)")
    parser.add_argument("--plot", type=Path, help="PNG output (default: <wet stem>.comparison.png)")
    parser.add_argument("--dry-start-samples", type=int, default=0,
                        help="first dry sample to include; use to align the same program region")
    parser.add_argument("--wet-start-samples", type=int, default=0,
                        help="first wet sample to include; use to compensate render latency")
    parser.add_argument("--n-fft", type=int, default=8192)
    parser.add_argument("--hop", type=int, default=0, help="hop samples (default: n_fft/2)")
    parser.add_argument("--points-per-octave", type=int, default=12)
    parser.add_argument("--min-hz", type=float, default=20.0)
    parser.add_argument("--max-hz", type=float, default=20000.0)
    parser.add_argument("--input-floor-db", type=float, default=60.0,
                        help="exclude bins > this many dB below the smoothed dry spectrum peak from extrema/plot")
    args = parser.parse_args()
    if not args.dry.is_file() or not args.wet.is_file():
        parser.error("both dry and wet inputs must be existing audio files")
    json_path = args.json or args.wet.with_name(args.wet.stem + ".comparison.json")
    plot_path = args.plot or args.wet.with_name(args.wet.stem + ".comparison.png")
    try:
        result = compare(args)
        make_plot(plot_path, np.asarray(result["spectral_difference"]["frequency_hz"]),
                  np.asarray(result["spectral_difference"]["delta_db"]),
                  np.asarray(result["spectral_difference"]["smoothed_1_6_oct_fwhm_db"]),
                  np.asarray(result["spectral_difference"]["valid_for_extrema"], dtype=bool),
                  max(args.min_hz, 20.0), min(args.max_hz, result["analysis"]["sample_rate_hz"] / 2.0))
        json_path.parent.mkdir(parents=True, exist_ok=True)
        json_path.write_text(json.dumps(result, indent=2, allow_nan=False) + "\n", encoding="utf-8")
    except (ValueError, OSError, RuntimeError) as exc:
        parser.error(str(exc))
    print(json.dumps({
        "json": str(json_path), "plot": str(plot_path),
        "duration_seconds": result["alignment"]["duration_seconds"],
        "wet_minus_dry_rms_db": result["levels"]["wet_minus_dry_rms_db"],
        "maximum_cut_db": result["spectral_difference"]["maximum_cut_db"],
        "maximum_boost_db": result["spectral_difference"]["maximum_boost_db"],
        "frames": result["analysis"]["frames_per_input"],
    }, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
