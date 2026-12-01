"""HOLOSPHERE VIRTUAL - build every procedural Blender asset headless and write Art/Models/build_report.json.

Runs with any Python 3.10+ (system Python or Blender's bundled python.exe); it does not import bpy.
Each generator runs in its own fresh Blender process (`--factory-startup`), so builds are isolated.

Idempotent: an asset is skipped when its metadata.json records the same build-input hash (generator script +
hv_lib.py + Blender version) and its last validation passed. Use --force to rebuild anyway.

Examples:
  python Tools/Blender/build_all.py
  python Tools/Blender/build_all.py --only HV_OPT_003,HV_OPT_001 --force
  python Tools/Blender/build_all.py --jobs 2 --no-previews
"""
from __future__ import annotations

import argparse
import concurrent.futures as cf
import datetime
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
REPO = TOOLS.parent.parent
ART = REPO / "Art" / "Models"
LIB = TOOLS / "hv_lib.py"
DEFAULT_BLENDER = Path(r"C:\Program Files\Blender Foundation\Blender 5.3\blender.exe")

# Build order = asset_tasks.csv priority (high first), then the extra bench components.
ORDER = [
    "HV_OPT_003", "HV_OPT_001", "HV_OPT_002", "HV_OPT_007", "HV_ENV_002", "HV_ENV_001",
    "HV_OPT_004", "HV_OPT_005", "HV_OPT_006", "HV_OPT_008", "HV_UI_001", "HV_ENV_003",
    "HV_OPT_009", "HV_OPT_010", "HV_OPT_011",
]


def sha256(p: Path) -> str:
    return hashlib.sha256(p.read_bytes()).hexdigest()


def blender_version(blender: Path) -> str:
    out = subprocess.run([str(blender), "-b", "--factory-startup", "--version"], capture_output=True, text=True,
                         timeout=120).stdout
    m = re.search(r"Blender (\d+\.\d+\.\d+)", out)
    if not m:
        raise SystemExit(f"Could not determine Blender version from {blender}")
    return m.group(1)


def inputs_hash(script: Path, version: str) -> str:
    return hashlib.sha256((sha256(script) + sha256(LIB) + version).encode()).hexdigest()


def up_to_date(asset_id: str, script: Path, version: str) -> bool:
    meta = ART / asset_id / "metadata.json"
    if not meta.exists():
        return False
    try:
        m = json.loads(meta.read_text(encoding="utf-8"))
    except json.JSONDecodeError:
        return False
    if m.get("generator", {}).get("build_inputs_sha256") != inputs_hash(script, version):
        return False
    if not m.get("validation", {}).get("passed"):
        return False
    return all((REPO / f["path"]).exists() for f in m.get("files", []))


def scrub(text: str) -> str:
    """Never let absolute local paths reach a committed report."""
    for token, label in ((str(REPO), "<repo>"), (str(REPO).replace("\\", "/"), "<repo>"),
                         (str(Path.home()), "<home>"), (str(Path.home()).replace("\\", "/"), "<home>")):
        text = text.replace(token, label)
    return text


def build_one(asset_id: str, script: Path, blender: Path, extra: list[str], log_dir: Path) -> dict:
    cmd = [str(blender), "-b", "--factory-startup", "--python-exit-code", "1", "-P", str(script), "--", *extra]
    t = time.time()
    proc = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace", cwd=str(REPO))
    secs = round(time.time() - t, 1)
    log = log_dir / f"{asset_id}.log"
    log.write_text(proc.stdout + "\n--- stderr ---\n" + proc.stderr, encoding="utf-8")
    res = {"asset_id": asset_id, "exit_code": proc.returncode, "seconds": secs, "log": log.name}
    if proc.returncode != 0:
        tail = [l for l in proc.stdout.splitlines() if l.startswith("[hv]")][-15:]
        res["log_tail"] = [scrub(l) for l in tail]
    return res


def summarise(asset_id: str) -> dict:
    d = ART / asset_id
    out = {"asset_id": asset_id}
    try:
        meta = json.loads((d / "metadata.json").read_text(encoding="utf-8"))
        val = json.loads((d / "validation.json").read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as e:
        out["error"] = f"report missing: {type(e).__name__}"
        return out
    out.update({
        "asset_name": meta.get("asset_name"),
        "passed": val.get("passed"),
        "gates_passed": sum(g["passed"] for g in val["gates"]),
        "gates_total": len(val["gates"]),
        "failed_hard_gates": [g["id"] for g in val["gates"] if g["hard"] and not g["passed"]],
        "warnings": [g["id"] for g in val["gates"] if not g["hard"] and not g["passed"]],
        "dimensions_m": meta.get("dimensions_m"),
        "triangles": meta.get("triangles"),
        "collision_hulls": meta.get("collision_hull_count"),
        "bytes": sum(f["bytes"] for f in meta.get("files", [])),
        "build_seconds": val.get("timings_s", {}).get("total_s"),
        "generated_utc": val.get("generated_utc"),
        "build_inputs_sha256": meta.get("generator", {}).get("build_inputs_sha256"),
    })
    return out


PROVENANCE_MD = REPO / "Documentation" / "Assets" / "ASSET_PROVENANCE.md"


def write_provenance(ids: list[str]) -> None:
    """Regenerate Documentation/Assets/ASSET_PROVENANCE.md from every asset's metadata.json."""
    rows, files_rows = [], []
    for i in ids:
        mp = ART / i / "metadata.json"
        if not mp.exists():
            rows.append(f"| {i} | (not built) | | | | | |")
            continue
        m = json.loads(mp.read_text(encoding="utf-8"))
        g = m["generator"]
        meshes = "<br>".join(f"`{k}`" for k in m.get("parts", {}))
        rows.append(f"| {i} | {m['asset_name']} | {meshes} | {m['source_type']} | {m['license_id']} | "
                    f"`{g['script']}`<br>sha256 `{g['script_sha256'][:16]}…` | "
                    f"{'PASS' if m['validation']['passed'] else 'FAIL'} ({m['date_verified_utc']}) |")
        for f in m.get("files", []):
            if f["path"].endswith((".fbx", ".glb", ".blend")):
                files_rows.append(f"| {i} | `{f['path']}` | {f['bytes']:,} | `{f['sha256'][:16]}…` |")
    lib_sha = sha256(LIB)
    text = f"""# Asset provenance (3D models)

Generated by `Tools/Blender/build_all.py` from each `Art/Models/<ASSET_ID>/metadata.json`; do not edit by hand.

Every asset below is **original**: built entirely by a Blender Python generator in `Tools/Blender/assets/` using the
shared library `Tools/Blender/hv_lib.py` (sha256 `{lib_sha[:16]}…`). No external models, textures, HDRIs, fonts or
marketplace content were downloaded or used (ADR-009, `DESIGN/ASSET_LICENSE_POLICY.md`). Markings are procedural
geometry (an original segmented numeral set), not font glyphs. No real manufacturer branding or product geometry was
referenced.

- Creator: HOLOSPHERE VIRTUAL project (procedural Blender script)
- Licence: `Project-Original` (project-owned; no third-party terms; attribution not required)
- Reproduce: `powershell -ExecutionPolicy Bypass -File Tools/Blender/build_assets.ps1 -Force`
- Each asset's `metadata.json` carries the full script/library SHA-256, Blender version, dates (UTC), file hashes and
  the asset manifest fields of `DATA/asset_manifest_template.json`; `validation.json` holds the gate results.

## Assets

| Asset ID | Name | Static meshes | Source | Licence | Generator | Validation |
|---|---|---|---|---|---|---|
{chr(10).join(rows)}

## Files (FBX / glTF / Blender source)

Binary files are stored with Git LFS (`.gitattributes`). Preview PNGs are listed in each `metadata.json`.

| Asset ID | File | Bytes | SHA-256 |
|---|---|---|---|
{chr(10).join(files_rows)}
"""
    PROVENANCE_MD.parent.mkdir(parents=True, exist_ok=True)
    PROVENANCE_MD.write_text(text, encoding="utf-8")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--blender", type=Path, default=Path(os.environ.get("HV_BLENDER", DEFAULT_BLENDER)))
    ap.add_argument("--only", default="", help="comma-separated asset ids")
    ap.add_argument("--force", action="store_true", help="rebuild even if inputs are unchanged")
    ap.add_argument("--jobs", type=int, default=1, help="parallel Blender processes (renders use all cores)")
    ap.add_argument("--no-previews", action="store_true")
    ap.add_argument("--samples", type=int, default=0)
    a = ap.parse_args()

    if not a.blender.exists():
        print(f"Blender not found: {a.blender} (set --blender or HV_BLENDER)", file=sys.stderr)
        return 2
    version = blender_version(a.blender)
    scripts = {p.stem.upper(): p for p in sorted((TOOLS / "assets").glob("hv_*.py"))}
    ids = [i for i in ORDER if i in scripts] + sorted(set(scripts) - set(ORDER))
    if a.only:
        wanted = [s.strip().upper() for s in a.only.split(",") if s.strip()]
        unknown = [w for w in wanted if w not in scripts]
        if unknown:
            print(f"Unknown asset ids: {unknown}", file=sys.stderr)
            return 2
        ids = [i for i in ids if i in wanted]
    extra = []
    if a.no_previews:
        extra.append("--no-previews")
    if a.samples:
        extra += ["--samples", str(a.samples)]

    log_dir = Path(tempfile.gettempdir()) / "hv_blender_logs"
    log_dir.mkdir(parents=True, exist_ok=True)
    started = time.time()
    todo, skipped = [], []
    for i in ids:
        (skipped if (not a.force and up_to_date(i, scripts[i], version)) else todo).append(i)
    for i in skipped:
        print(f"[skip] {i}: inputs unchanged and last validation passed")
    runs = {}
    with cf.ThreadPoolExecutor(max_workers=max(1, a.jobs)) as ex:
        futs = {ex.submit(build_one, i, scripts[i], a.blender, extra, log_dir): i for i in todo}
        for f in cf.as_completed(futs):
            r = f.result()
            runs[r["asset_id"]] = r
            print(f"[{'ok' if r['exit_code'] == 0 else 'FAIL'}] {r['asset_id']} ({r['seconds']} s)")

    assets = []
    for i in ids:
        s = summarise(i)
        s["built_this_run"] = i in runs
        if i in runs:
            s["run"] = runs[i]
        assets.append(s)
    total_bytes = sum(p.stat().st_size for p in ART.rglob("*") if p.is_file())
    report = {
        "generated_utc": datetime.datetime.now(datetime.timezone.utc).replace(microsecond=0).isoformat().replace("+00:00", "Z"),
        "blender_version": version,
        "library_sha256": sha256(LIB),
        "wall_clock_seconds": round(time.time() - started, 1),
        "built": sorted(runs), "skipped": skipped,
        "all_passed": all(s.get("passed") for s in assets),
        "art_models_total_bytes": total_bytes,
        "assets": assets,
        "logs": "Per-asset Blender logs are written to %TEMP%/hv_blender_logs (not committed).",
    }
    (ART / "build_report.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    write_provenance([i for i in ORDER if i in scripts] + sorted(set(scripts) - set(ORDER)))
    print(f"\n{sum(1 for s in assets if s.get('passed'))}/{len(assets)} assets passed; "
          f"Art/Models = {total_bytes / 1e6:.1f} MB; wall clock {report['wall_clock_seconds']} s")
    return 0 if report["all_passed"] else 1


if __name__ == "__main__":
    sys.exit(main())
