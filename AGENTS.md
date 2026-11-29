# kairocopy for coding agents

Use `kairocopy-cli` (the window program, `kairocopy.exe`, is for people). With `--json` every command prints one JSON
document on stdout; progress goes to stderr. Exit codes: 0 done, 1 failed or stopped, 2 wrong usage. Errors:
`{"ok": false, "error": {"code", "message"}}`.

`copy` never deletes or moves a source file; `move` removes the sources as they arrive (below). There is no delete
command (the window program has F8: to the recycle bin). At the target it writes `<name>.kcpart` and renames it
when complete. A file already at the target is classed: the same (skipped), incomplete (copied again: smaller and the
start of the source, zeros where the end should be, or robocopy's 1980-01-01 mark), the same content with another time
(skipped; its time set to the source's when compared whole), a conflict (left alone unless `--conflict overwrite` or
`--conflict keep-both`, which writes `name（来自源）.ext`), older than the source (replaced), or only at the target (left
alone). Files of 64 MB or less are compared whole, larger ones in samples (`--strict`: whole).

| command | returns (`--json`) |
|---|---|
| `analyze <source>... --to <folder> [--important] [--strict]` | the plan: `all, to_copy, new, overwrite, incomplete, already_there, same_content, same_content_sampled, conflict, target_only, checked, not_important, online_only` (each `{files, bytes}`), `stale_parts`, `categories{photo, video, music, document, mail, chat, code, design, archive, other: {files, bytes, to_copy_files, to_copy_bytes}}`, `skipped_folders`, `free_bytes`, `target_is_hard_disk`, `unreadable_folders[]`, `conflict_samples[]`, `seconds` |
| `copy <source>... --to <folder> [--important] [--strict] [--conflict skip\|overwrite\|keep-both] [--verify] [--writers B,S]` | the plan, plus `ok, copied{files, bytes}, times_set, parts_removed, errors, in_use, stopped, disk_full, copy_seconds, mb_per_second, manifest, failed[{path, error}]` |
| `move <source>... --to <folder> [--important] [--strict] [--conflict skip\|overwrite\|keep-both]` | as `copy` (`copied.bytes`: bytes copied, 0 for a rename), plus `move, same_drive, remove_from_source{files, bytes}, renamed, already_there_removed, same_name_other_content, sources_removed, folders_removed` |
| `status <folder>` | `{folder, manifest, files, bytes, drive_files, drive_bytes, runs, last_run, unfinished?{run, sources, to, options, planned_files, copied_files}}` |

Each source (file or folder) lands in `<folder>` under its own name; a drive's root `C:\` lands as `<folder>\C`.
`--important` keeps the categories other than `other`. A file counts as already there when the target has it with the
same size and a modification time within 2 seconds.

`move`: on the same drive files are renamed (a source the target has nothing of yet is renamed whole); across drives
each file is copied, read back and compared (xxh3-128), and only then is the source removed. A file already at the
target: both are read whole; the same, the source is removed, else kept (`same_name_other_content`). Never removed: a
source the target turns out to be (the same file by another path), conflicts left alone, what `--important` leaves
out, cloud-only files, failures. A move has no rules (everything under a source goes, but `.kcpart` files). Source
folders left empty are removed and made at the target. Refused: a drive's root, a target inside a source, a source
moved to the folder it is in.

Before a large copy or any move: run `analyze` and tell the user what will be copied, how much is skipped, and whether
it fits; a move removes the sources, so ask the user first. Running the same `copy` or `move` again resumes it. Before
replacing conflicts, ask the user.
