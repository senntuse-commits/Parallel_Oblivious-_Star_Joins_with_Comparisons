**Paper PDF:** [Parallel Oblivious Star Joins with Comparisons](https://github.com/senntuse-commits/Parallel_Oblivious-_Star_Joins_with_Comparisons/blob/main/Parallel_Oblivious-_Star_Joins_with_Comparisons_Full_Version.pdf)

# Parallel Oblivious Star Joins with Comparisons

This repository contains SGX/OpenMP implementations for parallel oblivious star joins and comparison-aware extensions.  The code uses the current paper naming throughout the public files, APIs, and benchmark output.

## Naming

| Paper name | Main files | Role |
| --- | --- | --- |
| OIDA | `include/OIDA.h`, `implement/OIDA.cpp` | Oblivious indexed data assignment for equality star joins. |
| PosjCD | `include/PosjCD.h`, `implement/PosjCD.cpp` | Center-descriptive comparison star join. |
| PosjDD | `include/PosjDD.h`, `implement/PosjDD.cpp` | Double-descriptive comparison star join. |
| JTF-MWJ | `include/JTFMWJ.h`, `implement/JTFMWJ.cpp` | Multiway-join baseline. |

Projected-data defaults now use the renamed directories `tpcds/jtf_posjeq_projected`, `tpcds/posjcd_projected`, and `tpcds/posjdd_projected`.

## Layout

| Path | Contents |
| --- | --- |
| `App/` | Untrusted SGX host driver and benchmark CLI. |
| `Enclave/` | Trusted ECALL wrappers, enclave build files, and EDL declarations. |
| `include/` | Public algorithm headers and shared utilities. |
| `implement/` | Algorithm and primitive implementations. |
| `tpcds/` | Projection and scale-preparation scripts for TPC-DS workloads. |
| `experiments/memory/` | Instrumented enclave-memory experiment, raw logs, manifests, and validation tools. |

## Build

The CMake build expects the Intel SGX SDK and an OpenMP-capable compiler.

```bash
cmake -S . -B build -DSGX_MODE=HW -DSGX_DEBUG=1
cmake --build build --target app -j
```

For simulator mode:

```bash
cmake -S . -B build -DSGX_MODE=SIM -DSGX_DEBUG=1
cmake --build build --target app -j
```

## Workload Preparation

Projected workloads are generated under `tpcds/*_projected/<query>/sf_<scale>`.  The directory names remain stable even though the algorithm names have changed.

Examples:

```bash
python3 tpcds/prepare_posjcd_scales.py --query 45 --scales 1 2 3
python3 tpcds/prepare_posjdd_scales.py --query 83 --scales 1 2 3
```

## Testing with `exec.sh`

`exec.sh` is the recommended one-command test entry point. It configures CMake, builds the SGX host target `app`, and then forwards all remaining arguments to `build/App/app` from the repository root. This keeps relative projected-data paths such as `tpcds/posjcd_projected/q45/sf_1` working naturally.

Examples:

```bash
./exec.sh -PosjCD --query q45 --scale 1 --stage-profile -t 16
./exec.sh -PosjDD --query q83 --scale 1 --stage-profile -t 16
```

You can override build settings through environment variables:

```bash
SGX_MODE=SIM BUILD_TYPE=Debug ./exec.sh -PosjCD --query q45 --scale 1 --stage-profile -t 16
BUILD_DIR=build-sim SGX_MODE=SIM SGX_DEBUG=1 ./exec.sh -PosjDD --query q95 --scale 1 --stage-profile -t 16
```

Supported build overrides are `BUILD_DIR`, `SGX_MODE`, `SGX_DEBUG`, and `BUILD_TYPE`.

## Running Benchmarks

Run PosjCD:

```bash
./build/App/app -PosjCD --query q45 --scale 1 --stage-profile -t 16
```

Run PosjDD:

```bash
./build/App/app -PosjDD --query q83 --scale 1 --stage-profile -t 16
```

Useful options:

| Option | Meaning |
| --- | --- |
| `-t N` | Number of OpenMP threads requested inside the enclave. |
| `--thread-sweep 1,2,4,8,16` | Run the selected algorithm over a thread list. |
| `--stage-profile` | Print stage and primitive timing summaries. |
| `--verbose-profile` | Enable detailed enclave-side profiling logs. |
| `--jtf-posjeq-only` | For projected JTF-PosjEQ runs, skip comparison baselines. |
| `--query qXX` | Select the projected workload query. |
| `--scale N` | Select `sf_N` under the projected workload directory. |
| `--data-dir PATH` | Run directly from a projected workload directory. |

## Output

The main result rows use the format:

```text
scheme,threads,full_ms,rows,rows_check
```

With `--stage-profile`, the summary reports algorithm time, baseline time, and critical-path primitive totals for sort, expand, compact, and aggtree.  The printed scheme names are `JTF-PosjEQ`, `PosjCD`, `PosjDD`, and `JTF-MWJ`.

## Enclave-memory experiment

The TKDE revision adds an instrumented SGX experiment for CD1--CD3 and DD1--DD3 at scale factor 5 with 16 requested threads. Each workload-scheme pair was run in three independent application processes. The tracker records the maximum concurrently live requested payload of enclave-side C++ heap allocations created within the measured join-operator interval.

| Workload | Proposed (MiB) | JTF-PosjEQ+Compact (MiB) | Reduction |
| --- | ---: | ---: | ---: |
| CD1 | 5,900.4 | 6,444.4 | 8.4% |
| CD2 | 3,069.1 | 3,477.3 | 11.7% |
| CD3 | 1,220.5 | 1,357.8 | 10.1% |
| DD1 | 717.6 | 1,617.1 | 55.6% |
| DD2 | 1,686.5 | 3,237.8 | 47.9% |
| DD3 | 3,937.3 | 6,787.5 | 42.0% |

The complete 36-run archive is in [`experiments/memory/memory-cd-dd-sf5-16t-side-20261129`](experiments/memory/memory-cd-dd-sf5-16t-side-20261129/README.md). It includes raw logs, input and binary manifests, the exact instrumentation snapshot, analysis tools, and a SHA-256 inventory. The archived `full_ms` values are audit fields only because workload runners overlapped; they are not used as runtime results.

## Notes

The implementation keeps the existing oblivious primitives and SGX execution model intact.  The naming migration is a source/API/output rename; it does not replace the underlying algorithms with non-oblivious shortcuts.
