# HOLOSPHERE VIRTUAL

A fully virtual holography engineering, creation and research platform built in Unreal Engine 5:

- an **engineering workbench** for arranging simulated optical components,
- a **hologram studio** for computer-generated holography (CGH),
- a **research simulator** for geometric and scalar wave optics,

presented through a professional desktop interface and an immersive virtual research lab.

Scientific results and cinematic presentation are kept strictly separate. Every solver documents its assumptions, units, sampling, numerical error and validation status.

## Status
**Milestone 00 (environment and repository audit) is complete**: see [`Documentation/Audit/MILESTONE_00_AUDIT.md`](Documentation/Audit/MILESTONE_00_AUDIT.md). Implementation starts with Milestone 01 after review.

## Repository layout
| Path | Contents |
|---|---|
| `HOLOSPHERE_VIRTUAL_CLAUDE_CODE_PACKAGE/` | The original product and technical specification (start with `README_FIRST.md`) |
| `Documentation/` | Audit reports, architecture decisions, user documentation |
| `Tools/Validation/` | Toolchain probe and validation utilities |
| `Tools/GitSync/` | Automatic repository sync script |
| `ClaudeSessions/` | Development session transcripts (Claude Code), personal identifiers redacted |
| `CLAUDE.md` | Persistent instructions for the Claude Code implementation agent |

## Toolchain
Unreal Engine 5.8.3 · Visual Studio 2022 Build Tools (MSVC 14.44) · Windows SDK 10.0.22621 · Blender 5.3 · Git LFS
