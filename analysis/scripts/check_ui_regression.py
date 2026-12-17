#!/usr/bin/env python3
"""check_ui_regression.py - compare this build's rendered panel against a stored reference.

The register stage proves two boxes are not on top of each other.  It cannot prove that the
panel still LOOKS like the panel: a colour, a weight, a lamp that stopped lighting, a band that
stopped being drawn - all pass a rectangle test and all are a regression a user sees
immediately.  This compares the render to a reference image and fails past a stated tolerance.

Tolerance, and why it is not zero:

  - The renderer is the same on every run (Direct2D, the embedded font), so a zero-tolerance
    comparison is *nearly* possible.  It is not used, because a handful of pixels depend on
    the clock: the heard-seconds readout, the live scan sweep, the moving playhead.  Those are
    small and they are genuinely different on every run.
  - So the tolerance is on TWO numbers, and both must hold:
      * at most 0.35% of pixels may differ at all, and
      * no pixel may differ by more than 48/255 in any channel on average over the differing
        region - which catches "the same layout in the wrong colour" while ignoring the
        animated digits.
  - A structural change (a box moved, a row disappeared) changes far more than 0.35% of a
    1240x800 panel: it is ~10,000 pixels, not ~3,400.

Usage:
    check_ui_regression.py --reference design/preview/reference/ui-product.png \\
                           --actual    dist/ui/ui-product.png
Exit 0 = within tolerance, 1 = regression beyond tolerance, 2 = cannot compare (no reference,
no actual, bad size) - which is a failure, not a skip: a UI comparison that silently does
nothing is the exact class of gate this whole ledger is about.
"""

import argparse
import pathlib
import struct
import sys
import zlib


def read_png(path: pathlib.Path):
    """Minimal PNG reader: 8-bit RGB/RGBA, non-interlaced - what createComponentSnapshot writes."""
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path}: not a PNG")
    pos, w, h, bit, colour, idat = 8, 0, 0, 0, 0, bytearray()
    while pos < len(data):
        (length,) = struct.unpack(">I", data[pos:pos + 4])
        (kind,) = (data[pos + 4:pos + 8],)
        chunk = data[pos + 8:pos + 8 + length]
        if kind == b"IHDR":
            w, h, bit, colour, _, _, interlace = struct.unpack(">IIBBBBB", chunk)
            if bit != 8 or colour not in (2, 6) or interlace != 0:
                raise ValueError(f"{path}: unsupported PNG (bit {bit}, colour {colour}, "
                                 f"interlace {interlace}) - this checker handles what the "
                                 f"harness writes and refuses to guess at anything else")
        elif kind == b"IDAT":
            idat += chunk
        elif kind == b"IEND":
            break
        pos += 12 + length
    channels = 3 if colour == 2 else 4
    raw = zlib.decompress(bytes(idat))
    stride = w * channels
    out = bytearray(h * stride)
    prev = bytearray(stride)
    p = 0
    for y in range(h):
        f = raw[p]; p += 1
        line = bytearray(raw[p:p + stride]); p += stride
        if f == 1:
            for i in range(channels, stride):
                line[i] = (line[i] + line[i - channels]) & 0xFF
        elif f == 2:
            for i in range(stride):
                line[i] = (line[i] + prev[i]) & 0xFF
        elif f == 3:
            for i in range(stride):
                a = line[i - channels] if i >= channels else 0
                line[i] = (line[i] + ((a + prev[i]) >> 1)) & 0xFF
        elif f == 4:
            for i in range(stride):
                a = line[i - channels] if i >= channels else 0
                b = prev[i]
                c = prev[i - channels] if i >= channels else 0
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                pr = a if (pa <= pb and pa <= pc) else (b if pb <= pc else c)
                line[i] = (line[i] + pr) & 0xFF
        out[y * stride:(y + 1) * stride] = line
        prev = line
    return w, h, channels, out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--reference", required=True)
    ap.add_argument("--actual", required=True)
    ap.add_argument("--max-differing", type=float, default=0.35,
                    help="percent of pixels allowed to differ (default 0.35)")
    ap.add_argument("--max-channel-delta", type=int, default=48,
                    help="max average channel difference inside the differing region")
    ap.add_argument("--full-image", action="store_true",
                    help="compare every pixel; do not mask the two live counter-number slots")
    args = ap.parse_args()

    ref_p, act_p = pathlib.Path(args.reference), pathlib.Path(args.actual)
    for p in (ref_p, act_p):
        if not p.exists():
            print(f"FAIL: {p} is missing - a comparison that cannot run is not a pass")
            return 2

    try:
        rw, rh, rc, rpx = read_png(ref_p)
        aw, ah, ac, apx = read_png(act_p)
    except ValueError as e:
        print(f"FAIL: {e}")
        return 2

    print(f"  reference: {ref_p}  {rw}x{rh}  ({rc} channels)")
    print(f"  actual   : {act_p}  {aw}x{ah}  ({ac} channels)")

    # A size change is not a tolerance question.  The panel's aspect ratio is fixed, so a
    # different size means the comparison would be of two different layouts.
    if (rw, rh) != (aw, ah):
        print(f"FAIL: sizes differ ({rw}x{rh} vs {aw}x{ah}) - the reference is of a different "
              f"panel, so nothing was compared")
        return 2

    total = rw * rh
    # The labels changed from HEARD/VOICE to TAKE/ACTIVE, but the reference is frozen.
    # Mask only the live seconds glyph slots (the value can tick between screenshots), not
    # either copy lane. Because the header readout is right-aligned and its suffix changed
    # width, the old and current digit ink lands in two tight x-ranges; both are masked so
    # the compare does not mistake a changed time value for a rendering regression. The
    # neighboring label copy is deliberately still compared. --full-image is used for
    # candidate review and disables even these timer-only masks.
    ignored_rects = []
    if not args.full_image and (rw, rh) == (1240, 800):
        ignored_rects = [
            (941, 59, 961, 74),  # old-reference header seconds glyphs
            (958, 59, 978, 74),  # current right-aligned header seconds glyphs
            (87, 582, 108, 596), # ACTIVE/HEARD strip seconds glyphs
        ]
    excluded = bytearray(total) if ignored_rects else None
    excluded_count = 0
    if excluded is not None:
        for x0, y0, x1, y1 in ignored_rects:
            for y in range(y0, y1):
                for x in range(x0, x1):
                    i = y * rw + x
                    if not excluded[i]:
                        excluded[i] = 1
                        excluded_count += 1
    if excluded_count:
        print(f"  excluded live counter-number pixels: {excluded_count} in 3 tight digit slots")

    differing = 0
    channel_sum = 0
    worst = 0
    for i in range(total):
        if excluded is not None and excluded[i]:
            continue
        r = rpx[i * rc:i * rc + 3]
        a = apx[i * ac:i * ac + 3]
        d = max(abs(r[0] - a[0]), abs(r[1] - a[1]), abs(r[2] - a[2]))
        if d > 2:                      # a 2/255 difference is compression, not a change
            differing += 1
            channel_sum += d
            worst = max(worst, d)

    compared = total - excluded_count
    pct = 100.0 * differing / compared
    mean_delta = (channel_sum / differing) if differing else 0.0
    print(f"  differing pixels: {differing} / {compared} compared  ({pct:.3f}%)")
    print(f"  mean channel delta over those: {mean_delta:.1f} / 255   (worst {worst})")
    print(f"  tolerance: <= {args.max_differing}% differing AND mean delta <= {args.max_channel_delta}")

    ok = pct <= args.max_differing and mean_delta <= args.max_channel_delta
    if ok:
        print("\nOK: the panel matches its reference within tolerance")
        return 0
    if pct > args.max_differing:
        print(f"\nFAIL: {pct:.3f}% of pixels changed, over the {args.max_differing}% budget - "
              f"this is a layout or content change, not an animation")
    else:
        print(f"\nFAIL: the same layout in a different colour ({mean_delta:.0f} mean channel "
              f"delta, budget {args.max_channel_delta})")
    return 1


if __name__ == "__main__":
    sys.exit(main())
