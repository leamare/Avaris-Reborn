#!/usr/bin/env python3
import argparse
import json
import re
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
    patches = sorted((root / "patches").glob("*.patch"))
    if len(patches) != 1:
        raise RuntimeError("expected one cumulative patch in patches/")
    for value, name in ((baseline, "BASE_COMMIT"), (expected_tree, "MODERN_TREE")):
        if not re.fullmatch(r"[0-9a-f]{40}", value):
            raise RuntimeError(f"invalid {name}")

    deleted_paths = json.loads((root / "DELETED_FILES.json").read_text(encoding="utf-8"))
    if not isinstance(deleted_paths, list):
        raise RuntimeError("DELETED_FILES.json must contain a list")
    for deleted_path in deleted_paths:
        if not isinstance(deleted_path, str):
            raise RuntimeError("DELETED_FILES.json paths must be strings")
        path = Path(deleted_path)
        if (
            not deleted_path
            or path.is_absolute()
            or ".." in path.parts
            or ".git" in path.parts
        ):
            raise RuntimeError("unsafe path in DELETED_FILES.json")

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

    run(["git", "-C", str(target), "apply", "--check", "--index", str(patches[0])])
    run(["git", "-C", str(target), "apply", "--index", str(patches[0])])
    if deleted_paths:
        run(["git", "-C", str(target), "rm", "--quiet", "--", *deleted_paths])
    actual_tree = git(target, "write-tree")
    if actual_tree != expected_tree:
        raise RuntimeError(f"patched tree {actual_tree} does not match Avaris-Modern {expected_tree}")

    print(f"Patched source: {target}")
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
