#!/usr/bin/env python3
"""Optional release gate for user-supplied documents (no novels in the repo).

Usage: python tests/corpus_release_gate.py --tidy path/to/tidy_cli
    --restore path/to/restore_output_cli document1.txt document2.txt

Runs the nine paragraph/blank combinations and both reconstruction modes
from each untouched source. Checks non-whitespace content, position maps
(via the CLIs), and exact same-mode/option repeat equality. Does not assume
a different mode should produce the same output. A nonzero exit means
the candidate is not verified, even if every ordinary fixture passed.
"""
import argparse
import concurrent.futures
import re
import subprocess
from pathlib import Path


def read_source(path):
    raw = path.read_bytes()
    if raw.startswith((b"\xff\xfe", b"\xfe\xff")):
        return raw.decode("utf-16").replace("\r\n", "\n").replace("\r", "\n")
    for encoding in ("utf-8-sig", "cp949"):
        try:
            return raw.decode(encoding).replace("\r\n", "\n").replace("\r", "\n")
        except UnicodeError:
            continue
    raise ValueError(f"Unknown encoding: {path}")


def solid(text):
    # Tidy deliberately removes the old DOS EOF marker.
    # Zero-width characters are not Python whitespace and remain checked.
    return re.sub(r"\s", "", text).rstrip("\x1a")


def whitespace_edges(text):
    pos = 0
    edges = {}
    for match in re.finditer(r"\s+|[^\s]+", text):
        token = match.group()
        if token.isspace():
            edges[pos] = token
        else:
            pos += len(token)
    return edges


def evaluate(job):
    name, source, mode, command = job
    try:
        def run(text):
            result = subprocess.run(command, input=text.encode("utf-8"),
                                    capture_output=True, check=True, timeout=300)
            return result.stdout.decode("utf-8")
        first = run(source)
        second = run(first)
        a, b = whitespace_edges(first), whitespace_edges(second)
        changes = sum(a.get(k, "") != b.get(k, "") for k in a.keys() | b.keys())
        preserved = solid(first) == solid(source) == solid(second)
        return name, mode, changes, preserved and first == second, preserved
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        return name, mode, str(exc), False, False


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tidy", type=Path, required=True)
    parser.add_argument("--restore", type=Path, required=True)
    parser.add_argument("--workers", type=int, default=4)
    parser.add_argument("documents", type=Path, nargs="+")
    args = parser.parse_args()
    tidy, restore = str(args.tidy.resolve()), str(args.restore.resolve())
    jobs = []
    for path in args.documents:
        src = read_source(path)
        for split, split_flags in ((0, ["--split0"]), (1, []), (2, ["--preserve"])):
            for blank in range(3):
                flags = split_flags + ([f"--blank{blank}"] if blank else [])
                jobs.append((path.name, src, f"tidy:{split}/{blank}",
                             [tidy, *flags, "--mapcheck"]))
        for mode in ("full", "smart"):
            jobs.append((path.name, src, f"restore:{mode}", [restore, mode]))
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.workers) as pool:
        rows = list(pool.map(evaluate, jobs))
    print("file\tmode\trepeat_boundary_changes\texact_repeat\tcontent_preserved")
    for row in rows:
        print(*row, sep="\t")
    passing = sum(row[3] for row in rows)
    print(f"Release gate: {passing}/{len(rows)} passed")
    return 0 if passing == len(rows) else 1


if __name__ == "__main__":
    raise SystemExit(main())
