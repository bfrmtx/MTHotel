#ifndef MT_STATION_HPP
#define MT_STATION_HPP
#include "mt_response.hpp"
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <vector>

struct MTPlotData {
  std::vector<double> f;
  std::vector<double> value;
  std::vector<double> error;
};

class MTStation {
public:
  MTStation() = default;
  ~MTStation() = default;

  size_t addResponse(const std::shared_ptr<MTResponse> &response) {
    data.push_back(response);
    return data.size();
  }

  size_t addResponse(const MTResponse &response) {
    data.emplace_back(std::make_shared<MTResponse>(response));
    return data.size();
  }

  size_t addResponses(const std::vector<std::shared_ptr<MTResponse>> &responses) {
    for (const auto &response : responses) {
      data.push_back(response);
    }
    return data.size();
  }
  size_t addResponses(const std::vector<MTResponse> &responses) {
    for (const auto &response : responses) {
      data.emplace_back(std::make_shared<MTResponse>(response));
    }
    return data.size();
  }

  std::shared_ptr<MTResponse> getResponse(size_t index) const {
    if (index < data.size()) {
      return data[index];
    }
    return nullptr;
  }
  size_t size() const {
    return data.size();
  }

  /// @brief Collect aligned plotting vectors in response order for one independent curve.
  /// @details Omit non-finite values and their frequencies; the plotter handles gaps.
  /// Replace non-finite or negative errors with zero without removing valid values.
  /// @throws std::runtime_error on a null response or invalid plotting input.
  MTPlotData plot_data(const MTCurve curve) const {
    MTPlotData result;
    result.f.reserve(data.size());
    result.value.reserve(data.size());
    result.error.reserve(data.size());
    for (size_t i = 0; i < data.size(); ++i) {
      if (!data[i])
        throw std::runtime_error("MTStation::plot_data: null response at index " + std::to_string(i));
      const auto point = data[i]->plot_point(curve);
      if (!std::isfinite(point.value))
        continue;
      result.f.push_back(point.f);
      result.value.push_back(point.value);
      result.error.push_back(std::isfinite(point.error) && point.error >= 0 ? point.error : 0.0);
    }
    return result;
  }

  /// @brief Print response components as EDI-style debug blocks, FREQ first.
  /// @details Preserve response order and units, printing five values per line.
  /// Errors are emitted as variances; missing optional values are printed as nan.
  /// This is not a complete EDI export: metadata and coherence blocks are not emitted.
  /// @param output Destination stream, defaulting to std::cout. Its formatting is unchanged.
  /// @throws std::runtime_error on a null response or output failure.
  void print_edi_blocks(std::ostream &output = std::cout) const {
    for (size_t i = 0; i < data.size(); ++i)
      if (!data[i])
        throw std::runtime_error("MTStation::print_edi_blocks: null response at index " + std::to_string(i));
    if (data.empty())
      return;

    std::ostringstream text;
    text.imbue(std::locale::classic());
    text << std::scientific << std::setprecision(std::numeric_limits<double>::max_digits10 - 1);
    for (const std::string_view component : {"FREQ", "ZROT",
                                             "ZXXR", "ZXXI", "ZXX.VAR",
                                             "ZXYR", "ZXYI", "ZXY.VAR",
                                             "ZYXR", "ZYXI", "ZYX.VAR",
                                             "ZYYR", "ZYYI", "ZYY.VAR", "TROT",
                                             "TXR.EXP", "TXI.EXP", "TXVAR.EXP",
                                             "TYR.EXP", "TYI.EXP", "TYVAR.EXP"}) {
      std::vector<double> values;
      for (const auto &response : data)
        values.push_back(response->get_component(component));
      text << '>' << component;
      if (component.starts_with("Z") && component != "ZROT")
        text << " ROT=ZROT";
      else if (component.starts_with("T") && component != "TROT")
        text << " ROT=TROT";
      text << " //" << values.size() << '\n';
      for (size_t i = 0; i < values.size(); ++i) {
        text << ' ' << std::setw(24) << values[i];
        if ((i + 1) % 5 == 0 || i + 1 == values.size())
          text << '\n';
      }
      text << '\n';
    }
    output << text.str();
    if (!output)
      throw std::runtime_error("MTStation::print_edi_blocks: output failed");
  }

private:
  std::vector<std::shared_ptr<MTResponse>> data;
};

#endif // MT_STATION_HPP