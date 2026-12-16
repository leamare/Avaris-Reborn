#!/usr/bin/env python3
import argparse
import json
import subprocess
from pathlib import Path


def git(repository, *arguments):
    return subprocess.run(
        ["git", "-C", str(repository), *arguments],
        check=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    ).stdout


def main():
    parser = argparse.ArgumentParser(description="Export the Avaris-Modern patch set")
    parser.add_argument("--modern", required=True, type=Path)
    arguments = parser.parse_args()
    root = Path(__file__).resolve().parent
    modern = arguments.modern.resolve(strict=True)
    baseline = (root / "BASE_COMMIT").read_text(encoding="ascii").strip()
    if git(modern, "status", "--porcelain", "--untracked-files=no"):
        raise RuntimeError("Avaris-Modern has uncommitted tracked changes")
    subprocess.run(
        ["git", "-C", str(modern), "merge-base", "--is-ancestor", baseline, "HEAD"],
        check=True,
    )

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
    ]
    revision = f"{baseline}..HEAD"
    with (root / "patches" / "avaris-modern.patch").open("wb") as patch:
        subprocess.run(
            [*common, "--diff-filter=AMR", revision],
            check=True,
            stdout=patch,
        )

    deleted = git(modern, "diff", "--diff-filter=D", "--name-only", "-z", revision)
    paths = sorted(
        path.decode("utf-8", errors="surrogateescape")
        for path in deleted.split(b"\0")
        if path
    )
    (root / "DELETED_FILES.json").write_text(
        json.dumps(paths, ensure_ascii=True, indent=2) + "\n",
        encoding="utf-8",
    )
    tree = git(modern, "rev-parse", "HEAD^{tree}").decode("ascii").strip()
    (root / "MODERN_TREE").write_text(tree + "\n", encoding="ascii")
    print(f"Exported {tree}: {len(paths)} deleted paths")


if __name__ == "__main__":
    main()
