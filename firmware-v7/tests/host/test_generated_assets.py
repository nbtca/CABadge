"""Validate the fixed, approved CABadge generated asset outputs."""
import argparse
import hashlib
import json
from pathlib import Path

FIRMWARE = Path(__file__).resolve().parents[2]
MANIFEST = FIRMWARE / "asset_baseline.json"
EXPECTED_OUTPUTS = {
    "ui/assets.c",
    "resources/wallpapers/badge_ribbons.rgb565",
    "resources/wallpapers/badge_wallpaper.rgb565",
}


def check(root):
    expected = json.loads(MANIFEST.read_text(encoding="utf-8"))
    if set(expected) != EXPECTED_OUTPUTS:
        raise ValueError("asset_baseline.json must record every supported output")
    differences = []
    for name, approved in expected.items():
        path = root / name
        if not path.is_file():
            differences.append(f"{name}: missing")
            continue
        data = path.read_bytes()
        if path.suffix == ".c":
            data = data.replace(b"\r\n", b"\n")
        actual = hashlib.sha256(data).hexdigest()
        if actual != approved:
            differences.append(f"{name}: expected {approved}, got {actual}")
    return differences


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=FIRMWARE,
                        help="Check a candidate tree instead of the committed assets.")
    errors = check(parser.parse_args().root)
    if errors:
        print("\n".join(errors))
        raise SystemExit("Generated assets differ from the approved visual baseline.")
    print("Generated asset baseline: 3 outputs match.")


if __name__ == "__main__":
    main()
