#ifndef CAL_STAT_AND_DB_H
#define CAL_STAT_AND_DB_H

#include "cal_base.hpp"
#include "mini_math.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <vector>

class cal_frequency_bin {
public:
  /// @param phase Phase in degrees.
  cal_frequency_bin(const double f, const double amplitude, const double phase, const ChopperStatus chopper = ChopperStatus::off) :
      freq(validate_frequency(f)), chopper(chopper) {
    validate_amplitude(amplitude);
    samples.push_back({amplitude, phase});
  }

  cal_frequency_bin(const cal_frequency_bin_data_ &data) :
      cal_frequency_bin(data.frequency, data.amplitude, data.phase, data.chopper) {
  }

  cal_frequency_bin() = delete; // Default constructor is deleted to enforce initialization with frequency and calibration data.

  /// @param phase Phase in degrees.
  bool add_entry(const double f, const double amplitude, const double phase, const ChopperStatus entry_chopper) {
    if (!are_equal_relative(freq, f) || chopper != entry_chopper) {
      return false;
    }

    validate_amplitude(amplitude);
    samples.push_back({amplitude, phase});
    return true;
  }

  bool add_entry(const cal_frequency_bin_data_ &data) {
    return add_entry(data.frequency, data.amplitude, data.phase, data.chopper);
  }

  [[nodiscard]] cal_statistics calc_statistics() const {
    const double count = static_cast<double>(samples.size());
    double amplitude_sum = 0.0;
    double phase_sine_sum = 0.0;
    double phase_cosine_sum = 0.0;
    for (const auto &sample : samples) {
      if (sample.amplitude == 0.0) {
        throw std::domain_error("Cannot calculate phase statistics from zero-amplitude calibration");
      }
      amplitude_sum += sample.amplitude;
      const double phase_radians = sample.phase * std::numbers::pi / 180.0;
      phase_sine_sum += std::sin(phase_radians);
      phase_cosine_sum += std::cos(phase_radians);
    }

    const double mean_amplitude = amplitude_sum / count;
    double amplitude_sum_squared_difference = 0.0;
    for (const auto &sample : samples) {
      amplitude_sum_squared_difference += std::pow(sample.amplitude - mean_amplitude, 2);
    }
    const double phase_resultant_length = std::clamp(std::hypot(phase_sine_sum, phase_cosine_sum) / count, 0.0, 1.0);
    const double mean_phase = phase_resultant_length == 0.0 ? 0.0 : std::atan2(phase_sine_sum, phase_cosine_sum) * 180.0 / std::numbers::pi;
    const double phase_standard_deviation =
        phase_resultant_length == 0.0 ? std::numeric_limits<double>::infinity() :
                                        std::sqrt(-2.0 * std::log(phase_resultant_length)) * 180.0 / std::numbers::pi;

    return {freq,
            mean_amplitude,
            mean_phase,
            std::sqrt(amplitude_sum_squared_difference / count),
            phase_standard_deviation,
            chopper};
  }

  /// @brief Output frequency, amplitude, phase and their deviations; phase values are in degrees.
  void calc_stat(double &f, double &a, double &p, double &da, double &dp) const {
    const auto result = calc_statistics();
    f = result.frequency;
    a = result.mean_amplitude;
    p = result.mean_phase;
    da = result.amplitude_standard_deviation;
    dp = result.phase_standard_deviation;
  }

  [[nodiscard]] std::size_t sample_count() const noexcept {
    return samples.size();
  }

  [[nodiscard]] ChopperStatus chopper_status() const noexcept {
    return chopper;
  }

private:
  static double validate_frequency(const double f) {
    if (f < 1E-12) {
      throw std::invalid_argument("Frequency too small");
    }
    if (f > 1E12) {
      throw std::invalid_argument("Frequency too large");
    }
    return f;
  }

  static void validate_amplitude(const double amplitude) {
    if (amplitude < 0.0) {
      throw std::invalid_argument("Calibration amplitude cannot be negative");
    }
  }

  struct sample {
    double amplitude;
    double phase;
  };

  double freq;
  std::vector<sample> samples;
  ChopperStatus chopper;
};

class cal_frequency_bins {
public:
  void add(const calibration &calibration) {
    for (const auto &data : calibration.get_bins()) {
      add(data);
    }
  }

  void add(const cal_frequency_bin_data_ &data) {
    for (auto &bin : bins) {
      if (bin.add_entry(data)) {
        return;
      }
    }
    bins.emplace_back(data);
  }

  [[nodiscard]] const std::vector<cal_frequency_bin> &entries() const noexcept {
    return bins;
  }

  [[nodiscard]] std::size_t size() const noexcept {
    return bins.size();
  }

  /// @brief Calculate statistics for each frequency/chopper bin.
  /// @return A vector of statistics for each bin.

  [[nodiscard]] std::vector<cal_statistics> calc_statistics() const {
    std::vector<cal_statistics> results;
    results.reserve(bins.size());
    for (const auto &bin : bins) {
      results.emplace_back(bin.calc_statistics());
    }
    return results;
  }
  /// @brief eliminate empty bins with less than 3 entries.
  void eliminate_empty_bins() {
    bins.erase(std::remove_if(bins.begin(), bins.end(),
                              [](const cal_frequency_bin &bin) { return bin.sample_count() < 3; }),
               bins.end());
  }

private:
  std::vector<cal_frequency_bin> bins;
};

#endif // CAL_STAT_AND_DB_H
