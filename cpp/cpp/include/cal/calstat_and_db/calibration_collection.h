#ifndef CALIBRATION_COLLECTION_H
#define CALIBRATION_COLLECTION_H

#include "cal_base.hpp"

#include <filesystem>
#include <memory>
#include <vector>

class calibration_collection {
public:
  using calibration_ptr = std::shared_ptr<calibration>;

  /// @brief Load a legacy Metronix TXT file, converting amplitudes to mV/nT and preserving phases in degrees.
  void load_file(const std::filesystem::path &file);

  /// @brief Recursively load every case-insensitive *.txt calibration file below directory.
  void load_directory(const std::filesystem::path &directory);

  [[nodiscard]] const std::vector<calibration_ptr> &entries() const noexcept {
    return calibrations;
  }

  [[nodiscard]] std::size_t size() const noexcept {
    return calibrations.size();
  }

  std::vector<calibration_ptr> calibrations;
};

#endif // CALIBRATION_COLLECTION_H
