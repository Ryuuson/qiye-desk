"""Bundle only the selected role's approved text and synthetic fixtures."""
from pathlib import Path
import argparse

root = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("role", choices=["A", "B"], type=str.upper)
args = parser.parse_args()
a = args.role == "A"
folder = root.parent / ("resource_center" if a else "context_engine")
public = (["resource.schema.json", "examples/manifest.json"] if a else
          ["context.schema.json", "examples/input.jsonl", "examples/context.jsonl"])
sources = [folder / name for name in ("AI_PROMPT.md", "AGENTS.md", "TASKS.md", "INTERFACE.md", "ACCEPTANCE.md")]
sources.extend(root / name for name in public)
out = folder / "out"
out.mkdir(exist_ok=True)
target = out / f"brief-{args.role}.txt"
target.write_text("\n\n".join(f"--- {p.relative_to(root.parent).as_posix()} ---\n{p.read_text(encoding='utf-8')}"
                             for p in sources), encoding="utf-8")
print(target.relative_to(root.parent.parent))
