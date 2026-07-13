#!/usr/bin/env python3
"""Export the current PosjDD workloads DD1(Q83), DD2(Q95), DD3(Q81)."""

from __future__ import annotations

import argparse
import shutil
import sys
from bisect import bisect_left
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class Branch:
    table: str
    center_col: int
    key_col: int
    label: str
    value_col: int | None = None
    decimal_value: bool = False


@dataclass(frozen=True)
class DDConfig:
    name: str
    source_query: str
    center_table: str
    # The first two branches are Ta and Tb. Remaining entries are ordinary.
    branches: tuple[Branch, ...]
    predicate: str


QUERIES: dict[str, DDConfig] = {
    "q83": DDConfig(
        "q83", "TPC-DS Q83", "item",
        (
            Branch("web_returns", 0, 2, "web_returns", 14),
            Branch("catalog_returns", 0, 2, "catalog_returns", 17),
        ),
        "wr.wr_return_quantity <= cr.cr_return_quantity",
    ),
    "q95": DDConfig(
        "q95", "TPC-DS Q95", "web_returns",
        (
            Branch("web_returns", 13, 13, "web_returns", 16, True),
            Branch("web_sales", 13, 17, "web_sales", 26, True),
        ),
        "wr.wr_return_tax <= ws.ws_ext_tax",
    ),
    "q81": DDConfig(
        "q81", "TPC-DS Q81", "customer",
        (
            Branch("catalog_returns", 0, 7, "catalog_returns", 17),
            Branch("catalog_sales", 0, 3, "catalog_sales", 18),
            Branch("customer_address", 4, 0, "customer_address"),
        ),
        "cr.cr_return_quantity <= cs.cs_quantity",
    ),
}

ALIASES = {
    "dd1": "q83",
    "dd2": "q95",
    "dd3": "q81",
    "83": "q83",
    "95": "q95",
    "81": "q81",
}


def split_dat(line: str) -> list[str]:
    fields = line.rstrip("\n")
    if fields.endswith("|"):
        fields = fields[:-1]
    return fields.split("|")


def to_int(value: str) -> int:
    return int(value)


def to_scaled_decimal(value: str) -> int:
    negative = value.startswith("-")
    if negative:
        value = value[1:]
    whole, _, fraction = value.partition(".")
    result = int(whole or "0") * 100 + int((fraction + "00")[:2])
    return -result if negative else result


def table_path(data_dir: Path, table: str) -> Path:
    path = data_dir / f"{table}.dat"
    if not path.exists():
        raise FileNotFoundError(f"missing {path}")
    return path


def scale_label(scale: str) -> str:
    return "sf_" + scale.replace(".", "p")


def parse_queries(text: str) -> list[DDConfig]:
    names = [part.strip().lower() for part in text.split(",") if part.strip()]
    if not names or names == ["final"] or names == ["all"]:
        names = ["q83", "q95", "q81"]
    result: list[DDConfig] = []
    for name in names:
        canonical = ALIASES.get(name, name)
        if canonical not in QUERIES:
            raise ValueError(f"unsupported PosjDD workload: {name}")
        result.append(QUERIES[canonical])
    return result


def project_pair_branch(
    data_dir: Path, branch: Branch, path: Path
) -> tuple[dict[int, list[int]], int]:
    assert branch.value_col is not None
    values: dict[int, list[int]] = defaultdict(list)
    required = max(branch.key_col, branch.value_col)
    count = 0
    with table_path(data_dir, branch.table).open(
        "r", encoding="utf-8", errors="ignore"
    ) as src, path.open("w", encoding="utf-8") as out:
        for line in src:
            row = split_dat(line)
            if len(row) <= required or not row[branch.key_col] or not row[branch.value_col]:
                continue
            key = to_int(row[branch.key_col])
            value = (to_scaled_decimal(row[branch.value_col])
                     if branch.decimal_value else to_int(row[branch.value_col]))
            values[key].append(value)
            out.write(f"{key} {key} {value}\n")
            count += 1
    for group in values.values():
        group.sort()
    return values, count


def project_ordinary_branch(
    data_dir: Path, branch: Branch, path: Path
) -> tuple[dict[int, int], int]:
    counts: dict[int, int] = defaultdict(int)
    count = 0
    with table_path(data_dir, branch.table).open(
        "r", encoding="utf-8", errors="ignore"
    ) as src, path.open("w", encoding="utf-8") as out:
        for line in src:
            row = split_dat(line)
            if len(row) > branch.key_col and row[branch.key_col]:
                key = to_int(row[branch.key_col])
                counts[key] += 1
                out.write(f"{key} {key}\n")
                count += 1
    return counts, count


def center_rows(data_dir: Path, cfg: DDConfig):
    max_col = max(branch.center_col for branch in cfg.branches)
    with table_path(data_dir, cfg.center_table).open("r", encoding="utf-8", errors="ignore") as src:
        for line in src:
            row = split_dat(line)
            if len(row) <= max_col:
                continue
            fields = [row[branch.center_col] for branch in cfg.branches]
            if all(fields):
                yield [to_int(value) for value in fields]


def write_center_and_cardinalities(
    data_dir: Path,
    cfg: DDConfig,
    path: Path,
    left: dict[int, list[int]],
    right: dict[int, list[int]],
    ordinary: list[dict[int, int]],
) -> tuple[int, int, int]:
    center_count = 0
    equality_rows = 0
    comparison_rows = 0
    with path.open("w", encoding="utf-8") as out:
        for keys in center_rows(data_dir, cfg):
            out.write(" ".join(map(str, keys)) + "\n")
            center_count += 1
            left_values = left.get(keys[0], ())
            right_values = right.get(keys[1], ())
            multiplier = 1
            for index, counts in enumerate(ordinary, start=2):
                multiplier *= counts.get(keys[index], 0)
            if not left_values or not right_values or multiplier == 0:
                continue
            equality_rows += len(left_values) * len(right_values) * multiplier
            matches = sum(
                len(right_values) - bisect_left(right_values, value)
                for value in left_values
            )
            comparison_rows += matches * multiplier
    return center_count, equality_rows, comparison_rows


def export_case(data_dir: Path, out_dir: Path, cfg: DDConfig, scale: str) -> None:
    if out_dir.exists():
        shutil.rmtree(out_dir)
    out_dir.mkdir(parents=True)

    counts: dict[str, int] = {}
    pair_values: list[dict[int, list[int]]] = []
    ordinary_counts: list[dict[int, int]] = []
    for relation, branch in enumerate(cfg.branches, start=2):
        name = f"R{relation}_{branch.label}"
        path = out_dir / f"{name}.tbl"
        if branch.value_col is not None:
            values, count = project_pair_branch(data_dir, branch, path)
            pair_values.append(values)
        else:
            values, count = project_ordinary_branch(data_dir, branch, path)
            ordinary_counts.append(values)
        counts[name] = count

    center_name = f"R1_{cfg.center_table}"
    center_count, equality_rows, comparison_rows = write_center_and_cardinalities(
        data_dir,
        cfg,
        out_dir / f"{center_name}.tbl",
        pair_values[0],
        pair_values[1],
        ordinary_counts,
    )
    counts = {center_name: center_count, **counts}

    (out_dir / "expected.txt").write_text(f"{comparison_rows}\n", encoding="utf-8")
    with (out_dir / "stats.txt").open("w", encoding="utf-8") as stats:
        stats.write(f"query={cfg.name}\nsource_query={cfg.source_query}\nscale={scale}\n")
        stats.write(f"equality_rows={equality_rows}\ncomparison_rows={comparison_rows}\n")
        stats.write("pair_center_key_col=0\npair_right_center_key_col=1\n")
        stats.write("pair_left_key_col=0\npair_right_key_col=0\n")
        stats.write("pair_left_value_col=2\npair_right_value_col=2\n")
        stats.write("comparison=less_equal\n")
        stats.write(f"ordinary_count={max(0, len(cfg.branches) - 2)}\n")
        for index, _branch in enumerate(cfg.branches[2:]):
            stats.write(f"ordinary_{index}_child={index + 3}\n")
            stats.write(f"ordinary_{index}_center_key_col={index + 2}\n")
            stats.write(f"ordinary_{index}_child_key_col=0\n")
        stats.write(f"predicate={cfg.predicate}\n")
        for name, count in counts.items():
            stats.write(f"{name}={count}\n")
    print(f"[export] {out_dir} Z={equality_rows} Z_phi={comparison_rows}", flush=True)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--query", default="final")
    parser.add_argument("--scale", default="1")
    parser.add_argument("--data-dir", default="tpcds/tools")
    parser.add_argument("--out-root", default="tpcds/posjdd_projected")
    args = parser.parse_args()
    data_dir = Path(args.data_dir).resolve()
    out_root = Path(args.out_root).resolve()
    for query in parse_queries(args.query):
        export_case(data_dir, out_root / query.name / scale_label(args.scale),
                    query, args.scale)
    return 0


if __name__ == "__main__":
    sys.exit(main())
