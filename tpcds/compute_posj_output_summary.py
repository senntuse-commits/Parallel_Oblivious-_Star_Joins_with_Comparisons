#!/usr/bin/env python3
"""Compute JTF-PosjEQ/PosjCD/PosjDD output sizes for selected TPC-DS scales.

Large scales are generated into a temporary directory and removed after use.
The script avoids writing projected benchmark tables; it only computes counts.
"""

from __future__ import annotations

import argparse
import csv
import shutil
import subprocess
import sys
from bisect import bisect_left, bisect_right
from collections import Counter, defaultdict
from pathlib import Path


JTF_POSJEQ = {
    "Q12": ("web_sales", ((3, "item", 0), (0, "date_dim", 0))),
    "Q27": (
        "store_sales",
        ((2, "item", 0), (0, "date_dim", 0), (7, "store", 0), (4, "customer_demographics", 0)),
    ),
    "Q90": (
        "web_sales",
        ((1, "time_dim", 0), (10, "household_demographics", 0), (12, "web_page", 0)),
    ),
    "Q99": (
        "catalog_sales",
        ((2, "date_dim", 0), (14, "warehouse", 0), (13, "ship_mode", 0), (11, "call_center", 0)),
    ),
}

POSJCD = {
    "Q7": {
        "center": "store_sales",
        "price_col": 13,
        "item_col": 2,
        "branches": ((0, "date_dim", 0), (4, "customer_demographics", 0), (8, "promotion", 0)),
    },
    "Q26": {
        "center": "catalog_sales",
        "price_col": 21,
        "item_col": 15,
        "branches": ((0, "date_dim", 0), (4, "customer_demographics", 0), (16, "promotion", 0)),
    },
}


DIM_TABLES = [
    "item",
    "date_dim",
    "store",
    "customer_demographics",
    "promotion",
    "time_dim",
    "household_demographics",
    "web_page",
    "warehouse",
    "ship_mode",
    "call_center",
]


def split_dat(line: bytes) -> list[str]:
    text = line.decode("utf-8", "ignore").rstrip("\n")
    if text.endswith("|"):
        text = text[:-1]
    return text.split("|")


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
        raise FileNotFoundError(path)
    return path


def count_lines(path: Path) -> int:
    n = 0
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            n += chunk.count(b"\n")
    return n


def load_key_counts(path: Path, col: int) -> Counter[int]:
    counts: Counter[int] = Counter()
    with path.open("rb") as f:
        for line in f:
            row = split_dat(line)
            if len(row) > col and row[col]:
                counts[to_int(row[col])] += 1
    return counts


def load_item_prices(data_dir: Path) -> dict[int, list[int]]:
    prices: dict[int, list[int]] = defaultdict(list)
    with table_path(data_dir, "item").open("rb") as f:
        for line in f:
            row = split_dat(line)
            if len(row) > 5 and row[0]:
                prices[to_int(row[0])].append(to_cents(row[5]))
    for vals in prices.values():
        vals.sort()
    return prices


def le_count(values: list[int]) -> int:
    values = sorted(v for v in values if v != 0)
    n = len(values)
    return sum(n - bisect_left(values, v) for v in values)


def compute_jtf_posjeq(data_dir: Path, query: str) -> int:
    center, branches = JTF_POSJEQ[query]
    branch_counts = [load_key_counts(table_path(data_dir, table), branch_col) for _, table, branch_col in branches]
    max_col = max(center_col for center_col, _, _ in branches)
    total = 0
    with table_path(data_dir, center).open("rb") as f:
        for line in f:
            row = split_dat(line)
            if len(row) <= max_col:
                continue
            prod = 1
            for (center_col, _, _), counts in zip(branches, branch_counts):
                c = counts[to_int(row[center_col])]
                if c == 0:
                    prod = 0
                    break
                prod *= c
            total += prod
    return total


def compute_cp(data_dir: Path, query: str, item_prices: dict[int, list[int]]) -> int:
    cfg = POSJCD[query]
    branch_counts = [load_key_counts(table_path(data_dir, table), branch_col) for _, table, branch_col in cfg["branches"]]
    max_col = max([cfg["price_col"], cfg["item_col"]] + [center_col for center_col, _, _ in cfg["branches"]])
    total = 0
    with table_path(data_dir, cfg["center"]).open("rb") as f:
        for line in f:
            row = split_dat(line)
            if len(row) <= max_col:
                continue
            item_key = to_int(row[cfg["item_col"]])
            center_price = to_cents(row[cfg["price_col"]])
            prod = bisect_right(item_prices.get(item_key, []), center_price)
            if prod == 0:
                continue
            for (center_col, _, _), counts in zip(cfg["branches"], branch_counts):
                c = counts[to_int(row[center_col])]
                if c == 0:
                    prod = 0
                    break
                prod *= c
            total += prod
    return total


def compute_q95_wh(data_dir: Path) -> tuple[int, int]:
    wh_by_order: dict[int, list[int]] = defaultdict(list)
    ret_count: Counter[int] = Counter()
    with table_path(data_dir, "web_sales").open("rb") as f:
        for line in f:
            row = split_dat(line)
            if len(row) > 17 and row[17] and row[15]:
                wh_by_order[to_int(row[17])].append(to_int(row[15]))
    with table_path(data_dir, "web_returns").open("rb") as f:
        for line in f:
            row = split_dat(line)
            if len(row) > 13 and row[13]:
                ret_count[to_int(row[13])] += 1
    z = z_phi = 0
    for order, repeats in ret_count.items():
        vals = wh_by_order.get(order, [])
        z += repeats * len(vals) * len(vals)
        z_phi += repeats * le_count(vals)
    return z, z_phi


def compute_web_return_qty(data_dir: Path) -> tuple[int, int]:
    ret_qty: dict[int, list[int]] = defaultdict(list)
    center_count: Counter[int] = Counter()
    with table_path(data_dir, "web_returns").open("rb") as f:
        for line in f:
            row = split_dat(line)
            if len(row) > 14 and row[13]:
                if row[14]:
                    ret_qty[to_int(row[13])].append(to_int(row[14]))
    with table_path(data_dir, "web_sales").open("rb") as f:
        for line in f:
            row = split_dat(line)
            if len(row) > 17 and row[17]:
                center_count[to_int(row[17])] += 1
    z = z_phi = 0
    for order, repeats in center_count.items():
        vals = ret_qty.get(order, [])
        z += repeats * len(vals) * len(vals)
        z_phi += repeats * le_count(vals)
    return z, z_phi


def compute_catalog_return_qty(data_dir: Path) -> tuple[int, int]:
    ret_qty: dict[int, list[int]] = defaultdict(list)
    center_count: Counter[int] = Counter()
    with table_path(data_dir, "catalog_returns").open("rb") as f:
        for line in f:
            row = split_dat(line)
            if len(row) > 17 and row[16]:
                if row[17]:
                    ret_qty[to_int(row[16])].append(to_int(row[17]))
    with table_path(data_dir, "catalog_sales").open("rb") as f:
        for line in f:
            row = split_dat(line)
            if len(row) > 17 and row[17]:
                center_count[to_int(row[17])] += 1
    z = z_phi = 0
    for order, repeats in center_count.items():
        vals = ret_qty.get(order, [])
        z += repeats * len(vals) * len(vals)
        z_phi += repeats * le_count(vals)
    return z, z_phi


def remove_dir_safely(path: Path, root: Path) -> None:
    path = path.resolve()
    root = root.resolve()
    if root not in path.parents:
        raise RuntimeError(f"refusing to remove unexpected path: {path}")
    if path.exists():
        shutil.rmtree(path)


def generate_table(tools_dir: Path, temp_dir: Path, scale: str, table: str) -> None:
    temp_dir.mkdir(parents=True, exist_ok=True)
    rel_dir = temp_dir.resolve().relative_to(tools_dir.resolve().parent)
    dsdgen = tools_dir / "dsdgen.exe"
    cmd = [str(dsdgen), "/f", "/dir", str(Path("..") / rel_dir), "/sc", scale, "/table", table, "/quiet", "Y"]
    subprocess.run(cmd, cwd=str(tools_dir), check=True)


def ensure_tables(tools_dir: Path, data_dir: Path, scale: str, tables: list[str]) -> None:
    for table in tables:
        if not (data_dir / f"{table}.dat").exists():
            print(f"[generate] sf={scale} table={table}", flush=True)
            generate_table(tools_dir, data_dir, scale, table)
            if not (data_dir / f"{table}.dat").exists():
                raise FileNotFoundError(data_dir / f"{table}.dat")


def compute_for_scale(tools_dir: Path, data_root: Path, scale: str, keep_existing: bool) -> list[dict[str, str | int]]:
    existing = data_root / f"sf_{scale}"
    use_existing = keep_existing and existing.exists()
    temp_dir = data_root.parent / f"tmp_jtf_posjeq_sf_{scale}"
    data_dir = existing if use_existing else temp_dir
    rows: list[dict[str, str | int]] = []
    try:
        if not use_existing:
            remove_dir_safely(temp_dir, data_root.parent)
            temp_dir.mkdir(parents=True)
            ensure_tables(tools_dir, data_dir, scale, DIM_TABLES)

        # Web group.
        if not use_existing:
            ensure_tables(tools_dir, data_dir, scale, ["web_sales", "web_returns"])
        item_prices = load_item_prices(data_dir)
        for query in ("Q12", "Q90"):
            rows.append({"scheme": "JTF-PosjEQ", "query": query, "scale": scale, "output": compute_jtf_posjeq(data_dir, query), "z": ""})
        z, z_phi = compute_q95_wh(data_dir)
        rows.append({"scheme": "PosjDD", "query": "Q95-WhLE", "scale": scale, "output": z_phi, "z": z})
        z, z_phi = compute_web_return_qty(data_dir)
        rows.append({"scheme": "PosjDD", "query": "Q95-WebReturnQtyLE", "scale": scale, "output": z_phi, "z": z})
        if not use_existing:
            for table in ("web_sales", "web_returns"):
                (data_dir / f"{table}.dat").unlink(missing_ok=True)

        # Store group.
        if not use_existing:
            ensure_tables(tools_dir, data_dir, scale, ["store_sales"])
        for query in ("Q27",):
            rows.append({"scheme": "JTF-PosjEQ", "query": query, "scale": scale, "output": compute_jtf_posjeq(data_dir, query), "z": ""})
        rows.append({"scheme": "PosjCD", "query": "Q7", "scale": scale, "output": compute_cp(data_dir, "Q7", item_prices), "z": ""})
        if not use_existing:
            (data_dir / "store_sales.dat").unlink(missing_ok=True)

        # Catalog group.
        if not use_existing:
            ensure_tables(tools_dir, data_dir, scale, ["catalog_sales", "catalog_returns"])
        rows.append({"scheme": "JTF-PosjEQ", "query": "Q99", "scale": scale, "output": compute_jtf_posjeq(data_dir, "Q99"), "z": ""})
        rows.append({"scheme": "PosjCD", "query": "Q26", "scale": scale, "output": compute_cp(data_dir, "Q26", item_prices), "z": ""})
        z, z_phi = compute_catalog_return_qty(data_dir)
        rows.append({"scheme": "PosjDD", "query": "Q49-CatalogReturnQtyLE", "scale": scale, "output": z_phi, "z": z})
        if not use_existing:
            for table in ("catalog_sales", "catalog_returns"):
                (data_dir / f"{table}.dat").unlink(missing_ok=True)
    finally:
        if not use_existing:
            remove_dir_safely(temp_dir, data_root.parent)
    return rows


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--scales", default="1,5,10,20,30")
    parser.add_argument("--tools-dir", default="tpcds/tools")
    parser.add_argument("--data-root", default="tpcds/generated")
    parser.add_argument("--out", default="tpcds/posj_output_summary.csv")
    parser.add_argument("--reuse-existing", default="1,5")
    args = parser.parse_args()

    tools_dir = Path(args.tools_dir).resolve()
    data_root = Path(args.data_root).resolve()
    scales = [s.strip() for s in args.scales.split(",") if s.strip()]
    reuse = {s.strip() for s in args.reuse_existing.split(",") if s.strip()}
    all_rows: list[dict[str, str | int]] = []
    for scale in scales:
        print(f"[scale] {scale}", flush=True)
        all_rows.extend(compute_for_scale(tools_dir, data_root, scale, scale in reuse))

    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    with out.open("w", newline="", encoding="utf-8") as f:
        writer = csv.DictWriter(f, fieldnames=["scheme", "query", "scale", "output", "z"])
        writer.writeheader()
        writer.writerows(all_rows)
    print(f"[write] {out}", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
