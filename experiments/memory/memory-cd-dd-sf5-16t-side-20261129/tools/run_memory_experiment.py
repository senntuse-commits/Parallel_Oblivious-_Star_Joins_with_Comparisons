#!/usr/bin/env python3
"""Run the PosjCD or PosjDD enclave-memory experiment with auditable outputs.

Each workload/scheme/repetition is launched as a separate application process.
The instrumented application must support::

    --memory-profile --memory-scheme posjcd|posjdd|jtf-posjeq

and emit one CSV result row with the schema in ``RESULT_FIELDS`` below.
"""

from __future__ import annotations

import argparse
import csv
import datetime as dt
import hashlib
import json
import os
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
from typing import Iterable


WORKLOADS = {
    "q7": "CD1",
    "q18": "CD2",
    "q45": "CD3",
    "q83": "DD1",
    "q95": "DD2",
    "q81": "DD3",
}

QUERY_FAMILIES = {
    "q7": "PosjCD",
    "q18": "PosjCD",
    "q45": "PosjCD",
    "q83": "PosjDD",
    "q95": "PosjDD",
    "q81": "PosjDD",
}

SCHEMES = {
    "posjcd": "PosjCD",
    "posjdd": "PosjDD",
    "jtf-posjeq": "JTF-PosjEQ+Compact",
}

RESULT_FIELDS = [
    "scheme",
    "workload",
    "scale_factor",
    "threads",
    "repeat",
    "full_ms",
    "rows",
    "rows_check",
    "heap_entry_live_bytes",
    "heap_peak_live_bytes",
    "heap_peak_extra_bytes",
    "heap_end_live_bytes",
    "heap_allocation_count",
]

OUTPUT_FIELDS = [
    "run_id",
    "workload_label",
    "query",
    "requested_scheme",
    "replicate",
    "expected_rows",
    *RESULT_FIELDS,
    "raw_log",
    "raw_log_sha256",
]


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(8 * 1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def checked_text(command: list[str], cwd: Path) -> str:
    completed = subprocess.run(
        command,
        cwd=cwd,
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        check=False,
    )
    return completed.stdout.rstrip() + f"\n[exit_code={completed.returncode}]\n"


def capture_metadata(
    repo: Path, output_dir: Path, app: Path, enclave: Path
) -> None:
    commands = {
        "date": ["date", "--iso-8601=seconds"],
        "uname": ["uname", "-a"],
        "lscpu": ["lscpu"],
        "memory": ["free", "-b"],
        "gcc": ["gcc", "--version"],
        "cmake": ["cmake", "--version"],
        "sgx_packages": [
            "dpkg-query",
            "-W",
            "-f=${Package}\t${Version}\n",
            "libsgx-urts",
            "libsgx-enclave-common",
        ],
        "git_head": ["git", "rev-parse", "HEAD"],
        "git_status": ["git", "status", "--porcelain=v1"],
        "git_diff_stat": ["git", "diff", "--stat"],
    }
    metadata = {
        "repo": str(repo),
        "app": str(app),
        "enclave": str(enclave),
        "commands": {
            name: checked_text(command, repo) for name, command in commands.items()
        },
    }
    (output_dir / "environment.json").write_text(
        json.dumps(metadata, indent=2, sort_keys=True) + "\n", encoding="utf-8"
    )
    diff = subprocess.run(
        ["git", "diff", "--binary"],
        cwd=repo,
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        check=False,
    )
    (output_dir / "instrumentation.patch").write_bytes(diff.stdout)

    # ``git diff`` omits untracked instrumentation files.  Preserve every
    # dirty source path verbatim so the exact measured binary can be audited.
    status = subprocess.run(
        ["git", "status", "--porcelain=v1", "-z"],
        cwd=repo,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        check=True,
    ).stdout
    snapshot_root = output_dir / "source_snapshot"
    source_rows: list[dict[str, object]] = []
    entries = [item for item in status.decode("utf-8").split("\0") if item]
    index = 0
    while index < len(entries):
        entry = entries[index]
        code = entry[:2]
        rel = entry[3:]
        # Rename/copy records contain the destination in the next NUL field.
        if "R" in code or "C" in code:
            index += 1
            rel = entries[index]
        source = repo / rel
        if source.is_file():
            destination = snapshot_root / rel
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, destination)
            source_rows.append(
                {
                    "git_status": code,
                    "file": rel,
                    "size_bytes": source.stat().st_size,
                    "sha256": sha256_file(source),
                }
            )
        index += 1
    with (output_dir / "source_manifest.csv").open(
        "w", newline="", encoding="utf-8"
    ) as handle:
        writer = csv.DictWriter(
            handle,
            fieldnames=["git_status", "file", "size_bytes", "sha256"],
        )
        writer.writeheader()
        writer.writerows(source_rows)

    binary_rows = []
    candidates = [app, enclave]
    for path in candidates:
        if path.is_file():
            binary_rows.append(
                {
                    "file": str(path),
                    "size_bytes": path.stat().st_size,
                    "sha256": sha256_file(path),
                }
            )
    with (output_dir / "binary_manifest.csv").open(
        "w", newline="", encoding="utf-8"
    ) as handle:
        writer = csv.DictWriter(
            handle, fieldnames=["file", "size_bytes", "sha256"]
        )
        writer.writeheader()
        writer.writerows(binary_rows)


def projected_dir(repo: Path, query: str, scale: str) -> Path:
    scale_label = "sf_" + scale.replace(".", "p")
    projected_root = (
        "posjcd_projected"
        if QUERY_FAMILIES[query] == "PosjCD"
        else "posjdd_projected"
    )
    return repo / "tpcds" / projected_root / query / scale_label


def write_input_manifest(
    repo: Path, output_dir: Path, queries: Iterable[str], scale: str
) -> None:
    manifest_path = output_dir / "input_manifest.csv"
    with manifest_path.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(
            handle,
            fieldnames=["query", "file", "size_bytes", "sha256"],
        )
        writer.writeheader()
        for query in queries:
            data_dir = projected_dir(repo, query, scale)
            required = [data_dir / "expected.txt", data_dir / "stats.txt"]
            required.extend(sorted(data_dir.glob("R*.tbl")))
            if len(required) < 5 or any(not path.is_file() for path in required):
                raise FileNotFoundError(f"incomplete projected input: {data_dir}")
            for path in required:
                writer.writerow(
                    {
                        "query": query,
                        "file": str(path.relative_to(repo)),
                        "size_bytes": path.stat().st_size,
                        "sha256": sha256_file(path),
                    }
                )


def parse_result(output: str, expected_scheme: str) -> dict[str, str]:
    rows: list[dict[str, str]] = []
    for line in output.splitlines():
        parsed = next(csv.reader([line]))
        if parsed and parsed[0] in SCHEMES.values():
            if len(parsed) != len(RESULT_FIELDS):
                raise ValueError(
                    f"unexpected result width {len(parsed)} (wanted {len(RESULT_FIELDS)}): {line}"
                )
            rows.append(dict(zip(RESULT_FIELDS, parsed)))
    if len(rows) != 1:
        raise ValueError(f"expected exactly one result row, found {len(rows)}")
    row = rows[0]
    if row["scheme"] != expected_scheme:
        raise ValueError(
            f"expected scheme {expected_scheme!r}, got {row['scheme']!r}"
        )
    return row


def validate_result(
    row: dict[str, str], expected_rows: int, threads: int, scale: str
) -> None:
    if row["rows_check"] != "OK":
        raise ValueError(f"application reported rows_check={row['rows_check']!r}")
    if int(row["rows"]) != expected_rows:
        raise ValueError(
            f"row count {row['rows']} differs from expected.txt value {expected_rows}"
        )
    if int(row["threads"]) != threads:
        raise ValueError(f"thread count mismatch: {row['threads']} != {threads}")
    if row["scale_factor"] != scale:
        raise ValueError(f"scale mismatch: {row['scale_factor']!r} != {scale!r}")
    entry = int(row["heap_entry_live_bytes"])
    peak = int(row["heap_peak_live_bytes"])
    extra = int(row["heap_peak_extra_bytes"])
    allocations = int(row["heap_allocation_count"])
    if peak < entry or extra != peak - entry:
        raise ValueError(
            f"invalid heap counters: entry={entry}, peak={peak}, extra={extra}"
        )
    if allocations <= 0:
        raise ValueError("heap allocation counter is not positive")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo", type=Path, default=Path.cwd())
    parser.add_argument("--app", type=Path, default=Path("build/App/app"))
    parser.add_argument(
        "--enclave", type=Path, default=Path("build/enclave.signed.so")
    )
    parser.add_argument("--out", type=Path)
    parser.add_argument("--scale", default="5")
    parser.add_argument("--threads", type=int, default=16)
    parser.add_argument("--repeats", type=int, default=3)
    parser.add_argument(
        "--queries", default="q83,q95,q81", help="comma-separated query names"
    )
    parser.add_argument(
        "--schemes",
        default="posjdd,jtf-posjeq",
        help="comma-separated memory-scheme values; use posjcd for CD queries",
    )
    args = parser.parse_args()

    repo = args.repo.resolve()
    app = args.app if args.app.is_absolute() else repo / args.app
    app = app.resolve()
    enclave = args.enclave if args.enclave.is_absolute() else repo / args.enclave
    enclave = enclave.resolve()
    if not app.is_file() or not os.access(app, os.X_OK):
        parser.error(f"application is not executable: {app}")
    if not enclave.is_file():
        parser.error(f"signed enclave does not exist: {enclave}")
    if args.threads <= 0 or args.repeats <= 0:
        parser.error("threads and repeats must be positive")

    queries = [item.strip() for item in args.queries.split(",") if item.strip()]
    schemes = [item.strip() for item in args.schemes.split(",") if item.strip()]
    unknown_queries = sorted(set(queries) - set(WORKLOADS))
    unknown_schemes = sorted(set(schemes) - set(SCHEMES))
    if unknown_queries:
        parser.error(f"unknown queries: {', '.join(unknown_queries)}")
    if unknown_schemes:
        parser.error(f"unknown schemes: {', '.join(unknown_schemes)}")
    for query in queries:
        primary_scheme = (
            "posjcd" if QUERY_FAMILIES[query] == "PosjCD" else "posjdd"
        )
        incompatible = sorted(
            set(schemes) - {primary_scheme, "jtf-posjeq"}
        )
        if incompatible:
            parser.error(
                f"query {query} ({QUERY_FAMILIES[query]}) is incompatible with "
                f"scheme(s): {', '.join(incompatible)}"
            )

    stamp = dt.datetime.now(dt.timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    output_dir = (
        args.out.resolve()
        if args.out
        else (repo / "experiment_results" / f"memory-{stamp}").resolve()
    )
    output_dir.mkdir(parents=True, exist_ok=False)
    raw_dir = output_dir / "raw"
    raw_dir.mkdir()

    capture_metadata(repo, output_dir, app, enclave)
    write_input_manifest(repo, output_dir, queries, args.scale)

    result_path = output_dir / "results.csv"
    with result_path.open("w", newline="", encoding="utf-8") as result_handle:
        writer = csv.DictWriter(result_handle, fieldnames=OUTPUT_FIELDS)
        writer.writeheader()
        result_handle.flush()

        for query in queries:
            data_dir = projected_dir(repo, query, args.scale)
            expected_rows = int(
                (data_dir / "expected.txt").read_text(encoding="utf-8").strip()
            )
            for scheme_flag in schemes:
                expected_scheme = SCHEMES[scheme_flag]
                for replicate in range(1, args.repeats + 1):
                    run_id = f"{WORKLOADS[query]}-{scheme_flag}-r{replicate:02d}"
                    log_path = raw_dir / f"{run_id}.log"
                    command = [
                        str(app),
                        f"-{QUERY_FAMILIES[query]}",
                        "--query",
                        query,
                        "--scale",
                        args.scale,
                        "--memory-profile",
                        "--memory-scheme",
                        scheme_flag,
                        "-t",
                        str(args.threads),
                        "--repeats",
                        "1",
                    ]
                    command_text = shlex.join(command)
                    print(f"[{run_id}] {command_text}", flush=True)
                    completed = subprocess.run(
                        command,
                        cwd=repo,
                        text=True,
                        stdout=subprocess.PIPE,
                        stderr=subprocess.STDOUT,
                        check=False,
                        env={
                            **os.environ,
                            "LC_ALL": "C",
                            "POSJ_ENCLAVE_PATH": str(enclave),
                        },
                    )
                    log_text = (
                        f"command={command_text}\n"
                        f"cwd={repo}\n"
                        f"POSJ_ENCLAVE_PATH={enclave}\n"
                        f"exit_code={completed.returncode}\n"
                        "--- output ---\n"
                        f"{completed.stdout}"
                    )
                    log_path.write_text(log_text, encoding="utf-8")
                    if completed.returncode != 0:
                        raise RuntimeError(
                            f"{run_id} exited with {completed.returncode}; see {log_path}"
                        )
                    row = parse_result(completed.stdout, expected_scheme)
                    validate_result(row, expected_rows, args.threads, args.scale)
                    writer.writerow(
                        {
                            "run_id": run_id,
                            "workload_label": WORKLOADS[query],
                            "query": query,
                            "requested_scheme": scheme_flag,
                            "replicate": replicate,
                            "expected_rows": expected_rows,
                            **row,
                            "raw_log": str(log_path.relative_to(output_dir)),
                            "raw_log_sha256": sha256_file(log_path),
                        }
                    )
                    result_handle.flush()

    print(f"completed: {result_path}", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
