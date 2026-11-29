# CD+DD enclave-memory experiment

This package preserves the formal memory experiment used for the TKDE revision. It contains 36 runs: six workloads, two schemes per workload, and three independent application processes per scheme.

## Measurement

- Hardware SGX, scale factor 5, and 16 requested OpenMP threads.
- CD1--CD3 are Q7, Q18, and Q45 and compare PosjCD with JTF-PosjEQ+Compact.
- DD1--DD3 are Q83, Q95, and Q81 and compare PosjDD with JTF-PosjEQ+Compact.
- The instrumented enclave tracks the requested payload of C++ heap allocations created within the join-operator interval. It sums the requested sizes of tracked allocations that remain live and reports the maximum.
- The interval starts after the input tables and public query metadata have been restored, immediately before scheme-specific processing, and ends after the filtered result has been materialized. Allocations already live at entry are excluded.
- Tracker and allocator metadata, host memory, and EPC residency are excluded. The metric therefore does not measure paging.
- Sizes use 1 MiB = 2^20 bytes.

Workload runners overlapped in time, with at most three active at once, to reduce experiment turnaround. Consequently, `full_ms` is retained only as an audit field and must not be used as a performance result: it is affected by cross-process CPU contention. Each process has its own enclave and tracker, so this overlap does not change the requested-payload counters reported here.

## Validated result

| Workload | Proposed (MiB) | JTF-PosjEQ+Compact (MiB) | Reduction |
|---|---:|---:|---:|
| CD1 | 5,900.4 | 6,444.4 | 8.4% |
| CD2 | 3,069.1 | 3,477.3 | 11.7% |
| CD3 | 1,220.5 | 1,357.8 | 10.1% |
| DD1 | 717.6 | 1,617.1 | 55.6% |
| DD2 | 1,686.5 | 3,237.8 | 47.9% |
| DD3 | 3,937.3 | 6,787.5 | 42.0% |

`tools/analyze_memory_results.py` validated exactly 36 rows, all expected output cardinalities, scheme/workload pairings, scales, thread counts, repeat identifiers, and heap-counter invariants. For every workload-scheme pair, all three peak values and allocation counts are identical. All 36 package-relative raw-log paths exist and match the SHA-256 values recorded in `results.csv`.

All runs used the same binaries:

- App: `4dc233abc88d65e5ad65c0ed389a12c6dcefa5817be8178239082ba0b6d50c1e`
- Signed enclave: `13733da7b4defa3aa552c406b0da84419fde996433edb99a1527915b1d3d3bbc`

The preserved experiment tools have these hashes:

- `tools/run_memory_experiment.py`: `e43c6a0c747bcef3f7a4c3c7bc15e1093e99dcf3b2a94bac4fb8fb619aea4591`
- `tools/analyze_memory_results.py`: `b7484750827dffa9622c5b317cbf24e1485b7412bcf5995d52475d2461c181ad`

## Package layout

- `results.csv`: combined 36-row result table; `raw_log` paths resolve from this package root.
- `summary.csv` and `reductions.csv`: strict analyzer outputs.
- `validation.txt`: human-readable analyzer report.
- `tools/`: exact runner and analyzer used for archival and validation.
- `workloads/`: six complete original result directories, each with raw logs, input and binary manifests, environment capture, instrumentation patch, and source snapshot.
- `checksums.sha256`: SHA-256 inventory for every other file in the package.

To reproduce the validation from this directory:

```bash
python3 tools/analyze_memory_results.py results.csv \
  --summary-out summary.csv \
  --reductions-out reductions.csv
```
