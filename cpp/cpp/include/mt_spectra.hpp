#ifndef MT_SPECTRA_HPP
#define MT_SPECTRA_HPP

#include "mt_response.hpp"

class MTSpectra {
public:
  MTSpectra() = default;
  MTSpectra(const Eigen::MatrixXcd &s, double avgt = 1.0, double avgf = 1.0, std::optional<double> rotspec = std::nullopt, double f = 0.0, double bw = 0.0) : S(s), avgt(avgt), avgf(avgf), rotspec(rotspec), f(f), bw(bw) {}
  MTSpectra(const SPCResponse_struct &spc) : S(spc.S), avgt(spc.avgt), avgf(spc.avgf), rotspec(spc.rotspec), f(spc.f), bw(spc.bw) {}
  ~MTSpectra() = default;

  // here we have the members of SPCResponse_struct as members of MTSpectra
  Eigen::MatrixXcd S;
  double avgt = 1.0;             ///< Number of independent averages in time (not seconds).
  double avgf = 1.0;             ///< Number of independent averages in frequency.
  std::optional<double> rotspec; ///< Degrees from true north; absent means measurement directions.
  double f = 0.0;                ///< Center frequency in Hz.
  double bw = 0.0;               ///< Half-power bandwidth in Hz.
};

#endif // MT_SPECTRA_HPP
