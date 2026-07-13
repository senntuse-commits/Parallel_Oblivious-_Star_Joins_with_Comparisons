**Paper PDF:** [Parallel_Oblivious_Acyclic_Joins_for_TEE_based_Encrypted_Databases_Full_Version.pdf](https://github.com/senntuse-commits/Parallel_Oblivious-_Star_Joins_with_Comparisons/blob/main/Parallel_Oblivious-_Star_Joins_with_Comparisons_Full_Version.pdf)

# Parallel Oblivious Star Joins with Comparisons

This repository contains SGX/OpenMP implementations for parallel oblivious star joins and comparison-aware extensions.  The code uses the current paper naming throughout the public files, APIs, and benchmark output.

## Naming

| Paper name | Main files | Role |
| --- | --- | --- |
| OIDA | `include/OIDA.h`, `implement/OIDA.cpp` | Oblivious indexed data assignment for equality star joins. |
| OIDADD | `include/OIDADD.h`, `implement/OIDADD.cpp` | DD-aware oblivious indexed data assignment. |
| JTF-PosjEQ | `include/JTF-PosjEQ.h`, `implement/JTF-PosjEQ.cpp`, `implement/JTF-PosjEQDegrees.cpp` | Equality-only star join baseline used by the comparison algorithms. |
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

## Running Benchmarks

Run equality-only JTF-PosjEQ:

```bash
./build/App/app -JTF-PosjEQ --query q12 --scale 1 --stage-profile -t 16
```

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

## Notes

The implementation keeps the existing oblivious primitives and SGX execution model intact.  The naming migration is a source/API/output rename; it does not replace the underlying algorithms with non-oblivious shortcuts.