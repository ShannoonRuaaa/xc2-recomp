# Unfinished XC2 work backup

Source-only checkpoint requested by the workspace owner on November 30, 2026, before taking a break.
This branch preserves work in progress. It is not a release, an upstream pull request, or a claim that the
candidates are ready to merge. The broader project goal is paused.

The branch starts from upstream `9a78a46ff2848399e5f30aa4764faaacabd45cf3` (0.1.14). Its production source
stays at that revision; the unfinished changes are stored separately as restorable patches in this folder.
No game content, generated game code, keys, saves, compiled binaries, shader caches, captures, or private
diagnostic dumps are included. Original profiles and evidence remain in the local workspace.

## What is preserved

`manifest.json` records the exact base commit, original branch/commit where applicable, SHA-256, and patch
path for each snapshot. Some snapshots deliberately overlap: restore one candidate or integration at a time.

| Patch group | Contents and status |
| --- | --- |
| `source-xc2-memory-integration` | Combined optional Windows lazy heap, bounded idle snapshot cache, available-memory build scheduling, overlapping shadow write-back candidate, custom resolution editor, monitor pacing candidate, and build-tool integration. Experimental; see limits below. |
| `source-xc2-totk-memory`, `source-xc2-snapshot-cache`, `source-xc2-memory-jobs` | Individual memory experiments, retained alongside the newer combined integration. The combined integration includes later recorder fixes; do not assume the earlier individual snapshots are the final versions. |
| `source-xc2-display-review`, `source-xc2-vrr-pacing` | Aspect-ratio regression checks, custom resolution editor, and monitor-period pacing margin work. Physical ultrawide and VRR activation remain unverified. |
| `review-xc2-archiver` | Focused staged candidate for LLVM/GNU runtime archiver selection and failure handling. Prior Windows/Linux regression and native archive builds passed. |
| `review-xc2-draw-stats` | Focused staged candidate counting nonempty replay draws that record no Vulkan draw. Prior native regression failed on baseline and passed with the fix. This is not a measure of pixel correctness. |
| `review-xc2-shader-stats` | Focused staged candidate connecting shader failures to the summary using the actual atomic producer. Prior Windows/Linux fixtures and native producer regression passed. |
| `uncommitted-xc2-playstation-prompts` | Uncommitted controller prompt/remapping work, including its new fixtures. No claim that issue #258 is fully fixed or visually verified. |
| `source-quest4-*` | Earlier translator selection, portable DLC paths, and shadow write-back snapshots. Retained for recovery, with no new completion claim. |
| `branch-*`, `detached-*` | Local branch and detached integration snapshots whose commits were not fully contained in current upstream main. Some are superseded historical alternatives. |
| `preserved-packaging-edits` | Root packaging edits and test saved before the workspace update. Current upstream already contains newer packaging fixes; retained for recovery only. |
| `source-xc2-present-modes` | Historical source snapshot for the present-mode enumeration fix. That fix was already merged upstream in PR #271. |

## Restore a candidate

Read its entry in `manifest.json`, then create a new branch at that entry's `base` commit and apply the patch.
For example, from a clone containing this backup branch:

```sh
# Export the selected patch outside the checkout before switching branches.
git show HEAD:wip/2026-11-30/patches/review-xc2-archiver.patch > ../xc2-archiver.patch
git switch -c codex/resume-runtime-archiver 30d199c3f1d719cdab5385b02b08fcb992d234a2
git apply --check ../xc2-archiver.patch
git apply --index ../xc2-archiver.patch
python tools/check_content.py --staged
```

Use the manifest's base rather than assuming every patch uses the example base. Review the diff and run the
relevant tests before committing or rebasing onto newer upstream. A source snapshot is a complete alternative
to the other snapshots, not a sequence of patches to apply together. Applying to the documented base preserves
the old state; it does not resolve conflicts with newer upstream changes.

## Validation and unresolved limits

Before this backup, the combined runtime compiled on Windows and Ubuntu WSL2 and passed the existing
x86-64-v2 instruction checks. A complete Windows game executable and a complete Linux executable linked.
The Linux game build did not include a Linux shader translator, so rendered Linux gameplay was not established.

The optional lazy heap remains off by default. In short paired Windows opening-battle tests, lazy commitment
reduced process commit by about 1.35 GiB, but resident memory did not decrease. No FPS improvement or sustained
combat stability was established. One paired tutorial capture had missing text with the lazy option; causality
was not established, and a separate historical text-rendering defect also remains unresolved. Keep it experimental.

Prior focused checks covered four native heap cases (including the recorder interaction), eleven snapshot-cache
scenarios, fourteen overlapping write-back scenarios, three capture-lifetime cases, and build-memory tests.
The shadow write-back candidate does not establish that the entirety of issue #115 is solved.

The monitor checks did not identify a verified VRR display. Present mode names, Windows tearing support, and
a pacing margin do not prove active FreeSync/G-SYNC/VRR. No universal hardware compatibility is claimed.

The requested NPC dialogue bubble size/position fix is still unresolved; there is no verified implementation
to restore. The oversized bubble was also observed with an actual 1280x720 game output, so a pending higher
resolution setting alone does not explain it. The temporary silent comparison was launched with audio disabled;
a later launch removed that override, but audible output was not independently confirmed. Preserve the newest
local copied profile when resuming; do not replace it with an older backup.

Issue #229 combat work and issue #230 language/audio/controller behavior are not marked solved by this checkpoint.
No further gameplay or broad goal work was performed to create this backup.

All new backup files pass the repository's staged content guard. The source-folder patches were checked for
applicability against their documented base. This backup does not rerun the historical gameplay experiments.
