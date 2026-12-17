# `branchless-crossover-c17` — Empirical Class-C Branchless Crossover Curves (`ZND-09 v1.2`)

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)
[![DOI](https://zenodo.org/badge/DOI/10.5281/zenodo.25341279.svg)](https://doi.org/10.5281/zenodo.25341279)
[![Standard: ISO C17](https://img.shields.io/badge/Standard-ISO%20C17-00599C.svg)]()
[![ORCID](https://img.shields.io/badge/ORCID-0009--0009--8291--4263-A6CE39.svg)](https://orcid.org/0009-0009-8291-4263)

Reproducible, zero-dependency ISO C17 microarchitecture benchmark accompanying **ZND-09 (`v1.2.0`, ACM/USENIX artifact evaluation guidelines)**:
> *Branchless vs. Branch-Predicted Code in ISO C17: Empirical Class-C Entropy Crossover Curves Across Modern x86-64 Predictors*  
> Author: **R. Morbeck** (Merun Labs, Brasília, DF, Brazil · ORCID [`0009-0009-8291-4263`](https://orcid.org/0009-0009-8291-4263))

## Companion Preprints (CC BY 4.0)
- **English:** [`paper/ZND-09_Branchless_Crossover_Curves_C17_EN.pdf`](paper/ZND-09_Branchless_Crossover_Curves_C17_EN.pdf)
- **Português (PT-BR):** [`paper/ZND-09_Curvas_Cruzamento_Branchless_C17_PT-BR.pdf`](paper/ZND-09_Curvas_Cruzamento_Branchless_C17_PT-BR.pdf)

## Dual-Silicon Highlights (`N = 65,536`, ABBA `r = 15`)
| Selectivity / Workload | AMD Zen 2 / MSVC 19.50 | Intel Arrow Lake / GCC 15.2 | Winner |
|---|---:|---:|---|
| `rand_p = 0%` | `0.659×` (`rIQR 1.42%`) | `0.509×` (`rIQR 2.01%`) | **Branchy** |
| `rand_p = 25%` | `2.726×` (`rIQR 1.34%`) | `6.837×` (`rIQR 1.64%`) | **Branchless** |
| **`rand_p = 50%` (Peak Entropy)** | **`4.802×`** (`rIQR 1.21%`) | **`9.789×`** (`rIQR 0.74%`) | **Branchless** |
| `rand_p = 100%` | `0.816×` (`rIQR 1.38%`) | `0.746×` (`rIQR 0.52%`) | **Branchy** |
| **`sorted_p = 50%` (Same Multiset)** | **`0.741×`** (`rIQR 4.45%`) | **`0.639×`** (`rIQR 1.96%`) | **Branchy (`15.3×` swing)** |
| `ZigZag random 50%` | `0.864×` (`pminsd/pmaxsd`) | `0.657×` (`cmov=3`) | **Idiomatic `if/else`** |

## Build & Reproduce
```bash
make all && make run && make disasm
```
```bat
build_msvc.bat
```

## License & Methodology Note
- Source code: **MIT License** ([`LICENSE`](LICENSE)). Preprints in `paper/`: **CC BY 4.0**.
- *Bare-Metal Linux v1.2 Verification ([`results/linux_arrow_lake_v12.txt`](results/linux_arrow_lake_v12.txt)):* Exact multiset parity (`PARITY_ALL_OK`), `rand_p=50% = 9.726x` (`rIQR 0.43%`), `sorted_p=50% = 0.638x`, `ZigZag = 0.643x / 0.655x`.
- *Methodology Note:* Drafting, scripting, and technical verification of this repository were AI-accelerated under human architectural direction and validated directly on bare-metal Windows and Linux hardware.
