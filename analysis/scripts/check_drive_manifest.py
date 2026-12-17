#!/usr/bin/env python3
"""Validate the tracked Drive manifest without fetching or modifying audio.

The corpus has 24 total manifest entries: 15 calibration IDs and 9 holdout IDs.
This guard protects the 15 calibration IDs used by the calibration gates. The JSON
manifest is a small source file, not generated audio; corpus rebuilds must never remove it.

`--manifest` exists so the gate can be falsified safely against copied fixtures.
"""
from __future__ import annotations

import argparse
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
DEFAULT = ROOT / "analysis" / "out" / "amir15" / "drive_ids.json"


def validate(path: pathlib.Path) -> list[str]:
    errors: list[str] = []
    if not path.is_file():
        return [f"manifest is missing: {path}"]
    try:
        raw = path.read_text(encoding="utf-8")
    except (OSError, UnicodeError) as exc:
        return [f"manifest cannot be read: {exc}"]
    if not raw.strip():
        return ["manifest is empty"]
    try:
        doc = json.loads(raw)
    except json.JSONDecodeError as exc:
        return [f"manifest is not valid JSON: {exc}"]
    if not isinstance(doc, dict) or not isinstance(doc.get("files"), list):
        return ["manifest must be an object with a files array"]

    records = doc["files"]
    calibration = [r for r in records
                   if isinstance(r, dict) and r.get("split") == "calibration"]
    ids: list[str] = []
    for i, record in enumerate(records):
        if not isinstance(record, dict):
            errors.append(f"files[{i}] is not an object")
            continue
        value = record.get("id")
        if not isinstance(value, str) or not value.strip():
            errors.append(f"files[{i}] has a missing or empty id")
        else:
            ids.append(value.strip())
    if len(calibration) != 15:
        errors.append(f"expected exactly 15 calibration records, found {len(calibration)}")
    calibration_ids = [r.get("id", "").strip() for r in calibration
                       if isinstance(r.get("id"), str) and r.get("id", "").strip()]
    if len(calibration_ids) != 15:
        errors.append(f"expected exactly 15 non-empty calibration IDs, found {len(calibration_ids)}")
    if len(set(calibration_ids)) != len(calibration_ids):
        errors.append("calibration IDs are not unique")
    if len(set(ids)) != len(ids):
        errors.append("manifest contains duplicate IDs")
    return errors


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--manifest", type=pathlib.Path, default=DEFAULT,
                    help="manifest to check (default: tracked corpus manifest)")
    path = ap.parse_args().manifest
    problems = validate(path)
    if problems:
        for problem in problems:
            print("FAIL " + problem)
        return 1
    print("manifest ok: present, valid JSON, 15 unique non-empty calibration IDs")
    return 0


if __name__ == "__main__":
    sys.exit(main())
