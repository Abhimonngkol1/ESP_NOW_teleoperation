import numpy as np
import pandas as pd
import matplotlib.pyplot as plt
import re
from pathlib import Path

# Load Unilateral (MON_DATA) metrics from CSVs
ROOT_DIR = Path(__file__).resolve().parents[2]
UNILATERAL_DIR = ROOT_DIR / 'graphical_representation' / 'Unilateral_data' / 'RTT' / 'MON_DATA'
RESULTS_DIR = ROOT_DIR / 'graphical_representation' / 'comparisons' / 'baseline_comparison'
BILATERAL_RESULTS = ROOT_DIR / 'Raw_data' / 'RTT' / 'benchmark_logs' / 'dual_dongle_bilateral_results_avg.txt'

def load_unilateral_stats():
    table1 = pd.read_csv(UNILATERAL_DIR / "Table1_Control_Loop_statistics.csv")
    table2 = pd.read_csv(UNILATERAL_DIR / "Table2_Burst_loss_statistics.csv")
    # Normalize column names for merge
    table1 = table1.rename(columns={
        'Frequency (Hz)': 'Frequency (Hz)',
        'Mean Latency (μs)': 'Mean Latency (us)',
        'Jitter (Std Dev) (μs)': 'Jitter (us)',
        'P25 (μs)': 'P25 (us)',
        'P50 (Median) (μs)': 'P50 (us)',
        'P75 (μs)': 'P75 (us)',
        'P95 (μs)': 'P95 (us)',
        'P99 (μs)': 'P99 (us)',
        'Min (μs)': 'Min (us)',
        'Max (μs)': 'Max (us)'
    })
    table2 = table2.rename(columns={
        'Frequency (Hz)': 'Frequency (Hz)',
        'Loss Rate (%)': 'Loss Rate (%)',
        'Burst-2 (pairs)': 'Burst-2',
        'Burst-3 (triplets)': 'Burst-3',
        'Burst-4 (quads)': 'Burst-4',
        'Burst-5+ (5+)': 'Burst-5+'
    })
    unilateral_stats = pd.merge(table1, table2[['Frequency (Hz)', 'Loss Rate (%)', 'Burst-2', 'Burst-3', 'Burst-4', 'Burst-5+']], on='Frequency (Hz)')
    return unilateral_stats

# Parse bilateral RTT samples from text file
def parse_bilateral_rtt_samples(filepath):
    freq_map = {100: 'rtt_samples_100Hz', 200: 'rtt_samples_200Hz', 300: 'rtt_samples_300Hz', 400: 'rtt_samples_400Hz', 500: 'rtt_samples_500Hz'}
    rtt_data = {}
    with open(filepath, 'r') as f:
        text = f.read()
    for freq, key in freq_map.items():
        # Capture the comma-separated list following the key until next key or end
        match = re.search(rf'{key}:(.*?)(?:\nrtt_samples_|\Z)', text, re.DOTALL)
        if match:
            samples_str = match.group(1).replace('\n', '').replace('\r', '').strip(',')
            samples = [int(x) for x in samples_str.split(',') if x.strip().isdigit()]
            rtt_data[freq] = np.array(samples)
    return rtt_data

# Extract loss and burst stats from the summary lines
# (already read from the first lines of the file)
def parse_bilateral_loss_burst(filepath):
    df = pd.read_csv(filepath, nrows=5)
    df = df[df['motor_id'] == 1]  # Only motor 1 for fair comparison
    df = df[['frequency_hz', 'loss_rate_percent', 'burst_2', 'burst_3', 'burst_4', 'burst_5plus']]
    df.columns = ['Frequency (Hz)', 'Loss Rate (%)', 'Burst-2', 'Burst-3', 'Burst-4', 'Burst-5+']
    return df.reset_index(drop=True)

# Compute RTT statistics
def compute_rtt_stats(rtt_data):
    stats = []
    for freq in sorted(rtt_data.keys()):
        arr = rtt_data[freq]
        if len(arr) == 0:
            continue
        stats.append({
            'Frequency (Hz)': freq,
            'Mean Latency (us)': np.mean(arr),
            'Jitter (us)': np.std(arr),
            'P25 (us)': np.percentile(arr, 25),
            'P50 (us)': np.percentile(arr, 50),
            'P75 (us)': np.percentile(arr, 75),
            'P95 (us)': np.percentile(arr, 95),
            'P99 (us)': np.percentile(arr, 99),
            'Min (us)': np.min(arr),
            'Max (us)': np.max(arr),
        })
    return pd.DataFrame(stats)

# Main analysis
unilateral_stats = load_unilateral_stats()
print(f"Loaded unilateral rows: {len(unilateral_stats)}")

RESULTS_DIR.mkdir(parents=True, exist_ok=True)
bilat_rtt = parse_bilateral_rtt_samples(BILATERAL_RESULTS)
bilat_stats = compute_rtt_stats(bilat_rtt)
bilat_loss_burst = parse_bilateral_loss_burst(BILATERAL_RESULTS)

# Merge all bilateral stats
df_bilat = pd.merge(bilat_stats, bilat_loss_burst, on='Frequency (Hz)')
print(f"Loaded bilateral rows: {len(df_bilat)}")

# Plotting
freqs = [100, 200, 300, 400, 500]
plt.figure(figsize=(10, 6))
plt.plot(unilateral_stats['Frequency (Hz)'], unilateral_stats['Mean Latency (us)'], 'o-', color='tab:blue', label='Unilateral (MON_DATA)', zorder=2)
plt.plot(df_bilat['Frequency (Hz)'], df_bilat['Mean Latency (us)'], 's-', color='tab:red', label='Bilateral', zorder=3)
plt.xlabel('Frequency (Hz)')
plt.ylabel('Mean Latency (us)')
plt.title('Mean Latency vs Frequency')
plt.legend()
plt.grid(True)
plt.tight_layout()
plt.savefig(RESULTS_DIR / 'compare_mean_latency.png')

plt.figure(figsize=(10, 6))
plt.plot(unilateral_stats['Frequency (Hz)'], unilateral_stats['Jitter (us)'], 'o-', color='tab:blue', label='Unilateral (MON_DATA)', zorder=2)
plt.plot(df_bilat['Frequency (Hz)'], df_bilat['Jitter (us)'], 's-', color='tab:red', label='Bilateral', zorder=3)
plt.xlabel('Frequency (Hz)')
plt.ylabel('Jitter (us)')
plt.title('Jitter (Std Dev) vs Frequency')
plt.legend()
plt.grid(True)
plt.tight_layout()
plt.savefig(RESULTS_DIR / 'compare_jitter.png')

plt.figure(figsize=(10, 6))
plt.plot(unilateral_stats['Frequency (Hz)'], unilateral_stats['Loss Rate (%)'], 'o-', color='tab:blue', label='Unilateral (MON_DATA)', zorder=2)
plt.plot(df_bilat['Frequency (Hz)'], df_bilat['Loss Rate (%)'], 's-', color='tab:red', label='Bilateral', zorder=3)
plt.xlabel('Frequency (Hz)')
plt.ylabel('Packet Loss Rate (%)')
plt.title('Packet Loss Rate vs Frequency')
plt.legend()
plt.grid(True)
plt.tight_layout()
plt.savefig(RESULTS_DIR / 'compare_loss_rate.png')

plt.figure(figsize=(10, 6))
plt.plot(unilateral_stats['Frequency (Hz)'], unilateral_stats['Burst-2'], 'o-', color='tab:blue', label='Unilateral Burst-2', zorder=2)
plt.plot(df_bilat['Frequency (Hz)'], df_bilat['Burst-2'], 's-', color='tab:red', label='Bilateral Burst-2', zorder=3)
plt.plot(unilateral_stats['Frequency (Hz)'], unilateral_stats['Burst-3'], 'o--', color='tab:blue', label='Unilateral Burst-3', zorder=2)
plt.plot(df_bilat['Frequency (Hz)'], df_bilat['Burst-3'], 's--', color='tab:red', label='Bilateral Burst-3', zorder=3)
plt.plot(unilateral_stats['Frequency (Hz)'], unilateral_stats['Burst-4'], 'o-.', color='tab:blue', label='Unilateral Burst-4', zorder=2)
plt.plot(df_bilat['Frequency (Hz)'], df_bilat['Burst-4'], 's-.', color='tab:red', label='Bilateral Burst-4', zorder=3)
plt.plot(unilateral_stats['Frequency (Hz)'], unilateral_stats['Burst-5+'], 'o:', color='tab:blue', label='Unilateral Burst-5+', zorder=2)
plt.plot(df_bilat['Frequency (Hz)'], df_bilat['Burst-5+'], 's:', color='tab:red', label='Bilateral Burst-5+', zorder=3)
plt.xlabel('Frequency (Hz)')
plt.ylabel('Burst Loss Count')
plt.title('Burst Loss (per 1000 packets) vs Frequency')
plt.legend()
plt.grid(True)
plt.tight_layout()
plt.savefig(RESULTS_DIR / 'compare_burst_loss.png')

# Save summary table
summary = pd.merge(unilateral_stats, df_bilat, on='Frequency (Hz)', suffixes=('_Unilateral', '_Bilateral'))
summary.to_csv(RESULTS_DIR / 'bilateral_vs_unilateral_summary.csv', index=False)
print('Plots and summary table saved.')
