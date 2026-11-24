#ifndef MT_RESPONSE_HPP
#define MT_RESPONSE_HPP
#include <complex>
using std::complex;

#include "mt_base.hpp"
#include <Eigen/Dense>
#include <cmath>
#include <complex>
#include <iostream>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

// Define standard MT complex 2x2 tensor type
using MTImpedance = Eigen::Matrix2cd;
using MTErr = Eigen::Matrix2d; // Define standard MT error tensor type (optional)
using Tipper = Eigen::RowVector2cd;
using TipperErr = Eigen::RowVector2d; // Tipper vector error type (optional)
using coherency = Eigen::RowVector2d; // Coherency vector type (optional) between ExHy and EyHx
using ei = Eigen::Index;              // (instead of writing Eigen::Index everywhere)

enum class MTCurve {
  rhoa_xx,        ///< Apparent resistivity XX component in tab XX-YY top
  rhoa_xy,        ///< Apparent resistivity XY component in tab XY-XY top
  rhoa_yx,        ///< Apparent resistivity YX component in tab XY-XY top
  rhoa_yy,        ///< Apparent resistivity YY component in tab XX-YY top
  phi_xx,         ///< Phase XX component in tab XX-YY bottom
  phi_xy,         ///< Phase XY component in tab XY-XY bottom
  phi_yx,         ///< Phase YX component in tab XY-XY bottom
  phi_yy,         ///< Phase YY component in tab XX-YY bottom
  tx_ampl,        ///< Induction vector x amplitude in Tipper tab
  tx_phase,       ///< Induction vector x phase in degrees in Tipper tab
  ty_ampl,        ///< Induction vector y amplitude in Tipper tab
  ty_phase,       ///< Induction vector y phase in degrees in Tipper  tab
  coherence_exhy, ///< Coherency between Ex and Hy in Coh tab
  coherence_eyhx, ///< Coherency between Ey and Hx in Coh tab
  skew,           ///< Skew in tab Skew left axis
  skew_strike,    ///< Skew strike in tab Skew right axis
  anisotropy      ///< Anisotropy in tab Anisotropy
};

struct MTPlotPoint {
  double f;
  double value; // one of the values corresponding to MTCurve
  double error; // Standard deviation, not variance
};

struct MTResponse_struct {
  MTImpedance Z;   // unit mV/(km*nT) like in SEG EDI, can be converted to SI using fieldUnitsToSI()
  MTErr Z_err;     // Error tensor (optional), standard deviations
  Tipper T;        // Tip vector (optional)
  TipperErr T_err; // Tip vector error (optional), standard deviations
  coherency C = coherency::Constant(std::numeric_limits<double>::quiet_NaN());
  double f; // Hz, this value can't be negative or zero
};

/// @brief One spectral estimate, using S(i,j) = <channel_i * conjugate(channel_j)>.
/// @details EDI adapter axes use Hx, Hy, Hz, Ex, Ey, Ez, remote order. Missing spectra are NaN.
struct SPCResponse_struct {
  Eigen::MatrixXcd S;
  double avgt = 1.0;              ///< Number of independent averages in time (not seconds).
  double avgf = 1.0;              ///< Number of independent averages in frequency.
  std::optional<double> rotspec;  ///< Degrees from true north; absent means measurement directions.
  double f = 0.0;                 ///< Center frequency in Hz.
  double bw = 0.0;                ///< Half-power bandwidth in Hz.
};

class MTResponse {
public:
  // here we have MTResponse_struct members as individual members
  MTImpedance Z; // EDI field units or SI Ohms; SI is required by apparentResistivity()
  MTErr Z_err;   // Error tensor (optional), standard deviations
  Tipper T = Tipper::Constant(std::complex<double>(std::numeric_limits<double>::quiet_NaN(),
                                                   std::numeric_limits<double>::quiet_NaN()));
  TipperErr T_err = TipperErr::Constant(std::numeric_limits<double>::quiet_NaN());
  coherency C = coherency::Constant(std::numeric_limits<double>::quiet_NaN()); // Coherency vector (optional) between ExHy and EyHx
  double f;                                                                    // Hz, this value can't be negative or zero
  double zrot = 0;                                                             // Z rotation angle in degrees
  double trot = 0;                                                             // Tipper rotation angle in degrees
  double bw;                                                                   // Bandwidth in Hz
  double avgt;                                                                 // Averaging time in seconds
  double rotspec;                                                              // ?
  // end of MTResponse_struct members as individual members
  static constexpr Eigen::Index xx = 0;    ///< Zxx component, also for error
  static constexpr Eigen::Index xy = 1;    ///< Zxy component, also for error
  static constexpr Eigen::Index yx = 2;    ///< Zyx component, also for error
  static constexpr Eigen::Index yy = 3;    ///< Zyy component, also for error
  static constexpr Eigen::Index tx = 0;    ///< Tip x component, also for error
  static constexpr Eigen::Index ty = 1;    ///< Tip y component, also for error
  static constexpr Eigen::Index cexhy = 0; ///< Coherency x component, has no error associated
  static constexpr Eigen::Index ceyhx = 1; ///< Coherency y component, has no error associated

  explicit MTResponse(const MTResponse_struct &response) : Z(response.Z), Z_err(response.Z_err), T(response.T), T_err(response.T_err), C(response.C), f(response.f) {}

  MTResponse(const MTImpedance &z_mat, double freq) : Z(z_mat), f(freq) {
    Z_err = MTErr::Zero();
  }
  MTResponse(const MTImpedance &z_mat, double freq, const MTErr &z_err) : Z(z_mat), f(freq), Z_err(z_err) {}
  MTResponse(const MTImpedance &z_mat, double freq, const MTErr &z_err, const Tipper &t, const TipperErr &t_err) : Z(z_mat), f(freq), Z_err(z_err), T(t), T_err(t_err) {}
  MTResponse(const std::complex<double> &zxx, const std::complex<double> &zxy,
             const std::complex<double> &zyx, const std::complex<double> &zyy,
             double &freq, double zrot_angle = 0) : Z((MTImpedance() << zxx, zxy, zyx, zyy).finished()), f(freq), zrot(zrot_angle) {
    if (f <= 0)
      throw std::invalid_argument("Frequency must be positive.");
    Z_err = MTErr::Zero();
  }

  void add_tipper(const Tipper &t, const TipperErr &t_err) {
    T = t;
    T_err = t_err;
  }
  void add_tipper(const complex<double> &tx, const complex<double> &ty, const double &errtx, const double &errty, const double &trot_angle = 0) {
    T << tx, ty;
    T_err << errtx, errty;
    trot = trot_angle;
  }

  void add_Z_rotation(double angle) {
    zrot = angle;
  }
  void add_T_rotation(double angle) {
    trot = angle;
  }
  double get_Z_rotation() const {
    return zrot;
  }
  double get_T_rotation() const {
    return trot;
  }

  MTResponse() : Z(MTImpedance::Zero()), Z_err(MTErr::Zero()), f(0.0), zrot(0), trot(0) {}

  void set_Z_Error(const MTErr &error) {
    Z_err = error;
  }
  /// @brief Set the error tensor using individual components, standard deviations, not! variances
  /// @param errxx Error in the xx component, standard deviation
  /// @param errxy Error in the xy component, standard deviation
  /// @param erryx Error in the yx component, standard deviation
  /// @param erryy Error in the yy component, standard deviation
  void set_Z_Error(const double &errxx, const double &errxy,
                   const double &erryx, const double &erryy) {
    Z_err << errxx, errxy, erryx, erryy;
  }

  void set_T_Error(const TipperErr &error) {
    T_err = error;
  }
  void set_T_Error(const double &errtx, const double &errty) {
    T_err << errtx, errty;
  }
  void setFrequency(double freq) {
    if (freq <= 0)
      throw std::invalid_argument("Frequency must be positive.");
    f = freq;
  }
  MTErr getError() const {
    return Z_err;
  }

  /// @brief Calculate a plotting point, interpreting impedance and its errors in EDI field units.
  /// @details Resistivity is in Ohm-m; phases and Swift strike are in degrees.
  /// YX phase is shifted by +180 degrees. Anisotropy is |Zxy|/|Zyx|.
  /// Errors assume independent real/imaginary parts with equal stored standard deviation.
  /// Missing or undefined values/errors are NaN; coherence errors are zero, while
  /// skew, strike and anisotropy have no estimated error (NaN).
  /// Invalid input errors become NaN here; MTStation::plot_data replaces them with zero.
  /// @throws std::runtime_error on an invalid frequency or unknown curve.
  MTPlotPoint plot_point(const MTCurve curve) const {
    if (!std::isfinite(f) || f <= 0)
      throw std::runtime_error("MTResponse::plot_point: invalid frequency");
    const auto missing = std::numeric_limits<double>::quiet_NaN();
    const double degrees = 180.0 / M_PI;
    const auto standard_deviation = [&](const double error) {
      return std::isfinite(error) && error >= 0 ? error : missing;
    };
    const auto polar_point = [&](const std::complex<double> value, const double error, const bool phase) -> MTPlotPoint {
      const auto sigma = standard_deviation(error);
      if (!std::isfinite(value.real()) || !std::isfinite(value.imag()))
        return {f, missing, missing};
      const auto amplitude = std::abs(value);
      if (phase) {
        if (amplitude == 0)
          return {f, missing, missing};
        return {f, std::arg(value) * degrees, sigma / amplitude * degrees};
      }
      return {f, amplitude, amplitude == 0 ? missing : sigma};
    };

    ei row = 0, col = 0;
    switch (curve) {
    case MTCurve::rhoa_xx:
    case MTCurve::phi_xx:
      break;
    case MTCurve::rhoa_xy:
    case MTCurve::phi_xy:
      col = 1;
      break;
    case MTCurve::rhoa_yx:
    case MTCurve::phi_yx:
      row = 1;
      break;
    case MTCurve::rhoa_yy:
    case MTCurve::phi_yy:
      row = col = 1;
      break;
    case MTCurve::tx_ampl:
    case MTCurve::tx_phase:
      return polar_point(T(0), T_err(0), curve == MTCurve::tx_phase);
    case MTCurve::ty_ampl:
    case MTCurve::ty_phase:
      return polar_point(T(1), T_err(1), curve == MTCurve::ty_phase);
    case MTCurve::coherence_exhy:
      return {f, C(0), 0.0};
    case MTCurve::coherence_eyhx:
      return {f, C(1), 0.0};
    case MTCurve::skew:
      return {f, swiftSkew(), missing};
    case MTCurve::skew_strike:
      return {f, swiftStrike() * degrees, missing};
    case MTCurve::anisotropy: {
      const auto denominator = std::abs(Z(1, 0));
      return {f, denominator > 0 ? std::abs(Z(0, 1)) / denominator : missing, missing};
    }
    default:
      throw std::runtime_error("MTResponse::plot_point: unknown curve");
    }

    const bool phase = curve == MTCurve::phi_xx || curve == MTCurve::phi_xy ||
                       curve == MTCurve::phi_yx || curve == MTCurve::phi_yy;
    if (phase) {
      auto point = polar_point(Z(row, col), Z_err(row, col), true);
      if (curve == MTCurve::phi_yx)
        point.value += 180.0;
      return point;
    }
    const auto sigma = standard_deviation(Z_err(row, col));
    const auto value = Z(row, col);
    if (!std::isfinite(value.real()) || !std::isfinite(value.imag()))
      return {f, missing, missing};
    const double factor = 0.2 / f; // EDI field units: rhoa = 0.2 * |Z|^2 / f.
    return {f, factor * std::norm(value), 2.0 * factor * std::abs(value) * sigma};
  }

  /// @brief Get a scalar by EDI block name, preserving stored impedance units.
  /// @details Supports FREQ, ZROT, TROT, impedance R/I/.VAR and tipper R.EXP/I.EXP/VAR.EXP.
  /// Variance components are squared standard deviations; missing values remain NaN.
  /// @throws std::runtime_error if the component name is unknown.
  double get_component(const std::string_view component) const {
    if (component == "FREQ")
      return f;
    if (component == "ZROT")
      return zrot;
    if (component == "TROT")
      return trot;
    if (component == "ZXXR")
      return Z(0, 0).real();
    if (component == "ZXXI")
      return Z(0, 0).imag();
    if (component == "ZXX.VAR")
      return Z_err(0, 0) * Z_err(0, 0);
    if (component == "ZXYR")
      return Z(0, 1).real();
    if (component == "ZXYI")
      return Z(0, 1).imag();
    if (component == "ZXY.VAR")
      return Z_err(0, 1) * Z_err(0, 1);
    if (component == "ZYXR")
      return Z(1, 0).real();
    if (component == "ZYXI")
      return Z(1, 0).imag();
    if (component == "ZYX.VAR")
      return Z_err(1, 0) * Z_err(1, 0);
    if (component == "ZYYR")
      return Z(1, 1).real();
    if (component == "ZYYI")
      return Z(1, 1).imag();
    if (component == "ZYY.VAR")
      return Z_err(1, 1) * Z_err(1, 1);
    if (component == "TXR.EXP")
      return T(0).real();
    if (component == "TXI.EXP")
      return T(0).imag();
    if (component == "TXVAR.EXP")
      return T_err(0) * T_err(0);
    if (component == "TYR.EXP")
      return T(1).real();
    if (component == "TYI.EXP")
      return T(1).imag();
    if (component == "TYVAR.EXP")
      return T_err(1) * T_err(1);
    throw std::runtime_error("MTResponse::get_component: unknown EDI component: " + std::string(component));
  }

  // Convert field units [mV/(km*nT)] to SI [Ohm] if needed
  static MTImpedance fieldUnitsToSI(const MTImpedance &Z_field) {
    // 1 mV/(km*nT) = 1e-3 V / (1e3 m * 1e-9 T) = 1e3 V/(m*T) -> * MU_0 for Ohm
    return Z_field / (1e3 * mue0);
  }

  // Apparent resistivity in Ohm-m (expects Z in SI units: Ohms)
  Eigen::Matrix2d apparentResistivity() const {
    double omega = 2.0 * M_PI * f;
    Eigen::Matrix2d rho_a;
    for (ei i = 0; i < 2; ++i) {
      for (ei j = 0; j < 2; ++j) {
        rho_a(i, j) = std::norm(Z(i, j)) / (omega * mue0);
      }
    }
    return rho_a;
  }

  /// @brief Impedance phase in degrees
  Eigen::Matrix2d phaseDegrees() const {
    Eigen::Matrix2d phi;
    for (ei i = 0; i < 2; ++i) {
      for (ei j = 0; j < 2; ++j) {
        phi(i, j) = std::arg(Z(i, j)) * (180.0 / M_PI);
      }
    }
    return phi;
  }

  /// @brief Rotate tensor clockwise by angle theta (in radians) North -> East
  /// @param theta_rad Rotation angle in radians
  /// @return Rotated ImpedanceTensor
  MTResponse_struct rotate(double theta_rad) const {
    Eigen::Matrix2d R;
    double c = std::cos(theta_rad);
    double s = std::sin(theta_rad);
    R << c, s,
        -s, c;

    // Cast R to complex for matrix multiplication
    MTImpedance R_c = R.cast<std::complex<double>>();
    MTImpedance Z_rot = R_c * Z * R_c.transpose();
    // Rotate error tensor as well if needed
    MTErr Z_err_rot = R * Z_err * R.transpose();
    Tipper T_rot = T * R_c.transpose();
    TipperErr T_err_rot = T_err * R.transpose();

    // Coherence for rotated channel pairs requires spectra that are not stored here.
    const coherency C_rot = theta_rad == 0 ? C : coherency::Constant(std::numeric_limits<double>::quiet_NaN());
    return MTResponse_struct{Z_rot, Z_err_rot, T_rot, T_err_rot, C_rot, f};
  }

  /// @brief Swift Skew: |Zxx + Zyy| / |Zxy - Zyx| (dimensionless 3D indicator)
  /// @return Swift Skew value (dimensionless)
  double swiftSkew() const {
    const auto num = Z(0, 0) + Z(1, 1);
    const auto den = std::abs(Z(0, 1) - Z(1, 0));
    return den > 0 ? std::abs(num) / den : std::numeric_limits<double>::quiet_NaN();
  }

  /// @brief Berdichevsky Invariant: 0.5 * (Zxy - Zyx)
  /// @return Berdichevsky Invariant (complex)
  std::complex<double> berdichevskyInvariant() const {
    return 0.5 * (Z(xy, xy) - Z(yx, yx));
  }

  /// @brief Estimate 2D Swift Strike angle (in radians)
  /// @return Swift Strike angle in radians
  double swiftStrike() const {
    const auto difference = Z(0, 0) - Z(1, 1);
    const auto sum = Z(0, 1) + Z(1, 0);
    const auto num = difference * std::conj(sum);
    const double den = std::norm(difference) - std::norm(sum);
    if (num.real() == 0 && den == 0)
      return std::numeric_limits<double>::quiet_NaN();
    return 0.25 * std::atan2(2.0 * num.real(), den);
  }
};

#endif // MT_RESPONSE_HPP