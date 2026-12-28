"""CLI: build the balanced Chapman AFIB/AFL dataset."""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "src"))
from dataset import build_balanced_dataset  # noqa: E402

RAW = pathlib.Path(
    r"D:\ИТМО\Разработка нейросетевого алгоритма детекции и классификации нарушений ритма сердца"
    r"\ECG_detection_1\ECG_detection\data\raw\chapman\physionet.org\files\ecg-arrhythmia\1.0.0"
    r"\WFDBRecords"
)
OUT = ROOT / "data"


def main() -> int:
    import json
    stats = build_balanced_dataset(RAW, OUT, seed=42)
    print(json.dumps(stats, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
