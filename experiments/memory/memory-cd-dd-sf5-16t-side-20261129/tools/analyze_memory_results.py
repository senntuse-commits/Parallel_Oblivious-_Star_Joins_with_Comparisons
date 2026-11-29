#!/usr/bin/env python3
"""Validate and summarize the enclave memory experiment results.

The input is the ``results.csv`` produced by ``run_memory_experiment.py``.
All byte-to-MiB conversions use 1 MiB = 2**20 bytes.
"""

from __future__ import annotations

import argparse
import csv
from dataclasses import dataclass
from pathlib import Path
import sys
import tempfile
from typing import Iterable


MIB = 1024 ** 2
WORKLOAD_FAMILIES = {
    "CD": {
        "workloads": {
            "CD1": "q7",
            "CD2": "q18",
            "CD3": "q45",
        },
        "proposed_flag": "posjcd",
        "proposed_scheme": "PosjCD",
    },
    "DD": {
        "workloads": {
            "DD1": "q83",
            "DD2": "q95",
            "DD3": "q81",
        },
        "proposed_flag": "posjdd",
        "proposed_scheme": "PosjDD",
    },
}
EXPECTED_WORKLOADS = {
    workload: query
    for family in WORKLOAD_FAMILIES.values()
    for workload, query in family["workloads"].items()
}
EXPECTED_SCHEMES = {
    "posjcd": "PosjCD",
    "posjdd": "PosjDD",
    "jtf-posjeq": "JTF-PosjEQ+Compact",
}
MEMORY_FIELDS = {
    "entry": "heap_entry_live_bytes",
    "peak": "heap_peak_live_bytes",
    "incremental_peak": "heap_peak_extra_bytes",
    "end": "heap_end_live_bytes",
}
REQUIRED_FIELDS = {
    "run_id",
    "workload_label",
    "query",
    "requested_scheme",
    "replicate",
    "expected_rows",
    "scheme",
    "scale_factor",
    "threads",
    "repeat",
    "rows",
    "rows_check",
    *MEMORY_FIELDS.values(),
    "heap_allocation_count",
}


class ValidationError(ValueError):
    """Raised when the experiment output violates its declared invariants."""


@dataclass(frozen=True)
class ValidatedRow:
    run_id: str
    workload_label: str
    query: str
    requested_scheme: str
    scheme: str
    replicate: int
    expected_rows: int
    rows: int
    scale_factor: str
    threads: int
    entry: int
    peak: int
    incremental_peak: int
    end: int
    allocation_count: int


def family_for_workload(workload: str) -> str:
    for family_name, family in WORKLOAD_FAMILIES.items():
        if workload in family["workloads"]:
            return family_name
    raise ValidationError(f"unknown workload {workload!r}")


def active_families(workloads: set[str]) -> list[str]:
    active: list[str] = []
    for family_name, family in WORKLOAD_FAMILIES.items():
        family_workloads = set(family["workloads"])
        present = workloads & family_workloads
        if present and present != family_workloads:
            missing = sorted(family_workloads - present)
            raise ValidationError(
                f"{family_name} workload family is incomplete; missing "
                + ", ".join(missing)
            )
        if present:
            active.append(family_name)
    if not active:
        raise ValidationError("input contains no recognized workload family")
    return active


def workload_order(rows: list[ValidatedRow]) -> list[str]:
    present = {row.workload_label for row in rows}
    families = active_families(present)
    return [
        workload
        for family_name in families
        for workload in WORKLOAD_FAMILIES[family_name]["workloads"]
    ]


def scheme_flags_for_workload(workload: str) -> tuple[str, str]:
    family = WORKLOAD_FAMILIES[family_for_workload(workload)]
    return str(family["proposed_flag"]), "jtf-posjeq"


def parse_nonnegative_int(row: dict[str, str], field: str, run_id: str) -> int:
    try:
        value = int(row[field])
    except (KeyError, TypeError, ValueError) as exc:
        raise ValidationError(f"{run_id}: {field} is not an integer") from exc
    if value < 0:
        raise ValidationError(f"{run_id}: {field} must be nonnegative")
    return value


def load_and_validate(path: Path) -> list[ValidatedRow]:
    with path.open(newline="", encoding="utf-8") as handle:
        reader = csv.DictReader(handle)
        if reader.fieldnames is None:
            raise ValidationError("input has no CSV header")
        missing = sorted(REQUIRED_FIELDS - set(reader.fieldnames))
        if missing:
            raise ValidationError("missing required columns: " + ", ".join(missing))
        raw_rows = list(reader)

    raw_workloads = {row.get("workload_label", "") for row in raw_rows}
    unknown_workloads = sorted(raw_workloads - set(EXPECTED_WORKLOADS))
    if unknown_workloads:
        raise ValidationError(
            "unknown workloads: " + ", ".join(repr(x) for x in unknown_workloads)
        )
    families = active_families(raw_workloads)
    active_workloads = {
        workload
        for family_name in families
        for workload in WORKLOAD_FAMILIES[family_name]["workloads"]
    }
    expected_total = len(active_workloads) * 2 * 3
    if len(raw_rows) != expected_total:
        raise ValidationError(
            f"expected exactly {expected_total} rows, found {len(raw_rows)}"
        )

    validated: list[ValidatedRow] = []
    seen_run_ids: set[str] = set()
    for raw in raw_rows:
        run_id = raw.get("run_id", "<missing-run-id>")
        if not run_id or run_id in seen_run_ids:
            raise ValidationError(f"duplicate or empty run_id: {run_id!r}")
        seen_run_ids.add(run_id)

        workload = raw["workload_label"]
        query = raw["query"]
        if workload not in EXPECTED_WORKLOADS:
            raise ValidationError(f"{run_id}: unknown workload {workload!r}")
        if query != EXPECTED_WORKLOADS[workload]:
            raise ValidationError(
                f"{run_id}: query {query!r} does not match {workload}"
            )

        requested_scheme = raw["requested_scheme"]
        allowed_schemes = scheme_flags_for_workload(workload)
        if requested_scheme not in allowed_schemes:
            raise ValidationError(
                f"{run_id}: requested_scheme {requested_scheme!r} is invalid "
                f"for {workload}; expected one of {allowed_schemes}"
            )
        scheme = raw["scheme"]
        if scheme != EXPECTED_SCHEMES[requested_scheme]:
            raise ValidationError(
                f"{run_id}: scheme {scheme!r} does not match "
                f"{requested_scheme!r}"
            )

        replicate = parse_nonnegative_int(raw, "replicate", run_id)
        expected_rows = parse_nonnegative_int(raw, "expected_rows", run_id)
        rows = parse_nonnegative_int(raw, "rows", run_id)
        if raw["rows_check"] != "OK" or rows != expected_rows:
            raise ValidationError(
                f"{run_id}: row-count check failed "
                f"({rows_check_text(raw)}, rows={rows}, expected={expected_rows})"
            )
        if parse_nonnegative_int(raw, "repeat", run_id) != 1:
            raise ValidationError(
                f"{run_id}: each independent process must report repeat=1"
            )

        entry = parse_nonnegative_int(raw, MEMORY_FIELDS["entry"], run_id)
        peak = parse_nonnegative_int(raw, MEMORY_FIELDS["peak"], run_id)
        incremental_peak = parse_nonnegative_int(
            raw, MEMORY_FIELDS["incremental_peak"], run_id
        )
        end = parse_nonnegative_int(raw, MEMORY_FIELDS["end"], run_id)
        allocation_count = parse_nonnegative_int(
            raw, "heap_allocation_count", run_id
        )
        if peak < entry:
            raise ValidationError(f"{run_id}: peak is smaller than entry")
        if incremental_peak != peak - entry:
            raise ValidationError(
                f"{run_id}: incremental peak is not peak minus entry"
            )
        if end > peak:
            raise ValidationError(f"{run_id}: end live bytes exceed the peak")
        if allocation_count <= 0:
            raise ValidationError(f"{run_id}: allocation count must be positive")

        validated.append(
            ValidatedRow(
                run_id=run_id,
                workload_label=workload,
                query=query,
                requested_scheme=requested_scheme,
                scheme=scheme,
                replicate=replicate,
                expected_rows=expected_rows,
                rows=rows,
                scale_factor=raw["scale_factor"],
                threads=parse_nonnegative_int(raw, "threads", run_id),
                entry=entry,
                peak=peak,
                incremental_peak=incremental_peak,
                end=end,
                allocation_count=allocation_count,
            )
        )

    groups: dict[tuple[str, str], list[ValidatedRow]] = {}
    for row in validated:
        groups.setdefault(
            (row.workload_label, row.requested_scheme), []
        ).append(row)

    expected_groups = {
        (workload, scheme)
        for workload in active_workloads
        for scheme in scheme_flags_for_workload(workload)
    }
    if set(groups) != expected_groups:
        raise ValidationError("workload/scheme groups are incomplete")
    for key, rows_in_group in groups.items():
        replicates = sorted(row.replicate for row in rows_in_group)
        if replicates != [1, 2, 3]:
            raise ValidationError(
                f"{key}: expected replicates 1,2,3; found {replicates}"
            )
        if len({row.expected_rows for row in rows_in_group}) != 1:
            raise ValidationError(f"{key}: expected_rows differs across repeats")
        if len({row.scale_factor for row in rows_in_group}) != 1:
            raise ValidationError(f"{key}: scale factor differs across repeats")
        if len({row.threads for row in rows_in_group}) != 1:
            raise ValidationError(f"{key}: thread count differs across repeats")

    for workload in active_workloads:
        proposed_flag, baseline_flag = scheme_flags_for_workload(workload)
        left = groups[(workload, proposed_flag)]
        right = groups[(workload, baseline_flag)]
        if left[0].expected_rows != right[0].expected_rows:
            raise ValidationError(
                f"{workload}: schemes used different expected row counts"
            )
        if left[0].scale_factor != right[0].scale_factor:
            raise ValidationError(f"{workload}: schemes used different scales")
        if left[0].threads != right[0].threads:
            raise ValidationError(f"{workload}: schemes used different threads")
    return validated


def rows_check_text(row: dict[str, str]) -> str:
    return f"rows_check={row.get('rows_check', '<missing>')!r}"


def median_of_three(values: Iterable[int]) -> int:
    ordered = sorted(values)
    if len(ordered) != 3:
        raise ValidationError(f"median requires 3 values, found {len(ordered)}")
    return ordered[1]


def metric_stats(values: Iterable[int]) -> dict[str, int | float | bool]:
    ordered = sorted(values)
    if len(ordered) != 3:
        raise ValidationError(f"metric requires 3 values, found {len(ordered)}")
    median = ordered[1]
    return {
        "median_bytes": median,
        "min_bytes": ordered[0],
        "max_bytes": ordered[-1],
        "median_mib": median / MIB,
        "min_mib": ordered[0] / MIB,
        "max_mib": ordered[-1] / MIB,
        "identical": ordered[0] == ordered[-1],
    }


def build_summary(rows: list[ValidatedRow]) -> list[dict[str, object]]:
    output: list[dict[str, object]] = []
    for workload in workload_order(rows):
        for scheme_flag in scheme_flags_for_workload(workload):
            group = [
                row
                for row in rows
                if row.workload_label == workload
                and row.requested_scheme == scheme_flag
            ]
            record: dict[str, object] = {
                "workload_label": workload,
                "query": EXPECTED_WORKLOADS[workload],
                "requested_scheme": scheme_flag,
                "scheme": EXPECTED_SCHEMES[scheme_flag],
                "repeats": len(group),
                "scale_factor": group[0].scale_factor,
                "threads": group[0].threads,
                "expected_rows": group[0].expected_rows,
            }
            all_identical = True
            for label in MEMORY_FIELDS:
                stats = metric_stats(getattr(row, label) for row in group)
                for stat_name, value in stats.items():
                    record[f"{label}_{stat_name}"] = value
                all_identical = all_identical and bool(stats["identical"])
            allocation_stats = metric_stats(
                row.allocation_count for row in group
            )
            for stat_name in ("median_bytes", "min_bytes", "max_bytes", "identical"):
                renamed = stat_name.replace("_bytes", "")
                record[f"allocation_count_{renamed}"] = allocation_stats[stat_name]
            all_identical = all_identical and bool(allocation_stats["identical"])
            record["all_memory_fields_identical"] = all_identical
            output.append(record)
    return output


def build_reductions(
    summary: list[dict[str, object]],
) -> list[dict[str, object]]:
    lookup = {
        (record["workload_label"], record["requested_scheme"]): record
        for record in summary
    }
    output: list[dict[str, object]] = []
    present = {str(record["workload_label"]) for record in summary}
    for workload in [name for name in EXPECTED_WORKLOADS if name in present]:
        query = EXPECTED_WORKLOADS[workload]
        proposed_flag, baseline_flag = scheme_flags_for_workload(workload)
        proposed = int(
            lookup[(workload, proposed_flag)]["incremental_peak_median_bytes"]
        )
        baseline = int(
            lookup[(workload, baseline_flag)][
                "incremental_peak_median_bytes"
            ]
        )
        if baseline <= 0:
            raise ValidationError(
                f"{workload}: baseline incremental peak must be positive"
            )
        reduction = baseline - proposed
        output.append(
            {
                "workload_label": workload,
                "query": query,
                "proposed_scheme": EXPECTED_SCHEMES[proposed_flag],
                "proposed_incremental_peak_median_bytes": proposed,
                # Keep the algorithm-specific columns for compatibility with
                # the original DD-only reduction output and for explicitness
                # in a combined CD+DD CSV.
                "posjcd_incremental_peak_median_bytes": (
                    proposed if proposed_flag == "posjcd" else ""
                ),
                "posjdd_incremental_peak_median_bytes": (
                    proposed if proposed_flag == "posjdd" else ""
                ),
                "baseline_incremental_peak_median_bytes": baseline,
                "reduction_bytes": reduction,
                "reduction_mib": reduction / MIB,
                "reduction_percent": reduction / baseline * 100.0,
            }
        )
    return output


def write_csv(path: Path, rows: list[dict[str, object]]) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(handle, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def print_report(
    summary: list[dict[str, object]], reductions: list[dict[str, object]]
) -> None:
    workload_names = [str(row["workload_label"]) for row in reductions]
    total_rows = sum(int(row["repeats"]) for row in summary)
    print(
        f"Validated {total_rows} rows: {','.join(workload_names)} x "
        "2 schemes x 3 independent runs."
    )
    print("All sizes below use MiB = 2^20 bytes.")
    print()
    print(
        "workload,scheme,entry_MiB_median[min,max],"
        "peak_MiB_median[min,max],incremental_peak_MiB_median[min,max],"
        "end_MiB_median[min,max],all_identical"
    )
    for record in summary:
        cells = [
            str(record["workload_label"]),
            str(record["scheme"]),
        ]
        for metric in MEMORY_FIELDS:
            cells.append(
                f"{float(record[f'{metric}_median_mib']):.6f}"
                f"[{float(record[f'{metric}_min_mib']):.6f},"
                f"{float(record[f'{metric}_max_mib']):.6f}]"
            )
        cells.append(str(record["all_memory_fields_identical"]))
        print(",".join(cells))
    print()
    print(
        "workload,proposed_scheme,proposed_incremental_peak_MiB,"
        "baseline_incremental_peak_MiB,reduction_MiB,reduction_percent"
    )
    for record in reductions:
        print(
            f"{record['workload_label']},"
            f"{record['proposed_scheme']},"
            f"{int(record['proposed_incremental_peak_median_bytes']) / MIB:.6f},"
            f"{int(record['baseline_incremental_peak_median_bytes']) / MIB:.6f},"
            f"{float(record['reduction_mib']):.6f},"
            f"{float(record['reduction_percent']):.6f}"
        )


def write_synthetic_fixture(path: Path, families: tuple[str, ...]) -> None:
    fieldnames = sorted(REQUIRED_FIELDS)
    with path.open("w", newline="", encoding="utf-8") as handle:
        writer = csv.DictWriter(handle, fieldnames=fieldnames)
        writer.writeheader()
        selected_workloads = [
            (workload, query)
            for family_name in families
            for workload, query in WORKLOAD_FAMILIES[family_name]["workloads"].items()
        ]
        for workload_index, (workload, query) in enumerate(selected_workloads, start=1):
            expected_rows = workload_index * 100
            for scheme_flag in scheme_flags_for_workload(workload):
                scheme = EXPECTED_SCHEMES[scheme_flag]
                base = workload_index * 1000
                extra = 200 if scheme_flag != "jtf-posjeq" else 400
                for replicate in (1, 2, 3):
                    entry = base
                    peak = entry + extra
                    writer.writerow(
                        {
                            "run_id": f"{workload}-{scheme_flag}-r{replicate:02d}",
                            "workload_label": workload,
                            "query": query,
                            "requested_scheme": scheme_flag,
                            "replicate": replicate,
                            "expected_rows": expected_rows,
                            "scheme": scheme,
                            "scale_factor": "5",
                            "threads": "16",
                            "repeat": "1",
                            "rows": expected_rows,
                            "rows_check": "OK",
                            "heap_entry_live_bytes": entry,
                            "heap_peak_live_bytes": peak,
                            "heap_peak_extra_bytes": extra,
                            "heap_end_live_bytes": entry + 10,
                            "heap_allocation_count": 10 + replicate,
                        }
                    )


def run_self_test() -> None:
    with tempfile.TemporaryDirectory(prefix="memory-analysis-test-") as temp:
        for families, expected_summary, expected_reductions in (
            (("DD",), 6, 3),
            (("CD",), 6, 3),
            (("CD", "DD"), 12, 6),
        ):
            fixture = Path(temp) / ("synthetic-" + "-".join(families) + ".csv")
            write_synthetic_fixture(fixture, families)
            rows = load_and_validate(fixture)
            summary = build_summary(rows)
            reductions = build_reductions(summary)
            if len(summary) != expected_summary or len(reductions) != expected_reductions:
                raise AssertionError(
                    f"unexpected synthetic summary shape for {families}"
                )
            if any(
                float(row["reduction_percent"]) != 50.0
                for row in reductions
            ):
                raise AssertionError(
                    f"synthetic reduction calculation is incorrect for {families}"
                )
    print("self-test passed")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("results_csv", nargs="?", type=Path)
    parser.add_argument("--summary-out", type=Path)
    parser.add_argument("--reductions-out", type=Path)
    parser.add_argument("--self-test", action="store_true")
    args = parser.parse_args()

    if args.self_test:
        run_self_test()
        return 0
    if args.results_csv is None:
        parser.error("results_csv is required unless --self-test is used")

    rows = load_and_validate(args.results_csv)
    summary = build_summary(rows)
    reductions = build_reductions(summary)
    if args.summary_out:
        write_csv(args.summary_out, summary)
    if args.reductions_out:
        write_csv(args.reductions_out, reductions)
    print_report(summary, reductions)
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except ValidationError as exc:
        print(f"validation error: {exc}", file=sys.stderr)
        sys.exit(2)
