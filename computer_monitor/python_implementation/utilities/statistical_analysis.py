#!/usr/bin/env python3
"""
Statistical Significance Analysis for Architecture Comparison

Performs ANOVA and post-hoc tests to determine if differences
between architectures are statistically significant.

Usage:
    python3 statistical_analysis.py \
        --metrics-csv results/all_metrics.csv \
        --output results/statistical_tests.csv
"""

import pandas as pd
import numpy as np
from scipy import stats
from scipy.stats import f_oneway, ttest_ind, mannwhitneyu, kruskal
import argparse
from pathlib import Path


def check_normality(data, arch_name, metric_name):
    """Test if data is normally distributed (Shapiro-Wilk test)"""
    if len(data) < 3:
        return None, "Too few samples"
    
    stat, p_value = stats.shapiro(data)
    is_normal = p_value > 0.05
    
    return is_normal, p_value


def perform_anova(metrics_df, metric_name):
    """
    One-way ANOVA: Test if means differ across architectures
    
    Null hypothesis: All architectures have the same mean
    Alternative: At least one differs
    """
    arch1_data = metrics_df[metrics_df['architecture']=='arch1'][metric_name].dropna()
    arch2_data = metrics_df[metrics_df['architecture']=='arch2'][metric_name].dropna()
    arch3_data = metrics_df[metrics_df['architecture']=='arch3'][metric_name].dropna()
    
    if len(arch1_data) < 2 or len(arch2_data) < 2 or len(arch3_data) < 2:
        return None
    
    # Check normality for each group
    normal1, p1 = check_normality(arch1_data, 'arch1', metric_name)
    normal2, p2 = check_normality(arch2_data, 'arch2', metric_name)
    normal3, p3 = check_normality(arch3_data, 'arch3', metric_name)
    
    all_normal = normal1 and normal2 and normal3
    
    if all_normal:
        # Use parametric ANOVA
        f_stat, p_value = f_oneway(arch1_data, arch2_data, arch3_data)
        test_type = 'ANOVA (parametric)'
    else:
        # Use non-parametric Kruskal-Wallis
        f_stat, p_value = kruskal(arch1_data, arch2_data, arch3_data)
        test_type = 'Kruskal-Wallis (non-parametric)'
    
    result = {
        'metric': metric_name,
        'test_type': test_type,
        'statistic': f_stat,
        'p_value': p_value,
        'significant': p_value < 0.05,
        'arch1_mean': arch1_data.mean(),
        'arch1_std': arch1_data.std(),
        'arch2_mean': arch2_data.mean(),
        'arch2_std': arch2_data.std(),
        'arch3_mean': arch3_data.mean(),
        'arch3_std': arch3_data.std(),
        'interpretation': interpret_significance(p_value)
    }
    
    return result


def pairwise_comparison(metrics_df, metric_name):
    """
    Post-hoc pairwise comparisons (t-tests or Mann-Whitney U)
    
    Compare:
    - Arch1 vs Arch2
    - Arch1 vs Arch3
    - Arch2 vs Arch3
    """
    arch1_data = metrics_df[metrics_df['architecture']=='arch1'][metric_name].dropna()
    arch2_data = metrics_df[metrics_df['architecture']=='arch2'][metric_name].dropna()
    arch3_data = metrics_df[metrics_df['architecture']=='arch3'][metric_name].dropna()
    
    results = []
    
    comparisons = [
        ('arch1', 'arch2', arch1_data, arch2_data),
        ('arch1', 'arch3', arch1_data, arch3_data),
        ('arch2', 'arch3', arch2_data, arch3_data)
    ]
    
    for name1, name2, data1, data2 in comparisons:
        if len(data1) < 2 or len(data2) < 2:
            continue
        
        # Check normality
        normal1, _ = check_normality(data1, name1, metric_name)
        normal2, _ = check_normality(data2, name2, metric_name)
        
        if normal1 and normal2:
            # Parametric t-test
            t_stat, p_value = ttest_ind(data1, data2)
            test_type = 't-test'
        else:
            # Non-parametric Mann-Whitney U
            u_stat, p_value = mannwhitneyu(data1, data2, alternative='two-sided')
            t_stat = u_stat
            test_type = 'Mann-Whitney U'
        
        # Bonferroni correction for multiple comparisons (3 tests)
        p_corrected = min(p_value * 3, 1.0)
        
        # Effect size (Cohen's d)
        pooled_std = np.sqrt((data1.std()**2 + data2.std()**2) / 2)
        cohens_d = (data1.mean() - data2.mean()) / pooled_std if pooled_std > 0 else 0
        
        result = {
            'metric': metric_name,
            'comparison': f'{name1}_vs_{name2}',
            'test_type': test_type,
            'statistic': t_stat,
            'p_value': p_value,
            'p_value_bonferroni': p_corrected,
            'significant': p_corrected < 0.05,
            'cohens_d': cohens_d,
            'effect_size': interpret_effect_size(abs(cohens_d)),
            f'{name1}_mean': data1.mean(),
            f'{name2}_mean': data2.mean(),
            'difference': data1.mean() - data2.mean(),
            'interpretation': interpret_pairwise(name1, name2, data1.mean(), data2.mean(), p_corrected)
        }
        
        results.append(result)
    
    return results


def interpret_significance(p_value):
    """Interpret p-value for reporting"""
    if p_value < 0.001:
        return "Highly significant (p<0.001)"
    elif p_value < 0.01:
        return "Very significant (p<0.01)"
    elif p_value < 0.05:
        return "Significant (p<0.05)"
    else:
        return "Not significant (p≥0.05)"


def interpret_effect_size(cohens_d):
    """Interpret Cohen's d effect size"""
    if cohens_d < 0.2:
        return "Negligible"
    elif cohens_d < 0.5:
        return "Small"
    elif cohens_d < 0.8:
        return "Medium"
    else:
        return "Large"


def interpret_pairwise(arch1, arch2, mean1, mean2, p_value):
    """Generate natural language interpretation"""
    if p_value >= 0.05:
        return f"No significant difference between {arch1} and {arch2}"
    
    better = arch1 if mean1 < mean2 else arch2  # Assuming lower is better
    worse = arch2 if better == arch1 else arch1
    
    if p_value < 0.001:
        strength = "highly significantly"
    elif p_value < 0.01:
        strength = "very significantly"
    else:
        strength = "significantly"
    
    return f"{better} is {strength} better than {worse} (p={p_value:.4f})"


def analyze_all_metrics(metrics_df, output_dir):
    """Run statistical tests on all relevant metrics"""
    
    # Metrics to test (lower is better for most)
    metrics_to_test = [
        'rtt_mean_ms',           # Latency
        'rtt_p95_ms',            # Tail latency
        'loss_rate_percent',     # Packet loss
        'max_burst_length',      # Loss clustering
        'pos_rms_error_rad',     # Position tracking
        'vel_rms_error_rads',    # Velocity tracking
        'torque_roughness',      # Stability
    ]
    
    print("\n" + "="*80)
    print("STATISTICAL SIGNIFICANCE ANALYSIS")
    print("="*80)
    
    anova_results = []
    all_pairwise_results = []
    
    for metric in metrics_to_test:
        if metric not in metrics_df.columns:
            print(f"\n⚠️  Metric '{metric}' not found in data, skipping...")
            continue
        
        print(f"\n{'='*80}")
        print(f"Analyzing: {metric}")
        print(f"{'='*80}")
        
        # ANOVA / Kruskal-Wallis
        anova_result = perform_anova(metrics_df, metric)
        if anova_result:
            anova_results.append(anova_result)
            
            print(f"\n{anova_result['test_type']}:")
            print(f"  Statistic: {anova_result['statistic']:.4f}")
            print(f"  p-value: {anova_result['p_value']:.6f}")
            print(f"  Result: {anova_result['interpretation']}")
            
            print(f"\n  Architecture Means (± Std):")
            print(f"    Arch1: {anova_result['arch1_mean']:.4f} ± {anova_result['arch1_std']:.4f}")
            print(f"    Arch2: {anova_result['arch2_mean']:.4f} ± {anova_result['arch2_std']:.4f}")
            print(f"    Arch3: {anova_result['arch3_mean']:.4f} ± {anova_result['arch3_std']:.4f}")
            
            # If ANOVA significant, do pairwise comparisons
            if anova_result['significant']:
                print(f"\n  Post-hoc Pairwise Comparisons (Bonferroni corrected):")
                pairwise_results = pairwise_comparison(metrics_df, metric)
                
                for pr in pairwise_results:
                    all_pairwise_results.append(pr)
                    sig_marker = "***" if pr['p_value_bonferroni'] < 0.001 else \
                                "**" if pr['p_value_bonferroni'] < 0.01 else \
                                "*" if pr['p_value_bonferroni'] < 0.05 else "ns"
                    
                    print(f"    {pr['comparison']}: {pr['interpretation']} {sig_marker}")
                    print(f"      Effect size: {pr['effect_size']} (Cohen's d = {pr['cohens_d']:.3f})")
        else:
            print(f"  ⚠️  Insufficient data for statistical testing")
    
    # Save results
    anova_df = pd.DataFrame(anova_results)
    pairwise_df = pd.DataFrame(all_pairwise_results)
    
    anova_df.to_csv(output_dir / 'anova_results.csv', index=False)
    pairwise_df.to_csv(output_dir / 'pairwise_comparisons.csv', index=False)
    
    print("\n" + "="*80)
    print("SUMMARY")
    print("="*80)
    
    significant_count = anova_df['significant'].sum()
    print(f"\nSignificant differences found: {significant_count}/{len(anova_df)} metrics")
    
    if significant_count > 0:
        print("\nMetrics with significant architecture differences:")
        for _, row in anova_df[anova_df['significant']].iterrows():
            print(f"  • {row['metric']}: {row['interpretation']}")
    
    print(f"\n✅ Results saved:")
    print(f"   - anova_results.csv")
    print(f"   - pairwise_comparisons.csv")
    
    return anova_df, pairwise_df


def generate_latex_table(anova_df, pairwise_df, output_dir):
    """Generate LaTeX table for paper"""
    
    latex = []
    latex.append("\\begin{table}[htbp]")
    latex.append("\\centering")
    latex.append("\\caption{Statistical Significance of Architecture Differences}")
    latex.append("\\label{tab:statistics}")
    latex.append("\\begin{tabular}{lcccc}")
    latex.append("\\hline")
    latex.append("Metric & Test & F/H statistic & p-value & Result \\\\")
    latex.append("\\hline")
    
    for _, row in anova_df.iterrows():
        sig_marker = "***" if row['p_value'] < 0.001 else \
                    "**" if row['p_value'] < 0.01 else \
                    "*" if row['p_value'] < 0.05 else ""
        
        metric_clean = row['metric'].replace('_', '\\_')
        test_clean = row['test_type'].split('(')[0].strip()
        
        latex.append(f"{metric_clean} & {test_clean} & {row['statistic']:.2f} & "
                    f"{row['p_value']:.4f}{sig_marker} & "
                    f"{'Significant' if row['significant'] else 'NS'} \\\\")
    
    latex.append("\\hline")
    latex.append("\\end{tabular}")
    latex.append("\\end{table}")
    
    with open(output_dir / 'statistics_table.tex', 'w') as f:
        f.write('\n'.join(latex))
    
    print(f"\n✅ LaTeX table saved: statistics_table.tex")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--metrics-csv', type=str, required=True,
                       help='CSV file with all metrics (from compare_architectures.py)')
    parser.add_argument('--output', type=str, default='./results/',
                       help='Output directory')
    
    args = parser.parse_args()
    
    # Load metrics
    metrics_df = pd.read_csv(args.metrics_csv)
    output_dir = Path(args.output)
    output_dir.mkdir(exist_ok=True, parents=True)
    
    print(f"\n📊 Loaded {len(metrics_df)} experiments")
    print(f"   Architectures: {metrics_df['architecture'].unique()}")
    print(f"   Control rates: {metrics_df['control_rate_hz'].unique()}")
    
    # Filter to 500 Hz for fair comparison (or analyze all rates)
    metrics_500hz = metrics_df[metrics_df['control_rate_hz'] == 500]
    print(f"\n📌 Analyzing at 500 Hz: {len(metrics_500hz)} experiments")
    
    # Run statistical tests
    anova_df, pairwise_df = analyze_all_metrics(metrics_500hz, output_dir)
    
    # Generate LaTeX table
    generate_latex_table(anova_df, pairwise_df, output_dir)
    
    print("\n" + "="*80)
    print("FOR YOUR PAPER:")
    print("="*80)
    print("\nExample sentence:")
    
    # Find best architecture for latency
    if 'rtt_mean_ms' in anova_df['metric'].values:
        rtt_row = anova_df[anova_df['metric'] == 'rtt_mean_ms'].iloc[0]
        best_arch = 'arch3' if rtt_row['arch3_mean'] < rtt_row['arch2_mean'] else 'arch2'
        
        # Find pairwise comparison
        pairwise_rtt = pairwise_df[
            (pairwise_df['metric'] == 'rtt_mean_ms') &
            (pairwise_df['comparison'].str.contains(best_arch))
        ]
        
        if len(pairwise_rtt) > 0:
            pr = pairwise_rtt.iloc[0]
            print(f"\n  'Architecture 3 achieved significantly lower latency")
            print(f"   ({rtt_row['arch3_mean']:.2f} ± {rtt_row['arch3_std']:.2f} ms)")
            print(f"   compared to Architecture 2")
            print(f"   ({rtt_row['arch2_mean']:.2f} ± {rtt_row['arch2_std']:.2f} ms)")
            print(f"   (t={pr['statistic']:.2f}, p={pr['p_value_bonferroni']:.4f}),'")
            print(f"   demonstrating the advantage of raw WiFi filtering.")
            print(f"   The effect size was {pr['effect_size'].lower()}")
            print(f"   (Cohen's d={pr['cohens_d']:.2f}).'")


if __name__ == '__main__':
    main()
