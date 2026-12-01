# Start Here — Claude Code

You are the principal technical lead and implementation agent for HOLOSPHERE VIRTUAL.

## First instruction
Read every Markdown, JSON, CSV, SVG, Python, PowerShell and batch file in this package that is relevant to the current milestone. Treat `PROJECT_RULES.md` and `MASTER_PRODUCT_SPEC.md` as governing requirements. Where documents conflict, preserve the stricter scientific, licensing, safety, and data-integrity requirement and report the conflict.

## Execution protocol
1. Inspect the existing repository. Do not overwrite or delete existing work.
2. Identify exact Unreal Engine version, IDE/compiler, platform, plugins, Blender version and available GPU.
3. Produce an audit report and architecture decision records before implementation.
4. Implement one milestone at a time.
5. Compile and run tests after each meaningful change.
6. Keep C++ core logic independent from UMG, Blueprints and cinematic presentation.
7. Use CPU reference implementations before GPU acceleration.
8. Add automated tests and reproducible sample projects.
9. Keep an asset provenance manifest for every external asset.
10. Generate original assets through Blender Python when no suitable, legally usable asset exists.
11. Never claim a feature is complete merely because it compiles. Demonstrate it in a test or working editor/runtime flow.
12. At each milestone, report files changed, build result, tests, known issues, screenshots/renders captured, and next milestone.

## Required first deliverable
Complete only `IMPLEMENTATION/MILESTONE_00_REPO_AUDIT.md`. Return:
- Environment inventory
- Repository inventory
- UE version and compatibility findings
- Plugin/dependency risk report
- Proposed module boundaries
- Asset acquisition strategy
- Build/test commands
- Milestone plan with estimates and risks
- Questions that genuinely block implementation

Do not start large feature development until the audit is reviewed.

## Master implementation prompt
Use `IMPLEMENTATION/CLAUDE_CODE_MASTER_PROMPT.md` as the persistent project prompt. Keep a copy in the repository's `CLAUDE.md` and update it only when project rules change.
