import json
from pathlib import Path

text = Path("sample.json").read_text(encoding="utf-8")
print(json.dumps(json.loads(text), separators=(",", ":")))
