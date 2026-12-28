"""CLI: compute the shared derived bundle for the Chapman benchmark."""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "src"))
from bundle import build_bundle  # noqa: E402


def main() -> int:
    import json
    stats = build_bundle(ROOT / "data", ROOT / "data" / "bundle")
    print(json.dumps(stats, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
