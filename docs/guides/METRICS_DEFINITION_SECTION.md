# Metrics and Statistical Measures

## Performance Metrics Definition

For each architecture configuration $a \in \{\text{PD}, \text{EKF}, \text{Mon}\}$ and command rate $r \in \{100, 200, 300, 400, 500\}$ Hz, we collected latency samples $\{\tau_{a,r}^{(i)}\}_{i=1}^{N_{a,r}}$ over a test duration of $t_{\text{test}}$ seconds. The following metrics quantify system performance:

### Mean Latency

The average round-trip time (RTT) or control-loop latency is computed as:

$$\bar{\tau}_{a,r} = \frac{1}{N_{a,r}}\sum_{i=1}^{N_{a,r}} \tau_{a,r}^{(i)}$$

where $N_{a,r}$ is the total number of successfully received responses for architecture $a$ at rate $r$.

### Jitter (Temporal Variability)

Jitter is quantified as the sample standard deviation of latency:

$$\sigma_{a,r} = \sqrt{\frac{1}{N_{a,r}-1}\sum_{i=1}^{N_{a,r}} \bigl(\tau_{a,r}^{(i)} - \bar{\tau}_{a,r}\bigr)^2}$$

This metric captures the spread of latency values around the mean, indicating temporal variability in system response.

### Latency Percentiles

The $q$-th percentile $P_q(\tau_{a,r})$ is defined as the smallest latency value such that a fraction $q$ of samples satisfy $\tau_{a,r}^{(i)} \le P_q(\tau_{a,r})$. We report:

- **P25 (25th percentile):** Lower quartile, representing fast-case behavior
- **P50 (Median):** Central tendency, robust to outliers
- **P75 (75th percentile):** Upper quartile
- **P95 (95th percentile):** Near-worst-case latency
- **P99 (99th percentile):** Worst-case tail behavior

The interquartile range (IQR) is computed as:

$$\text{IQR}_{a,r} = P_{0.75}(\tau_{a,r}) - P_{0.25}(\tau_{a,r})$$

which provides a robust measure of spread less sensitive to extreme values than standard deviation.

### Packet Loss Rate

Packet loss is defined as the fraction of commands that did not receive a response within the timeout period:

$$L_{a,r} = 1 - \frac{N_{a,r}^{\text{received}}}{N_{a,r}^{\text{sent}}} = \frac{N_{a,r}^{\text{lost}}}{N_{a,r}^{\text{sent}}}$$

where $N_{a,r}^{\text{sent}}$ is the total number of command packets transmitted.

### Burst Loss Statistics

Consecutive packet losses form bursts of length $k$. We define:

- **Burst-2:** Pairs of consecutive lost packets
- **Burst-3:** Triplets of consecutive lost packets  
- **Burst-$k$:** Sequences of $k$ consecutive lost packets

The normalized burst rate per 1000 packets is:

$$B_{a,r}^{(k)} = \frac{n_{a,r}^{(k)}}{N_{a,r}^{\text{sent}}} \times 1000$$

where $n_{a,r}^{(k)}$ is the count of burst events of length $\ge k$.

### Control Loop Utilization Model

For on-device control implementations, the theoretical CPU utilization is modeled as:

$$U_{a,r} = \frac{C_a}{T_r}$$

where:
- $C_a$ is the average control computation time (in seconds) for architecture $a$
- $T_r = \frac{1}{r}$ is the control period corresponding to command rate $r$

When $U_{a,r} \to 1$, the system approaches deadline saturation, potentially leading to increased latency and packet loss.

## Statistical Inference

For hypothesis testing and comparative analysis, we compute the standard error of the mean:

$$\text{SE}(\bar{\tau}_{a,r}) = \frac{\sigma_{a,r}}{\sqrt{N_{a,r}}}$$

Approximate 95% confidence intervals for mean latency are constructed as:

$$\text{CI}_{0.95}(\bar{\tau}_{a,r}) = \bar{\tau}_{a,r} \pm 1.96 \cdot \text{SE}(\bar{\tau}_{a,r})$$

When comparing two architectures $a_1$ and $a_2$ at rate $r$, we consider the difference statistically meaningful if their confidence intervals do not overlap.

## Relative Performance Metrics

To quantify improvement between architectures, we define:

**Absolute improvement:**

$$\Delta\bar{\tau}_{a_1 \to a_2, r} = \bar{\tau}_{a_1,r} - \bar{\tau}_{a_2,r}$$

**Relative improvement (percentage):**

$$\delta_{a_1 \to a_2, r} = \frac{\bar{\tau}_{a_1,r} - \bar{\tau}_{a_2,r}}{\bar{\tau}_{a_1,r}} \times 100\%$$

These metrics allow for quantitative comparison of architectural choices across different operating conditions.
