"""Builds Plugins/HoloSphere/Resources/Data/asset_registry.json from the asset manifests (ADR-009, LICENSES policy).

Sources: Art/Models/*/metadata.json (Blender-generated models), Art/Audio/audio_manifest.json (synthesised audio) and
the embedded third-party data listed below. Fails (exit 1) when a record violates the licence policy, so a release
build cannot ship an unverified asset.

Usage: python -I Tools/Validation/build_asset_registry.py
"""
import glob
import json
import os
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ALLOWED = {"Project-Original", "CC0-1.0", "CC-BY-4.0", "CC-BY-3.0"}

# Third-party data embedded in source code (not files). Recorded so ThirdPartyNotices lists them.
EMBEDDED = [
    {
        "asset_id": "HV_DATA_COLORMAP_VIRIDIS_INFERNO",
        "asset_name": "Viridis and Inferno colour-map anchor values (17 samples each)",
        "asset_type": "other",
        "source_type": "external",
        "source_url": "https://bids.github.io/colormap/",
        "creator": "Stefan van der Walt, Nathaniel J. Smith (matplotlib viridis/inferno)",
        "license_id": "CC0-1.0",
        "license_url": "https://creativecommons.org/publicdomain/zero/1.0/",
        "attribution_required": False,
        "attribution_text": "Viridis and Inferno colour maps by Stefan van der Walt and Nathaniel J. Smith (CC0).",
        "date_verified_utc": "2026-12-01T00:00:00Z",
        "local_source_file": "Plugins/HoloSphere/Source/HoloVisualization/Private/Science/HoloColormaps.cpp",
        "ue_asset_path": "",
        "verification_notes": "Values sampled from matplotlib 3.11 at 17 evenly spaced points.",
    },
    {
        "asset_id": "HV_DATA_COLORMAP_CIVIDIS",
        "asset_name": "Cividis colour-map anchor values (17 samples)",
        "asset_type": "other",
        "source_type": "external",
        "source_url": "https://doi.org/10.1371/journal.pone.0199239",
        "creator": "Jamie R. Nunez, Christopher R. Anderton, Ryan S. Renslow",
        "license_id": "CC-BY-4.0",
        "license_url": "https://creativecommons.org/licenses/by/4.0/",
        "attribution_required": True,
        "attribution_text": "Cividis colour map: Nunez JR, Anderton CR, Renslow RS (2018), Optimizing colormaps with consideration for color vision deficiency to enable accurate interpretation of scientific data, PLoS ONE 13(7): e0199239.",
        "date_verified_utc": "2026-12-01T00:00:00Z",
        "local_source_file": "Plugins/HoloSphere/Source/HoloVisualization/Private/Science/HoloColormaps.cpp",
        "ue_asset_path": "",
        "verification_notes": "Open-access publication (CC BY 4.0). Re-check the colour-map data licence before commercial release.",
    },
]


def model_records():
    out = []
    for path in sorted(glob.glob(os.path.join(ROOT, "Art", "Models", "*", "metadata.json"))):
        with open(path, "r", encoding="utf-8") as f:
            m = json.load(f)
        out.append({
            "asset_id": m.get("asset_id", ""),
            "asset_name": m.get("asset_name", m.get("name", "")),
            "asset_type": m.get("asset_type", "3d_model"),
            "source_type": m.get("source_type", "original"),
            "source_url": m.get("source_url", ""),
            "creator": m.get("creator", ""),
            "license_id": m.get("license_id", ""),
            "license_url": m.get("license_url", ""),
            "attribution_required": bool(m.get("attribution_required", False)),
            "attribution_text": m.get("attribution_text", ""),
            "date_verified_utc": m.get("date_verified_utc", ""),
            "local_source_file": m.get("local_source_file", ""),
            "ue_asset_path": m.get("ue_asset_path", ""),
            "caption_or_transcript": "",
            "verification_notes": m.get("verification_notes", ""),
        })
    return out


def audio_records():
    path = os.path.join(ROOT, "Art", "Audio", "audio_manifest.json")
    if not os.path.exists(path):
        return []
    with open(path, "r", encoding="utf-8") as f:
        data = json.load(f)
    out = []
    for a in data.get("assets", []):
        category = {"ambience": "Ambience", "equipment": "Equipment", "ui": "UI", "music": "Music"}.get(a.get("category", ""), "UI")
        out.append({
            "asset_id": a.get("asset_id", ""),
            "asset_name": a.get("name", ""),
            "asset_type": "audio",
            "source_type": "original",
            "source_url": a.get("source_url", ""),
            "creator": a.get("creator", ""),
            "license_id": a.get("license_id", ""),
            "license_url": a.get("license_url", ""),
            "attribution_required": False,
            "attribution_text": a.get("attribution_text", ""),
            "date_verified_utc": a.get("date_verified_utc", ""),
            "local_source_file": a.get("local_file", ""),
            "ue_asset_path": "/Game/Audio/%s/%s" % (category, a.get("asset_id", "")),
            "caption_or_transcript": a.get("caption_or_transcript", ""),
            "verification_notes": a.get("loudness_notes", ""),
        })
    return out


def write_notices(records):
    """ThirdPartyNotices.md (LICENSES/THIRD_PARTY_ASSET_POLICY.md), shipped in the package root."""
    lines = ["# Third-Party Notices - HOLOSPHERE VIRTUAL", "",
             "Generated by Tools/Validation/build_asset_registry.py from the asset manifests. Do not edit by hand.", "",
             "## Software", "",
             "- Unreal Engine (c) Epic Games, Inc. Used under the Unreal Engine End User License Agreement. Unreal Engine's own third-party notices are installed with the engine (Engine/Source/ThirdParty).",
             "- The FFT, wave-optics, ray-tracing, CGH and display-research code is original to this project (no third-party numerical libraries).", "",
             "## Embedded data with attribution", ""]
    for r in records:
        if r["source_type"] == "external":
            lines.append("- **%s** (%s) - %s, licence %s (%s). %s" % (r["asset_name"], r["asset_id"], r["creator"], r["license_id"], r["license_url"], r["attribution_text"]))
    lines += ["", "## Original assets", "",
              "All 3D models (Art/Models, generated by Tools/Blender) and all sounds (Art/Audio, synthesised by Tools/Audio) are original works of the HOLOSPHERE VIRTUAL project (licence id Project-Original). No external models, textures, sounds or voices are included.", "",
              "| Asset ID | Name | Type | Creator |", "|---|---|---|---|"]
    for r in records:
        if r["source_type"] == "original":
            lines.append("| %s | %s | %s | %s |" % (r["asset_id"], r["asset_name"], r["asset_type"], r["creator"]))
    with open(os.path.join(ROOT, "ThirdPartyNotices.md"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")


def main():
    records = model_records() + audio_records() + EMBEDDED
    problems = []
    ids = set()
    for r in records:
        if r["asset_id"] in ids:
            problems.append("duplicate id " + r["asset_id"])
        ids.add(r["asset_id"])
        if r["license_id"] not in ALLOWED:
            problems.append("%s: licence %r not allowed" % (r["asset_id"], r["license_id"]))
        if r["license_id"].startswith("CC-BY") and not r["attribution_text"]:
            problems.append("%s: CC BY without attribution" % r["asset_id"])
        if not r["date_verified_utc"]:
            problems.append("%s: no verification date" % r["asset_id"])
    out = os.path.join(ROOT, "Plugins", "HoloSphere", "Resources", "Data", "asset_registry.json")
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        json.dump({"schema_version": "1.0.0", "generated_by": "Tools/Validation/build_asset_registry.py", "assets": records}, f, indent=2)
        f.write("\n")
    print("%d records written to %s" % (len(records), os.path.relpath(out, ROOT)))
    write_notices(records)
    if problems:
        print("LICENCE POLICY VIOLATIONS:\n  " + "\n  ".join(problems))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
