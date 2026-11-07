
For a linear-phase FIR filter to have an integer sample delay, the total number of taps $N$ must be odd. Since the group delay $\tau_g$ is 

$$\tau_g = \frac{N - 1}{2}$$ 

an odd $N$ guarantees that $\tau_g$ is a whole number.

For a linear-phase FIR filter with $N = 71$ taps, the filter order is $N - 1 = 70$, and the **group delay** is

$$
\tau_g = \frac{N - 1}{2} = \frac{71 - 1}{2} = 35 \text{ samples}.
$$

## Saving coefficients

Run `julia better_filter_odd.jl` from this directory. At the save prompt, press
Enter or type `y` / `Y` to create `new_filters.db` beside the script.
Any other response exits without saving. Saving deletes any existing
`new_filters.db` before recreating it; exiting leaves it untouched.

The database contains `mtx4`, `mtx16`, and `mtx64`, each with one coefficient
per row using this schema:

```sql
CREATE TABLE "mtx4" (coeff REAL NOT NULL);
```

Read coefficients with `ORDER BY rowid` to preserve their insertion order.