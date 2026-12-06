# Analysis and figures

This directory contains source datasets, plotting scripts, and generated
figures. Comparison scripts are kept in `analysis_scripts/`; generated
comparison tables and plots are kept in `comparisons/`.

## Bilateral vs. unilateral comparison

From the repository root, run:

```bash
python graphical_representation/analysis_scripts/compare_bilateral_vs_unilateral.py
python graphical_representation/analysis_scripts/compare_bilateral_vs_unilateral_graphs.py
```

They read unilateral statistics from `Unilateral_data/RTT/MON_DATA/` and
bilateral benchmark data from `Raw_data/RTT/benchmark_logs/`. Outputs are
written to `comparisons/baseline_comparison/` and
`comparisons/bilateral_vs_unilateral/`.

The other directories preserve figures and datasets from the individual
experiments. Refer to `Raw_data/README.md` for the raw benchmark data layout.
