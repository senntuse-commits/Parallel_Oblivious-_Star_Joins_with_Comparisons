#!/usr/bin/env python3
"""
Export PosjCD TPC-DS star-join inputs and compute exact output row counts.

The final query definitions follow posej_workload.md. Legacy definitions are
kept available for earlier experiments.

The item branch has the center-descriptive comparison:
  center sales price >= item current price

Prices are exported as integer cents so the C++ integer benchmark can consume
the projected files without changing the comparison semantics.
"""

from __future__ import annotations

import argparse
import shutil
import sys
from bisect import bisect_right
from collections import Counter, defaultdict
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class Branch:
    table: str
    center_col: int
    branch_col: int
    label: str


@dataclass(frozen=True)
class CPQuery:
    name: str
    center_table: str
    center_value_col: int
    item_center_col: int
    branches: tuple[Branch, ...]
    comparison: str


QUERIES: dict[str, CPQuery] = {
    "q7": CPQuery(
        name="q7",
        center_table="store_sales",
        center_value_col=13,
        item_center_col=2,
        branches=(
            Branch("item", 2, 0, "item"),
            Branch("date_dim", 0, 0, "date_dim"),
            Branch("customer_demographics", 4, 0, "customer_demographics"),
            Branch("promotion", 8, 0, "promotion"),
        ),
        comparison="ss_sales_price>=i_current_price",
    ),
    "q45": CPQuery(
        name="q45",
        center_table="web_sales",
        center_value_col=21,
        item_center_col=3,
        branches=(
            Branch("item", 3, 0, "item"),
            Branch("date_dim", 0, 0, "date_dim"),
            Branch("customer", 4, 0, "customer"),
        ),
        comparison="ws_sales_price>=i_current_price",
    ),
    "q18": CPQuery(
        name="q18",
        center_table="catalog_sales",
        center_value_col=33,
        item_center_col=15,
        branches=(
            Branch("item", 15, 0, "item"),
            Branch("date_dim", 0, 0, "date_dim"),
            Branch("customer_demographics", 4, 0, "customer_demographics"),
            Branch("customer", 3, 0, "customer"),
        ),
        comparison="cs_net_profit>=i_current_price",
    ),
    "q26": CPQuery(
        name="q26",
        center_table="catalog_sales",
        center_value_col=21,
        item_center_col=15,
        branches=(
            Branch("item", 15, 0, "item"),
            Branch("date_dim", 0, 0, "date_dim"),
            Branch("customer_demographics", 4, 0, "customer_demographics"),
            Branch("promotion", 16, 0, "promotion"),
        ),
        comparison="cs_sales_price>=i_current_price",
    ),
}


def split_dat(line: str) -> list[str]:
    line = line.rstrip("\n")
    if line.endswith("|"):
        line = line[:-1]
    return line.split("|")


def to_int(value: str) -> int:
    return int(value) if value else 0


def to_cents(value: str) -> int:
    if not value:
        return 0
    neg = value.startswith("-")
    if neg:
        value = value[1:]
    if "." in value:
        whole, frac = value.split(".", 1)
        frac = (frac + "00")[:2]
        cents = int(whole or "0") * 100 + int(frac or "0")
    else:
        cents = int(value) * 100
    return -cents if neg else cents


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


def load_item_prices(data_dir: Path) -> dict[int, list[int]]:
    prices: dict[int, list[int]] = defaultdict(list)
    with table_path(data_dir, "item").open("r", encoding="utf-8", errors="ignore") as f:
        for line in f:
            row = split_dat(line)
            if len(row) <= 5 or not row[0]:
                continue
            prices[to_int(row[0])].append(to_cents(row[5]))
    for values in prices.values():
        values.sort()
    return prices


def compute_expected(data_dir: Path, query: CPQuery, threshold: int) -> tuple[int, int, bool]:
    item_prices = load_item_prices(data_dir)
    branch_counts: dict[str, Counter[int]] = {}
    for branch in query.branches:
        if branch.table == "item":
            continue
        branch_counts[branch.label] = load_key_counts(table_path(data_dir, branch.table), branch.branch_col)

    non_item_branches = [branch for branch in query.branches if branch.table != "item"]
    max_center_col = max([query.center_value_col, query.item_center_col] + [branch.center_col for branch in non_item_branches])

    equality_rows = 0
    comparison_rows = 0
    stopped = False
    with table_path(data_dir, query.center_table).open("r", encoding="utf-8", errors="ignore") as f:
        for line_no, line in enumerate(f, start=1):
            row = split_dat(line)
            if len(row) <= max_center_col:
                continue

            item_key = to_int(row[query.item_center_col])
            center_price = to_cents(row[query.center_value_col])
            prices = item_prices.get(item_key, [])
            equality_item_count = len(prices)
            comparison_item_count = bisect_right(prices, center_price)
            if equality_item_count == 0:
                continue

            suffix_product = 1
            for branch in non_item_branches:
                count = branch_counts[branch.label][to_int(row[branch.center_col])]
                if count == 0:
                    suffix_product = 0
                    break
                suffix_product *= count
            equality_rows += equality_item_count * suffix_product
            comparison_rows += comparison_item_count * suffix_product
            if threshold > 0 and comparison_rows > threshold:
                print(f"[stop] {query.name}: expected>{threshold} at {query.center_table} line={line_no}", flush=True)
                stopped = True
                break
    return equality_rows, comparison_rows, stopped


def write_center_projection(src: Path, dst: Path, query: CPQuery) -> int:
    rows = 0
    center_columns = [branch.center_col for branch in query.branches] + [query.center_value_col]
    max_col = max(center_columns)
    with src.open("r", encoding="utf-8", errors="ignore") as fin, dst.open("w", encoding="utf-8") as fout:
        for line in fin:
            row = split_dat(line)
            if len(row) <= max_col:
                continue
            values = [str(to_int(row[c])) for c in center_columns[:-1]]
            values.append(str(to_cents(row[center_columns[-1]])))
            fout.write(" ".join(values))
            fout.write("\n")
            rows += 1
    return rows


def write_item_projection(src: Path, dst: Path) -> int:
    rows = 0
    with src.open("r", encoding="utf-8", errors="ignore") as fin, dst.open("w", encoding="utf-8") as fout:
        for line in fin:
            row = split_dat(line)
            if len(row) <= 5:
                continue
            key = to_int(row[0])
            fout.write(f"{key} {key} {to_cents(row[5])}\n")
            rows += 1
    return rows


def write_key_projection(src: Path, dst: Path, key_col: int) -> int:
    rows = 0
    with src.open("r", encoding="utf-8", errors="ignore") as fin, dst.open("w", encoding="utf-8") as fout:
        for line in fin:
            row = split_dat(line)
            if len(row) <= key_col:
                continue
            key = to_int(row[key_col])
            fout.write(f"{key} {key}\n")
            rows += 1
    return rows


def export_case(data_dir: Path, out_dir: Path, query: CPQuery, scale: str, threshold: int) -> None:
    equality_rows, expected, stopped = compute_expected(data_dir, query, threshold)
    if stopped:
        raise SystemExit(2)

    if out_dir.exists():
        shutil.rmtree(out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    rows: dict[str, int] = {}
    rows[f"R1_{query.center_table}"] = write_center_projection(
        table_path(data_dir, query.center_table),
        out_dir / f"R1_{query.center_table}.tbl",
        query,
    )
    for idx, branch in enumerate(query.branches, start=2):
        name = f"R{idx}_{branch.label}"
        if branch.table == "item":
            rows[name] = write_item_projection(table_path(data_dir, "item"), out_dir / f"{name}.tbl")
        else:
            rows[name] = write_key_projection(
                table_path(data_dir, branch.table),
                out_dir / f"{name}.tbl",
                branch.branch_col,
            )

    with (out_dir / "expected.txt").open("w", encoding="utf-8") as f:
        f.write(f"{expected}\n")
    with (out_dir / "stats.txt").open("w", encoding="utf-8") as f:
        f.write(f"query={query.name}\n")
        f.write(f"scale={scale}\n")
        f.write(f"expected={expected}\n")
        f.write(f"equality_rows={equality_rows}\n")
        f.write(f"comparison_rows={expected}\n")
        f.write(f"center={query.center_table}\n")
        f.write("branches=" + ",".join(branch.label for branch in query.branches) + "\n")
        f.write(f"comparison={query.comparison}\n")
        for name, row_count in rows.items():
            f.write(f"{name}={row_count}\n")

    print(
        f"[export] {out_dir} query={query.name} scale={scale} equality={equality_rows} expected={expected} "
        f"center_rows={rows[f'R1_{query.center_table}']}",
        flush=True,
    )


def parse_queries(text: str) -> list[CPQuery]:
    if text.lower() == "final":
        return [QUERIES[name] for name in ("q7", "q45", "q18")]
    if text.lower() == "all":
        return list(QUERIES.values())
    names = [item.strip().lower() for item in text.split(",") if item.strip()]
    queries: list[CPQuery] = []
    for name in names:
        if name not in QUERIES:
            raise ValueError(f"unknown query '{name}', expected {', '.join(QUERIES)}, final, or all")
        queries.append(QUERIES[name])
    return queries


def main() -> int:
    parser = argparse.ArgumentParser(description="Export PosjCD TPC-DS star-join benchmark tables.")
    parser.add_argument("--query", default="final", help="Query name, comma list, final, or all.")
    parser.add_argument("--data-dir", default="tpcds/tools", help="Directory containing TPC-DS .dat files.")
    parser.add_argument("--out-root", default="tpcds/posjcd_projected")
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
