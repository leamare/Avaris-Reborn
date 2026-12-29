#!/usr/bin/env python3
import argparse
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path


def run(command, **kwargs):
    return subprocess.run(command, check=True, text=True, **kwargs)


def git(repository, *arguments):
    result = run(
        ["git", "-C", str(repository), *arguments],
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )
    return result.stdout.strip()


def validate_path(value):
    if not isinstance(value, str):
        raise RuntimeError("manifest paths must be strings")
    path = Path(value)
    if not value or path.is_absolute() or ".." in path.parts or ".git" in path.parts:
        raise RuntimeError(f"unsafe manifest path: {value!r}")
    return path


def read_manifest(root, name):
    value = json.loads((root / name).read_text(encoding="utf-8"))
    if not isinstance(value, list):
        raise RuntimeError(f"{name} must contain a list")
    return value


def parse_arguments():
    parser = argparse.ArgumentParser(
        description="Upgrade a pristine Avaris-UC2004 checkout to Avaris-Modern."
    )
    parser.add_argument("--source", required=True, type=Path, help="Pristine source repository")
    parser.add_argument("--output", type=Path, help="New repository to create; the source is not changed")
    parser.add_argument(
        "--in-place",
        action="store_true",
        help="Patch the source repository directly instead of creating an output copy",
    )
    arguments = parser.parse_args()
    if bool(arguments.output) == arguments.in_place:
        parser.error("choose exactly one of --output or --in-place")
    return arguments


def main():
    arguments = parse_arguments()
    root = Path(__file__).resolve().parent
    baseline = (root / "BASE_COMMIT").read_text(encoding="ascii").strip()
    expected_tree = (root / "MODERN_TREE").read_text(encoding="ascii").strip()
    patches = sorted(path for path in (root / "patches").rglob("*.diff") if path.is_file())
    files_root = root / "files"
    complete_files = sorted(path for path in files_root.rglob("*") if path.is_file()) if files_root.exists() else []
    if not patches and not complete_files:
        raise RuntimeError("no per-file diffs or complete files are present")
    for value, name in ((baseline, "BASE_COMMIT"), (expected_tree, "MODERN_TREE")):
        if not re.fullmatch(r"[0-9a-f]{40}", value):
            raise RuntimeError(f"invalid {name}")

    deleted_paths = read_manifest(root, "DELETED_FILES.json")
    for value in deleted_paths:
        validate_path(value)
    renamed_paths = read_manifest(root, "RENAMED_FILES.json")
    renames = []
    for entry in renamed_paths:
        if not isinstance(entry, dict) or set(entry) != {"from", "to"}:
            raise RuntimeError("RENAMED_FILES.json entries must contain only from/to")
        renames.append((validate_path(entry["from"]), validate_path(entry["to"])))

    cuts = {}
    for entry in read_manifest(root, "CUT_LINES.json"):
        if not isinstance(entry, dict) or set(entry) != {"path", "first", "count"}:
            raise RuntimeError("CUT_LINES.json entries must contain only path/first/count")
        cuts.setdefault(validate_path(entry["path"]), []).append((entry["first"], entry["count"]))

    originals = [validate_path(value) for value in read_manifest(root, "ORIGINAL_FILES.json")]
    if any(path.parts[0] != "src" for path in originals):
        raise RuntimeError("ORIGINAL_FILES.json must contain only paths in src")

    source = arguments.source.resolve(strict=True)
    if git(source, "rev-parse", "HEAD") != baseline:
        raise RuntimeError(f"source HEAD must be the pristine baseline {baseline}")
    if git(source, "status", "--porcelain", "--untracked-files=no"):
        raise RuntimeError("source has tracked changes; use a clean pristine checkout")

    if arguments.in_place:
        target = source
    else:
        target = arguments.output.resolve()
        if target.exists():
            raise RuntimeError(f"output already exists: {target}")
        if target == source or source in target.parents:
            raise RuntimeError("output must be outside the source repository")
        run(["git", "clone", "--no-local", "--quiet", "--", str(source), str(target)])

    for old_path, new_path in renames:
        old_value, new_value = old_path.as_posix(), new_path.as_posix()
        if not (target / old_path).is_file():
            raise RuntimeError(f"rename source is missing: {old_value}")
        if (target / new_path).exists():
            raise RuntimeError(f"rename destination already exists: {new_value}")
        (target / new_path).parent.mkdir(parents=True, exist_ok=True)
        run(["git", "-C", str(target), "mv", "--", old_value, new_value])

    # Longer passages that are gone are named by their line numbers, so that no diff has to quote them.
    for path, passages in cuts.items():
        lines = (target / path).read_bytes().split(b"\n")
        for first, count in sorted(passages, reverse=True):
            if not 1 <= first <= first + count - 1 <= len(lines):
                raise RuntimeError(f"cut outside of the file: {path.as_posix()}")
            del lines[first - 1 : first - 1 + count]
        (target / path).write_bytes(b"\n".join(lines))
        run(["git", "-C", str(target), "add", "--", path.as_posix()])

    for patch in patches:
        run(["git", "-C", str(target), "apply", "--check", "--index", str(patch)])
    for patch in patches:
        run(["git", "-C", str(target), "apply", "--index", str(patch)])

    for source_file in complete_files:
        relative = source_file.relative_to(files_root)
        validate_path(relative.as_posix())
        destination = target / relative
        if destination.exists():
            raise RuntimeError(f"complete-file destination already exists: {relative.as_posix()}")
        destination.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(source_file, destination)
        run(["git", "-C", str(target), "add", "--", relative.as_posix()])

    if deleted_paths:
        run(["git", "-C", str(target), "rm", "--quiet", "--", *deleted_paths])
    actual_tree = git(target, "write-tree")
    if actual_tree != expected_tree:
        raise RuntimeError(f"patched tree {actual_tree} does not match Avaris-Modern {expected_tree}")

    # What is not replaced yet does not belong to the new sources. The build takes it from Original/.
    for path in originals:
        destination = target / "Original" / path.relative_to("src")
        destination.parent.mkdir(parents=True, exist_ok=True)
        (target / path).rename(destination)
    if originals:
        run(
            ["git", "-C", str(target), "rm", "--quiet", "--cached", "--pathspec-from-file=-"],
            input="\n".join(f":(literal){path.as_posix()}" for path in originals),
        )
        for directory in sorted({target / parent for path in originals for parent in path.parents}, reverse=True):
            if directory != target and directory.is_dir() and not any(directory.iterdir()):
                directory.rmdir()

    print(f"Patched source: {target}")
    print(
        f"Applied {len(patches)} independent diffs, {len(complete_files)} complete files, "
        f"and {len(renames)} pure renames; {len(originals)} files are still original"
    )
    print(f"Verified Avaris-Modern tree: {actual_tree}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError) as error:
        print(f"error: {error}", file=sys.stderr)
        sys.exit(1)
    except subprocess.CalledProcessError as error:
        if error.stdout:
            print(error.stdout, file=sys.stderr)
        if error.stderr:
            print(error.stderr, file=sys.stderr)
        sys.exit(error.returncode)
