#!/usr/bin/env python3
import argparse
import json
import os
import re
import shutil
import subprocess
import tempfile
from pathlib import Path


def git(repository, *arguments):
    return subprocess.run(
        ["git", "-C", str(repository), *arguments],
        check=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    ).stdout


def with_originals(modern, original, directory):
    """Checks out a commit of Avaris-Modern together with the files that are still original.

    Those lie outside of Avaris-Modern, in a repository of their own. They come back to src/<module> here, so that
    each of them can be compared with the file that it was. Returns their paths too.
    """
    if git(original, "status", "--porcelain"):
        raise RuntimeError(f"{original} has uncommitted changes")
    ours = set(git(modern, "ls-tree", "-r", "-z", "--name-only", "HEAD").decode("utf-8").split("\0"))
    environment = {**os.environ, "GIT_INDEX_FILE": str(Path(directory, "index"))}
    entries, paths = [], []
    for record in git(original, "ls-files", "-s", "-z").decode("utf-8").split("\0"):
        if not record or record.endswith(("\tREADME.md", "\t.gitattributes")):
            continue
        mode, value = record.split()[0], record.split("\t", 1)[1]
        path = "src/" + relative_path(value).as_posix()
        if path in ours:
            raise RuntimeError(f"{path} is in Avaris-Modern and among the originals")
        paths.append(path)
        entries.append((mode, original / value, path))
    blobs = subprocess.run(
        ["git", "-C", str(modern), "hash-object", "-w", "--no-filters", "--stdin-paths"],
        check=True, input="\n".join(str(source) for _, source, _ in entries), text=True, stdout=subprocess.PIPE,
    ).stdout.split()
    listing = "".join(f"{mode} {blob}\t{path}\0" for (mode, _, path), blob in zip(entries, blobs))

    def run(*arguments, **options):
        result = subprocess.run(
            ["git", "-C", str(modern), *arguments], check=True, text=True, stdout=subprocess.PIPE, env=environment, **options
        )
        return result.stdout.strip()

    run("read-tree", "HEAD")
    run("update-index", "-z", "--index-info", input=listing)
    commit = run("-c", "commit.gpgsign=false", "commit-tree", run("write-tree"), "-p", "HEAD", "-m", "with originals")
    checkout = Path(directory, "checkout")
    git(modern, "worktree", "add", "--quiet", "--detach", str(checkout), commit)
    return checkout, sorted(paths)


def relative_path(value):
    path = Path(value)
    if not value or path.is_absolute() or ".." in path.parts or ".git" in path.parts:
        raise RuntimeError(f"unsafe repository path: {value!r}")
    return path


def changes(repository, revision):
    tokens = git(
        repository,
        "diff",
        "--raw",
        "-z",
        "--no-abbrev",
        "--find-renames",
        "-l10000",
        revision,
    ).split(b"\0")
    index = 0
    while index < len(tokens) and tokens[index]:
        metadata = tokens[index].decode("ascii").split()
        index += 1
        if not metadata[0].startswith(":") or len(metadata) < 5:
            raise RuntimeError(f"unexpected git raw record: {metadata!r}")
        old_mode, new_mode, status = metadata[0][1:], metadata[1], metadata[-1]
        if status.startswith("R"):
            old_path = tokens[index].decode("utf-8", errors="surrogateescape")
            new_path = tokens[index + 1].decode("utf-8", errors="surrogateescape")
            index += 2
            yield status, old_path, new_path, old_mode, new_mode
        else:
            path = tokens[index].decode("utf-8", errors="surrogateescape")
            index += 1
            yield status, path, path, old_mode, new_mode


# Configuration files are easier to read and to edit as a whole.
WHOLE_FILES = {"src/Game/Config/Default.ini", "src/Game/Config/DefUser.ini"}


def is_rewritten(new_path, old_content, new_content):
    """True for a source file that is exported as a new file, because a diff would quote the original.

    These are files that have less than half of their lines from the original, files in which less than half
    of the original is left, the class headers of modules with the new native binding, and open libraries.
    An original with small changes always stays a diff.
    """
    if b"\0" in old_content or b"\0" in new_content:
        return False
    if new_path in WHOLE_FILES or new_path.startswith("src/ThirdParty/"):
        return True
    if new_path.endswith("Classes.h") and b'#include "NativeBinding.h"' in new_content:
        return True

    def lines(content):
        stripped = (b"".join(line.split()) for line in content.splitlines())
        return [line for line in stripped if len(line) > 12]

    def is_minor_part(part, whole):
        known = set(whole)
        return bool(part) and sum(line in known for line in part) * 2 < len(part)

    original, current = lines(old_content), lines(new_content)
    return is_minor_part(current, original) or is_minor_part(original, current)


# A diff would quote every line that it deletes. Longer passages are cut out by their line numbers instead.
CUT_LINES = 12


def long_cuts(old_content, new_content):
    """The passages of the original that are gone, as pairs of the first line (from 1) and the number of lines."""
    if b"\0" in old_content or b"\0" in new_content:
        return []
    with tempfile.TemporaryDirectory() as directory:
        old, new = Path(directory, "old"), Path(directory, "new")
        old.write_bytes(old_content)
        new.write_bytes(new_content)
        result = subprocess.run(
            ["git", "diff", "--no-index", "--text", "-U0", "old", "new"],
            cwd=directory,
            stdout=subprocess.PIPE,
        ).stdout
    hunks = re.findall(rb"^@@ -(\d+)(?:,(\d+))? \+", result, re.MULTILINE)
    cuts = [(int(first), int(count or 1)) for first, count in hunks]
    return [(first, count) for first, count in cuts if count >= CUT_LINES]


def cut_lines(content, cuts):
    lines = content.split(b"\n")
    for first, count in reversed(cuts):
        del lines[first - 1 : first - 1 + count]
    return b"\n".join(lines)


def main():
    parser = argparse.ArgumentParser(description="Export the Avaris-Modern patch set")
    parser.add_argument("--modern", required=True, type=Path)
    parser.add_argument("--original", type=Path, help="Files that are still original (default: Original in --modern)")
    arguments = parser.parse_args()
    modern = arguments.modern.resolve(strict=True)
    original = (arguments.original or modern / "Original").resolve(strict=True)
    with tempfile.TemporaryDirectory(prefix="avaris-export-") as directory:
        try:
            export(modern, original, directory)
        finally:
            subprocess.run(
                ["git", "-C", str(modern), "worktree", "remove", "--force", str(Path(directory, "checkout"))],
                stderr=subprocess.DEVNULL,
            )


def export(modern, original_files, directory):
    root = Path(__file__).resolve().parent
    baseline = (root / "BASE_COMMIT").read_text(encoding="ascii").strip()
    if git(modern, "status", "--porcelain", "--untracked-files=no"):
        raise RuntimeError("Avaris-Modern has uncommitted tracked changes")
    subprocess.run(
        ["git", "-C", str(modern), "merge-base", "--is-ancestor", baseline, "HEAD"],
        check=True,
    )
    modern, originals = with_originals(modern, original_files, directory)
    # Only their changes are exported, however little is left of them.
    still_original = set(originals)

    patches_root = root / "patches"
    files_root = root / "files"
    for generated in (patches_root, files_root):
        if generated.exists():
            shutil.rmtree(generated)
        generated.mkdir(parents=True)

    common = [
        "git",
        "-c",
        "diff.renames=true",
        "-c",
        "diff.renameLimit=10000",
        "-C",
        str(modern),
        "diff",
        "--binary",
        "--full-index",
        "--find-renames",
        "-l10000",
        "--diff-filter=AMR",
    ]
    revision = f"{baseline}..HEAD"
    all_changes = list(changes(modern, revision))
    deleted_originals = {
        old_value for status, old_value, _, _, _ in all_changes if status == "D"
    }
    moved_originals = {}
    for status, _, new_value, _, _ in all_changes:
        if status != "A" or not new_value.startswith("src/"):
            continue
        original = "Avaris-UC2004/" + new_value.removeprefix("src/")
        if original in deleted_originals:
            moved_originals[new_value] = original
    def write_diff(old_value, new_value):
        destination = patches_root / new_value
        destination = destination.with_name(destination.name + ".diff")
        destination.parent.mkdir(parents=True, exist_ok=True)
        with destination.open("wb") as output:
            subprocess.run(
                [*common, revision, "--", old_value, new_value],
                check=True,
                stdout=output,
            )
        if destination.stat().st_size == 0:
            raise RuntimeError(f"empty per-file diff for {new_value}")

    def write_content_diff(old_value, new_value, cuts=()):
        original = cut_lines(git(modern, "show", f"{baseline}:{old_value}"), cuts)
        if cuts and original == (modern / new_value).read_bytes():
            return False
        with tempfile.TemporaryDirectory() as directory:
            temporary = Path(directory)
            for prefix, content, revision, path_value in (
                ("a", original, baseline, old_value),
                ("b", (modern / new_value).read_bytes(), "HEAD", new_value),
            ):
                path = temporary / prefix / new_value
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(content)
                mode = git(modern, "ls-tree", "-r", "--full-tree", revision, "--", path_value).decode("ascii").split()[0]
                path.chmod(int(mode, 8))
            result = subprocess.run(
                ["git", "diff", "--no-index", "--binary", "--full-index", f"a/{new_value}", f"b/{new_value}"],
                cwd=temporary,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
            )
        if result.returncode not in (0, 1):
            raise RuntimeError(result.stderr.decode("utf-8", errors="replace"))
        if result.returncode == 0:
            raise RuntimeError(f"empty moved-original diff for {new_value}")
        lines = result.stdout.splitlines(keepends=True)
        lines[0] = f"diff --git a/{new_value} b/{new_value}\n".encode()
        for index, line in enumerate(lines):
            if line.startswith(b"@@ "):
                break
            if line.startswith(b"--- "):
                lines[index] = f"--- a/{new_value}\n".encode()
            elif line.startswith(b"+++ "):
                lines[index] = f"+++ b/{new_value}\n".encode()
        destination = patches_root / new_value
        destination = destination.with_name(destination.name + ".diff")
        destination.parent.mkdir(parents=True, exist_ok=True)
        destination.write_bytes(b"".join(lines))
        return True

    def write_complete_file(path):
        source = modern / path
        if source.is_symlink() or not source.is_file():
            raise RuntimeError(f"new repository entries must be regular files: {path}")
        destination = files_root / path
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source, destination)

    renamed = []
    deleted = []
    cut = []
    patch_count = 0
    added_count = 0
    rewritten_count = 0
    for status, old_value, new_value, old_mode, new_mode in all_changes:
        old_path = relative_path(old_value)
        new_path = relative_path(new_value)
        if status == "D":
            if old_value not in moved_originals.values():
                deleted.append(old_value)
            continue
        original = moved_originals.get(new_value) if status == "A" else old_value
        if (
            original
            and original != new_value
            and status != "R100"
            and new_value not in still_original
            and is_rewritten(
                new_value, git(modern, "show", f"{baseline}:{original}"), (modern / new_path).read_bytes()
            )
        ):
            deleted.append(original)
            write_complete_file(new_path)
            rewritten_count += 1
            continue
        cuts = ()
        if original and status != "R100" and old_mode != "120000" and new_mode != "120000":
            cuts = long_cuts(git(modern, "show", f"{baseline}:{original}"), (modern / new_path).read_bytes())
        if cuts or (status == "A" and new_value in moved_originals):
            if original != new_value:
                renamed.append({"from": original, "to": new_value})
            cut += [{"path": new_value, "first": first, "count": count} for first, count in cuts]
            patch_count += write_content_diff(original, new_value, cuts)
            continue
        if status == "A":
            write_complete_file(new_path)
            added_count += 1
            continue
        if status == "R100" and old_mode == new_mode:
            renamed.append({"from": old_value, "to": new_value})
            continue
        if status.startswith("R") or status in ("M", "T"):
            write_diff(old_value, new_value)
            patch_count += 1
            continue
        raise RuntimeError(f"unsupported change status {status} for {new_value}")

    renamed.sort(key=lambda entry: (entry["from"], entry["to"]))
    deleted.sort()
    (root / "RENAMED_FILES.json").write_text(
        json.dumps(renamed, ensure_ascii=True, indent=2) + "\n", encoding="utf-8"
    )
    (root / "DELETED_FILES.json").write_text(
        json.dumps(deleted, ensure_ascii=True, indent=2) + "\n", encoding="utf-8"
    )
    # These leave the tree again at the end: what is not replaced yet lies in Original/, next to it.
    (root / "ORIGINAL_FILES.json").write_text(
        json.dumps(originals, ensure_ascii=True, indent=2) + "\n", encoding="utf-8"
    )
    entries = ",\n".join("  " + json.dumps(entry) for entry in cut)
    (root / "CUT_LINES.json").write_text(f"[\n{entries}\n]\n" if cut else "[]\n", encoding="utf-8")
    tree = git(modern, "rev-parse", "HEAD^{tree}").decode("ascii").strip()
    (root / "MODERN_TREE").write_text(tree + "\n", encoding="ascii")
    print(
        f"Exported {tree}: {patch_count} per-file diffs, {added_count} complete files, "
        f"{rewritten_count} rewritten files, "
        f"{len(renamed)} pure renames, {len(deleted)} deleted paths, {len(originals)} originals"
    )


if __name__ == "__main__":
    main()
