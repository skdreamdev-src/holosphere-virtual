from pathlib import Path
import json, sys

ROOT = Path(__file__).resolve().parents[1]
errors = []
for p in ROOT.rglob("*.json"):
    try:
        json.loads(p.read_text(encoding="utf-8"))
    except Exception as exc:
        errors.append(f"{p}: {exc}")
required = [
    "README_FIRST.md",
    "START_HERE_CLAUDE_CODE.md",
    "PROJECT_RULES.md",
    "MASTER_PRODUCT_SPEC.md",
    "IMPLEMENTATION/CLAUDE_CODE_MASTER_PROMPT.md",
    "SCIENCE/VALIDATION_TEST_PLAN.md",
]
for item in required:
    if not (ROOT / item).exists():
        errors.append(f"Missing required file: {item}")
if errors:
    print("PACKAGE VALIDATION FAILED")
    print("\n".join(errors))
    sys.exit(1)
print("Package validation passed.")
