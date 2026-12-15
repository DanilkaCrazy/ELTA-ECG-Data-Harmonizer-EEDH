"""Optional Python bridge for TorchScript models.

Usage: python elta_model_runner.py <manifest.json> <input.json>
Prints one JSON line with classes, timeline, attention and meta.
"""
import json
import sys


def main() -> int:
    if len(sys.argv) < 3:
        print(json.dumps({"error": "manifest and input paths required"}))
        return 2
    with open(sys.argv[1], "r", encoding="utf-8") as f:
        manifest = json.load(f)
    with open(sys.argv[2], "r", encoding="utf-8") as f:
        request = json.load(f)
    result = {
        "modelId": manifest.get("id", "python-model"),
        "classes": [],
        "timeline": [],
        "attention": [],
        "meta": {"runtime": "python", "warning": "no model loaded"},
    }
    print(json.dumps(result, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
