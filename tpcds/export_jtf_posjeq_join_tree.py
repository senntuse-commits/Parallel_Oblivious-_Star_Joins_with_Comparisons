#!/usr/bin/env python3
"""
Export JTF-PosjEQ TPC-DS star-join inputs and compute the exact output row count.

The query definitions follow posej_workload.md:
  q12: web_sales -> item, date_dim
  q27: store_sales -> item, date_dim, store, customer_demographics
  q91: catalog_returns -> call_center, date_dim, customer
  q99: catalog_sales -> date_dim, warehouse, ship_mode, call_center

Each exported R*.tbl file is space-separated integer data.  R1 is always the
center table and its columns are ordered by the branch join keys.  Each branch
table is exported as [join_key, payload], matching the existing App table shape.
Composite equality keys are encoded as one synthetic integer key.
"""

from __future__ import annotations

import argparse
import shutil
import sys
from collections import Counter
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class Branch:
    table: str
    center_col: int
    branch_col: int
    label: str
    center_cols: tuple[int, ...] | None = None
    branch_cols: tuple[int, ...] | None = None


@dataclass(frozen=True)
class PosejQuery:
    name: str
    center_table: str
    branches: tuple[Branch, ...]


QUERIES: dict[str, PosejQuery] = {
    "q12": PosejQuery(
        name="q12",
        center_table="web_sales",
        branches=(
            Branch("item", 3, 0, "item"),
            Branch("date_dim", 0, 0, "date_dim"),
        ),
    ),
    "q27": PosejQuery(
        name="q27",
        center_table="store_sales",
        branches=(
            Branch("item", 2, 0, "item"),
            Branch("date_dim", 0, 0, "date_dim"),
            Branch("store", 7, 0, "store"),
            Branch("customer_demographics", 4, 0, "customer_demographics"),
        ),
    ),
    "q91": PosejQuery(
        name="q91",
        center_table="catalog_returns",
        branches=(
            Branch("call_center", 11, 0, "call_center"),
            Branch("date_dim", 0, 0, "date_dim"),
            Branch("customer", 7, 0, "customer"),
        ),
    ),
    "q90": PosejQuery(
        name="q90",
        center_table="web_sales",
        branches=(
            Branch("time_dim", 1, 0, "time_dim"),
            Branch("household_demographics", 10, 0, "household_demographics"),
            Branch("web_page", 12, 0, "web_page"),
        ),
    ),
    "q99": PosejQuery(
        name="q99",
        center_table="catalog_sales",
        branches=(
            Branch("date_dim", 2, 0, "date_dim"),
            Branch("warehouse", 14, 0, "warehouse"),
            Branch("ship_mode", 13, 0, "ship_mode"),
            Branch("call_center", 11, 0, "call_center"),
        ),
    ),
    "q85": PosejQuery(
        name="q85",
        center_table="web_sales",
        branches=(
            Branch("web_page", 12, 0, "web_page"),
            Branch("date_dim", 0, 0, "date_dim"),
            # TPC-DS Q85 has ws_item_sk = wr_item_sk and
            # ws_order_number = wr_order_number.  The exporter maps that
            # pair to one integer key so the benchmark input remains a
            # standard single-key star join.
            Branch(
                "web_returns",
                -1,
                -1,
                "web_returns",
                center_cols=(3, 17),
                branch_cols=(2, 13),
            ),
        ),
    ),
    "q95": PosejQuery(
        name="q95",
        center_table="web_sales",
        branches=(
            Branch("date_dim", 2, 0, "date_dim"),
            Branch("web_returns", 17, 13, "web_returns"),
        ),
    ),
}


def split_dat(line: str) -> list[str]:
    line = line.rstrip("\n")
    if line.endswith("|"):
        line = line[:-1]
    return line.split("|")


def to_int(value: str) -> int:
    return int(value) if value else 0


def table_path(data_dir: Path, table: str) -> Path:
    path = data_dir / f"{table}.dat"
    if not path.exists():
        raise FileNotFoundError(f"missing {path}")
    return path


def scale_label(scale: str) -> str:
    return "sf_" + scale.replace(".", "p")


def load_key_counts(path: Path, key_col: int) -> Counter[int]:
    counts: Counter[int] = Counter()
    with path.open("r", encoding="utf-8", errors="ignore") as f:
        for line in f:
            row = split_dat(line)
            if len(row) > key_col and row[key_col]:
                counts[to_int(row[key_col])] += 1
    return counts


def center_key_columns(branch: Branch) -> tuple[int, ...]:
    return branch.center_cols if branch.center_cols is not None else (branch.center_col,)


def branch_key_columns(branch: Branch) -> tuple[int, ...]:
    return branch.branch_cols if branch.branch_cols is not None else (branch.branch_col,)


def is_composite_branch(branch: Branch) -> bool:
    return len(branch_key_columns(branch)) > 1


def load_tuple_key_counts(path: Path, key_cols: tuple[int, ...]) -> Counter[tuple[int, ...]]:
    counts: Counter[tuple[int, ...]] = Counter()
    max_col = max(key_cols)
    with path.open("r", encoding="utf-8", errors="ignore") as f:
        for line in f:
            row = split_dat(line)
            if len(row) <= max_col:
                continue
            key = tuple(to_int(row[col]) for col in key_cols)
            if all(v != 0 for v in key):
                counts[key] += 1
    return counts


def build_composite_key_ids(data_dir: Path, query: PosejQuery) -> dict[str, dict[tuple[int, ...], int]]:
    key_ids: dict[str, dict[tuple[int, ...], int]] = {}
    for branch in query.branches:
        if not is_composite_branch(branch):
            continue
        counts = load_tuple_key_counts(table_path(data_dir, branch.table), branch_key_columns(branch))
        key_ids[branch.label] = {key: idx + 1 for idx, key in enumerate(counts.keys())}
    return key_ids


def compute_expected(data_dir: Path, query: PosejQuery, threshold: int) -> tuple[int, bool]:
    branch_counts = []
    for branch in query.branches:
        if is_composite_branch(branch):
            branch_counts.append(load_tuple_key_counts(table_path(data_dir, branch.table), branch_key_columns(branch)))
        else:
            branch_counts.append(load_key_counts(table_path(data_dir, branch.table), branch.branch_col))

    total = 0
    stopped = False
    max_center_col = max(max(center_key_columns(branch)) for branch in query.branches)
    with table_path(data_dir, query.center_table).open("r", encoding="utf-8", errors="ignore") as f:
        for line_no, line in enumerate(f, start=1):
            row = split_dat(line)
            if len(row) <= max_center_col:
                continue
            product = 1
            for branch, counts in zip(query.branches, branch_counts):
                key = (
                    tuple(to_int(row[col]) for col in center_key_columns(branch))
                    if is_composite_branch(branch)
                    else to_int(row[branch.center_col])
                )
                count = counts[key]
                if count == 0:
                    product = 0
                    break
                product *= count
            total += product
            if threshold > 0 and total > threshold:
                print(f"[stop] {query.name}: expected>{threshold} at {query.center_table} line={line_no}", flush=True)
                stopped = True
                break
    return total, stopped


def write_projection(src: Path, dst: Path, columns: list[int]) -> int:
    rows = 0
    max_col = max(columns)
    with src.open("r", encoding="utf-8", errors="ignore") as fin, dst.open("w", encoding="utf-8") as fout:
        for line in fin:
            row = split_dat(line)
            if len(row) <= max_col:
                continue
            fout.write(" ".join(str(to_int(row[c])) for c in columns))
            fout.write("\n")
            rows += 1
    return rows


def write_center_projection(
    src: Path,
    dst: Path,
    query: PosejQuery,
    composite_key_ids: dict[str, dict[tuple[int, ...], int]],
) -> int:
    rows = 0
    max_col = max(max(center_key_columns(branch)) for branch in query.branches)
    with src.open("r", encoding="utf-8", errors="ignore") as fin, dst.open("w", encoding="utf-8") as fout:
        for line in fin:
            row = split_dat(line)
            if len(row) <= max_col:
                continue
            values: list[int] = []
            for branch in query.branches:
                if is_composite_branch(branch):
                    key = tuple(to_int(row[col]) for col in center_key_columns(branch))
                    values.append(composite_key_ids[branch.label].get(key, 0))
                else:
                    values.append(to_int(row[branch.center_col]))
            fout.write(" ".join(str(v) for v in values))
            fout.write("\n")
            rows += 1
    return rows


def write_branch_projection(
    src: Path,
    dst: Path,
    branch: Branch,
    composite_key_ids: dict[str, dict[tuple[int, ...], int]],
) -> int:
    if not is_composite_branch(branch):
        return write_projection(src, dst, [branch.branch_col, branch.branch_col])

    rows = 0
    key_cols = branch_key_columns(branch)
    max_col = max(key_cols)
    ids = composite_key_ids[branch.label]
    with src.open("r", encoding="utf-8", errors="ignore") as fin, dst.open("w", encoding="utf-8") as fout:
        for line in fin:
            row = split_dat(line)
            if len(row) <= max_col:
                continue
            key = tuple(to_int(row[col]) for col in key_cols)
            key_id = ids.get(key, 0)
            fout.write(f"{key_id} {key_id}\n")
            rows += 1
    return rows


def export_case(data_dir: Path, out_dir: Path, query: PosejQuery, scale: str, threshold: int) -> None:
    expected, stopped = compute_expected(data_dir, query, threshold)
    if stopped:
        raise SystemExit(2)
    composite_key_ids = build_composite_key_ids(data_dir, query)

    if out_dir.exists():
        shutil.rmtree(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    rows: dict[str, int] = {}
    rows[f"R1_{query.center_table}"] = write_center_projection(
        table_path(data_dir, query.center_table),
        out_dir / f"R1_{query.center_table}.tbl",
        query,
        composite_key_ids,
    )

    for idx, branch in enumerate(query.branches, start=2):
        name = f"R{idx}_{branch.label}"
        rows[name] = write_branch_projection(
            table_path(data_dir, branch.table),
            out_dir / f"{name}.tbl",
            branch,
            composite_key_ids,
        )

    with (out_dir / "expected.txt").open("w", encoding="utf-8") as f:
        f.write(f"{expected}\n")
    with (out_dir / "stats.txt").open("w", encoding="utf-8") as f:
        f.write(f"query={query.name}\n")
        f.write(f"scale={scale}\n")
        f.write(f"expected={expected}\n")
        f.write(f"center={query.center_table}\n")
        f.write("branches=" + ",".join(branch.label for branch in query.branches) + "\n")
        for name, row_count in rows.items():
            f.write(f"{name}={row_count}\n")

    print(
        f"[export] {out_dir} query={query.name} scale={scale} expected={expected} "
        f"center_rows={rows[f'R1_{query.center_table}']}",
        flush=True,
    )


def parse_queries(text: str) -> list[PosejQuery]:
    if text.lower() == "final":
        return [QUERIES[name] for name in ("q12", "q27", "q91", "q99")]
    if text.lower() == "all":
        return list(QUERIES.values())
    names = [item.strip().lower() for item in text.split(",") if item.strip()]
    queries: list[PosejQuery] = []
    for name in names:
        if name not in QUERIES:
            raise ValueError(f"unknown query '{name}', expected one of: {', '.join(QUERIES)}, final, or all")
        queries.append(QUERIES[name])
    return queries


def main() -> int:
    parser = argparse.ArgumentParser(description="Export JTF-PosjEQ TPC-DS star-join benchmark tables.")
    parser.add_argument("--query", default="final", help="Query name, comma list, final, or all.")
    parser.add_argument("--data-dir", default="tpcds/tools", help="Directory containing TPC-DS .dat files.")
    parser.add_argument("--out-root", default="tpcds/jtf_posjeq_projected")
    parser.add_argument("--scale", default="1")
    parser.add_argument("--threshold", type=int, default=0, help="Stop if expected exceeds this value; 0 disables.")
    args = parser.parse_args()

    data_dir = Path(args.data_dir).resolve()
    out_root = Path(args.out_root).resolve()
    for query in parse_queries(args.query):
        export_case(data_dir, out_root / query.name / scale_label(args.scale), query, args.scale, args.threshold)
    return 0


if __name__ == "__main__":
    sys.exit(main())
