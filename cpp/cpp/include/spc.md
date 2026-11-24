# Magnetotelluric (MT) SEG EDI `>=SPECTRASECT` Reference & Formulas

## 1. SEG EDI Spectral Matrix Layout (`NCHAN × NCHAN`)
For a spectral density matrix $\mathbf{S}$ with elements $S_{ij} = \langle \text{chan}_i \, \text{chan}_j^* \rangle$:
* **Diagonal ($i = j$):** Real auto-power spectra $\langle A A^* \rangle$
* **Lower-left triangle ($i > j$):** **Real** part $\text{Re}(S_{ij})$
* **Upper-right triangle ($i < j$):** **Imaginary** part $\text{Im}(S_{ij})$
* **Hermitian symmetry:** $S_{ji} = S_{ij}^*$

### Standard Channel Ordering (7-Channel Remote Reference)
* **0:** $H_x$ (local)
* **1:** $H_y$ (local)
* **2:** $H_z$ (local)
* **3:** $E_x$ (local)
* **4:** $E_y$ (local)
* **5:** $R_x$ (remote $H_x$)
* **6:** $R_y$ (remote $H_y$)

---

## 2. Remote-Reference Impedance & Tipper (Gamble et al., 1979)

Define the cross-spectral submatrices between local fields and remote reference fields $\mathbf{R} = [R_x, R_y]^T$:

$$\mathbf{S}_{ER} = \begin{pmatrix} S_{E_x R_x} & S_{E_x R_y} \\ S_{E_y R_x} & S_{E_y R_y} \end{pmatrix}, \quad \mathbf{S}_{HR} = \begin{pmatrix} S_{H_x R_x} & S_{H_x R_y} \\ S_{H_y R_x} & S_{H_y R_y} \end{pmatrix}, \quad \mathbf{S}_{ZR} = \begin{pmatrix} S_{H_z R_x} & S_{H_z R_y} \end{pmatrix}$$

### Impedance Tensor ($\mathbf{Z}$) and Tipper ($\mathbf{T}$)
$$\mathbf{Z} = \mathbf{S}_{ER} \mathbf{S}_{HR}^{-1}, \qquad \mathbf{T} = \mathbf{S}_{ZR} \mathbf{S}_{HR}^{-1}$$

*(Note: For single-site processing without remote reference, replace $\mathbf{R}$ with local $\mathbf{H} = [H_x, H_y]^T$.)*

---

## 3. Statistical Error Bars Using `BW` and `AVGT`

1. **Effective Degrees of Freedom ($\nu$) & Stacked Segments ($N_{\text{seg}}$):**
   $$\nu = 2 \cdot \text{BW} \cdot \text{AVGT}, \qquad N_{\text{seg}} = \text{BW} \cdot \text{AVGT} = \frac{\nu}{2}$$

2. **Residual Error Power ($\sigma_{\epsilon, i}^2$) for $i \in \{E_x, E_y\}$:**
   $$\sigma_{\epsilon, i}^2 = S_{E_i E_i} - 2\,\text{Re}\left( Z_{i x} S_{H_x E_i} + Z_{i y} S_{H_y E_i} \right) + \left( \mathbf{Z} \mathbf{S}_{HH} \mathbf{Z}^\dagger \right)_{ii}$$
   *(where $\dagger$ is conjugate transpose and $S_{H_x E_i} = S_{E_i H_x}^*$)*

3. **Remote-Reference Covariance Weight Matrix ($\mathbf{W}$):**
   Let $\mathbf{A} = \mathbf{S}_{HR}^{-1}$ and $\mathbf{S}_{RR} = \begin{pmatrix} S_{R_x R_x} & S_{R_x R_y} \\ S_{R_y R_x} & S_{R_y R_y} \end{pmatrix}$:
   $$\mathbf{W} = \mathbf{A}^\dagger \mathbf{S}_{RR} \mathbf{A}$$

4. **Variance & 1-Sigma Standard Error of $Z_{ij}$:**
   $$\text{Var}(Z_{ij}) = \frac{\sigma_{\epsilon, i}^2 \cdot W_{jj}}{N_{\text{seg}}} = \frac{2 \, \sigma_{\epsilon, i}^2 \cdot W_{jj}}{\nu}$$
   $$\delta Z_{ij} = \sqrt{\text{Var}(Z_{ij})}$$

---

## 4. Unit Conversion & Rotation Notes
* **Apparent Resistivity ($\rho_a$) from Field Units ($\frac{\text{mV/km}}{\text{nT}}$):**
  $$\rho_a = \frac{0.2}{f} |Z_{\text{field}}|^2 \quad [\Omega\cdot\text{m}]$$
* **Field Units to SI ($\Omega$):** $Z_{\text{SI}} = 4\pi \times 10^{-4} \, Z_{\text{field}}$
* **Coordinate Rotation:** If `ROTSPEC` $\neq 0$ (e.g., `ROTSPEC=-024`), rotate $\mathbf{Z}$ back to geographic North by $\theta = -\text{ROTSPEC}$:
  $$\mathbf{Z}_{\text{geo}} = \mathbf{R}(\theta)\,\mathbf{Z}\,\mathbf{R}^T(\theta)$$

