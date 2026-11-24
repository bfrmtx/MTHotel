#ifndef EDI_MT_ADAPTER_HPP
#define EDI_MT_ADAPTER_HPP

#include "edi.hpp"
#include "mt_station.hpp"

/// Adapt the new parser's immutable data to MTStation's response and spectra types.
/// Field units and frequency order are retained. No spectra-to-impedance calculation is performed.
class edi_mt_adapter {
public:
  explicit edi_mt_adapter(const edi_file &file) : source(file) {}
  edi_mt_adapter(edi_file &&) = delete;

  /// Convert variances to standard deviations and retain ZROT/TROT without rotating.
  /// Missing impedance omits that frequency; absent errors are zero and absent tipper/coherence is NaN.
  std::vector<MTResponse> getResponses() const {
    if (!source.mt())
      return {};
    const auto &data = *source.mt();
    const auto &frequencies = data.frequencies();
    const auto empty = empty_value();
    const auto missing = std::numeric_limits<double>::quiet_NaN();
    const auto column = [&](const std::string &name, const std::string &rotation) -> const numeric_record * {
      const auto found = data.components().find(name);
      if (found == data.components().end())
        return nullptr;
      const auto &reference = std::get<std::string>(found->second.option("ROT"));
      if (!reference.empty()) {
        if (reference != rotation)
          throw std::runtime_error("edi_mt_adapter: unsupported rotation reference in " + name + ": " + reference);
        if (!data.components().contains(reference))
          throw std::runtime_error("edi_mt_adapter: missing rotation column: " + reference);
      }
      return &found->second;
    };
    column("FREQ", "");
    const std::array<const numeric_record *, 4> zr{
        column("ZXXR", "ZROT"), column("ZXYR", "ZROT"), column("ZYXR", "ZROT"), column("ZYYR", "ZROT")};
    const std::array<const numeric_record *, 4> zi{
        column("ZXXI", "ZROT"), column("ZXYI", "ZROT"), column("ZYXI", "ZROT"), column("ZYYI", "ZROT")};
    const std::array<const numeric_record *, 4> zv{
        column("ZXX.VAR", "ZROT"), column("ZXY.VAR", "ZROT"), column("ZYX.VAR", "ZROT"), column("ZYY.VAR", "ZROT")};
    const std::array<const numeric_record *, 2> tr{column("TXR.EXP", "TROT"), column("TYR.EXP", "TROT")};
    const std::array<const numeric_record *, 2> ti{column("TXI.EXP", "TROT"), column("TYI.EXP", "TROT")};
    const std::array<const numeric_record *, 2> tv{column("TXVAR.EXP", "TROT"), column("TYVAR.EXP", "TROT")};
    const auto zrot = column("ZROT", "");
    const auto trot = column("TROT", "");
    const auto coherence = [&](const std::string &electric, const std::string &magnetic) -> const numeric_record * {
      const auto e = data.options().find(electric);
      const auto h = data.options().find(magnetic);
      if (e == data.options().end() || h == data.options().end())
        return nullptr;
      const auto &e_text = std::get<std::string>(e->second);
      const auto &h_text = std::get<std::string>(h->second);
      if (e_text.empty() || h_text.empty())
        return nullptr;
      const auto e_id = edi_detail::canonical_id(e_text), h_id = edi_detail::canonical_id(h_text);
      for (const auto &record : data.coherences()) {
        const auto a = edi_detail::canonical_id(std::get<std::string>(record.option("MEAS1")));
        const auto b = edi_detail::canonical_id(std::get<std::string>(record.option("MEAS2")));
        if ((a == e_id && b == h_id) || (a == h_id && b == e_id))
          return &record;
      }
      return nullptr;
    };
    const std::array<const numeric_record *, 2> coh{coherence("EX", "HY"), coherence("EY", "HX")};
    const auto scalar = [&](const numeric_record *record, Eigen::Index i, double absent) {
      const auto n = record ? record->samples()[i] : absent;
      return is_missing(n, empty) ? missing : n;
    };
    const auto complex_value = [&](const numeric_record *real, const numeric_record *imag, Eigen::Index i) {
      const auto r = scalar(real, i, missing), im = scalar(imag, i, missing);
      return std::isfinite(r) && std::isfinite(im) ? std::complex<double>{r, im}
                                                 : std::complex<double>{missing, missing};
    };
    const auto error = [&](const numeric_record *variance, Eigen::Index i) {
      const auto n = scalar(variance, i, 0.0);
      if (n < 0)
        throw std::runtime_error("edi_mt_adapter: negative variance in " + variance->kind());
      return std::sqrt(n);
    };
    std::vector<MTResponse> result;
    result.reserve(static_cast<std::size_t>(frequencies.size()));
    for (Eigen::Index i = 0; i < frequencies.size(); ++i) {
      if (frequencies[i] <= 0 || is_missing(frequencies[i], empty))
        throw std::runtime_error("edi_mt_adapter: invalid frequency");
      MTResponse response;
      response.f = frequencies[i];
      bool complete = true;
      for (std::size_t component = 0; component < zr.size(); ++component) {
        const auto row = static_cast<Eigen::Index>(component / 2), col = static_cast<Eigen::Index>(component % 2);
        response.Z(row, col) = complex_value(zr[component], zi[component], i);
        response.Z_err(row, col) = error(zv[component], i);
        complete = complete && std::isfinite(response.Z(row, col).real());
      }
      for (std::size_t component = 0; component < tr.size(); ++component) {
        const auto index = static_cast<Eigen::Index>(component);
        response.T[index] = complex_value(tr[component], ti[component], i);
        response.T_err[index] = error(tv[component], i);
        const auto c = scalar(coh[component], i, missing);
        if (c < 0)
          throw std::runtime_error("edi_mt_adapter: negative coherence");
        response.C[index] = std::isfinite(c) ? std::min(1.0, c) : missing;
      }
      response.zrot = scalar(zrot, i, 0.0);
      response.trot = scalar(trot, i, 0.0);
      if (complete)
        result.push_back(std::move(response));
    }
    return result;
  }

  /// Normalize axes to Hx, Hy, Hz, Ex, Ey, Ez, remote order only at the adapter boundary.
  /// The parser's declared ID order and original matrices remain unchanged.
  std::vector<MTSpectra> getSpectra() const {
    if (!source.spectral())
      return {};
    const auto &data = *source.spectral();
    const auto empty = empty_value();
    const auto missing = std::numeric_limits<double>::quiet_NaN();
    const std::array<std::string, 9> order{"HX", "HY", "HZ", "EX", "EY", "EZ", "RHX", "RHY", "RHZ"};
    std::vector<Eigen::Index> axes;
    for (std::size_t i = 0; i < data.measurements().size(); ++i)
      axes.push_back(static_cast<Eigen::Index>(i));
    const auto rank = [&](Eigen::Index i) {
      const auto &type = data.measurements()[static_cast<std::size_t>(i)].channel_type();
      return std::find(order.begin(), order.end(), type) - order.begin();
    };
    std::stable_sort(axes.begin(), axes.end(), [&](auto a, auto b) { return rank(a) < rank(b); });
    std::vector<MTSpectra> result;
    result.reserve(data.frames().size());
    for (const auto &frame : data.frames()) {
      MTSpectra spectrum;
      spectrum.f = edi_detail::required_number(frame.option("FREQ"), "SPECTRA FREQ");
      spectrum.bw = edi_detail::required_number(frame.option("BW"), "SPECTRA BW");
      spectrum.avgt = edi_detail::required_number(frame.option("AVGT"), "SPECTRA AVGT");
      spectrum.avgf = edi_detail::required_number(frame.option("AVGF"), "SPECTRA AVGF");
      for (const auto n : {spectrum.f, spectrum.bw, spectrum.avgt, spectrum.avgf})
        if (n <= 0 || is_missing(n, empty))
          throw std::runtime_error("edi_mt_adapter: invalid spectral parameters");
      if (const auto rotation = std::get_if<double>(&frame.option("ROTSPEC"))) {
        if (is_missing(*rotation, empty))
          throw std::runtime_error("edi_mt_adapter: invalid ROTSPEC");
        spectrum.rotspec = *rotation;
      }
      spectrum.S.resize(frame.matrix().rows(), frame.matrix().cols());
      for (std::size_t row = 0; row < axes.size(); ++row) {
        for (std::size_t col = 0; col < axes.size(); ++col) {
          auto n = frame.matrix()(axes[row], axes[col]);
          if (is_missing(n.real(), empty) || is_missing(n.imag(), empty))
            n = {missing, row == col ? 0.0 : missing};
          spectrum.S(static_cast<Eigen::Index>(row), static_cast<Eigen::Index>(col)) = n;
        }
      }
      result.push_back(std::move(spectrum));
    }
    return result;
  }

private:
  static bool is_missing(double n, double empty) {
    return !std::isfinite(n) || n == empty || std::abs(n) >= treat_as_out_of_range;
  }
  double empty_value() const { return edi_detail::required_number(source.header().option("EMPTY"), "HEAD EMPTY"); }
  const edi_file &source;
};

#endif // EDI_MT_ADAPTER_HPP
