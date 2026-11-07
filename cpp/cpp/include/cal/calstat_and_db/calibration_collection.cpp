#include "calibration_collection.h"

#include "read_cal_xml.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

std::string lowercase(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(), [](const unsigned char character) {
    return static_cast<char>(std::tolower(character));
  });
  return value;
}

std::vector<ChopperStatus> chopper_sections(const std::filesystem::path &file) {
  std::ifstream input(file);
  if (!input) {
    throw std::runtime_error("Cannot open calibration file: " + file.string());
  }

  bool has_on = false;
  bool has_off = false;
  std::string line;
  while (std::getline(input, line)) {
    line = lowercase(std::move(line));
    has_on = has_on || line.find("chopper on") != std::string::npos;
    has_off = has_off || line.find("chopper off") != std::string::npos;
  }

  std::vector<ChopperStatus> sections;
  if (has_on) {
    sections.emplace_back(ChopperStatus::on);
  }
  if (has_off) {
    sections.emplace_back(ChopperStatus::off);
  }
  return sections;
}

bool is_txt_calibration_file(const std::filesystem::path &file) {
  return lowercase(file.extension().string()) == ".txt";
}

void validate_calibration(const calibration &calibration, const std::filesystem::path &file, const ChopperStatus chopper) {
  if (calibration.f.empty() || calibration.f.size() != calibration.a.size() || calibration.f.size() != calibration.p.size()) {
    const char *chopper_name = chopper == ChopperStatus::on ? "on" : "off";
    throw std::runtime_error("No valid chopper-" + std::string(chopper_name) + " calibration data read from: " + file.string());
  }
  if (calibration.ct != CalibrationType::mtx || calibration.units_frequency != "Hz" ||
      calibration.units_amplitude != "mV/nT" || calibration.units_phase != "degrees") {
    throw std::runtime_error("Calibration was not converted to Metronix units: " + file.string());
  }
}

} // namespace

void calibration_collection::load_file(const std::filesystem::path &file) {
  if (!std::filesystem::exists(file) || !std::filesystem::is_regular_file(file)) {
    throw std::invalid_argument("Calibration path is not a regular file: " + file.string());
  }
  if (!is_txt_calibration_file(file)) {
    throw std::invalid_argument("Calibration file must have a .txt extension: " + file.string());
  }

  const auto canonical_file = std::filesystem::canonical(file);
  read_cal reader;
  const auto sections = chopper_sections(canonical_file);
  if (sections.empty()) {
    throw std::runtime_error("No 'Chopper On' or 'Chopper Off' section found in calibration file: " + canonical_file.string());
  }
  for (const auto chopper : sections) {
    auto calibration = reader.read_std_mtx_txt(canonical_file, chopper);
    validate_calibration(*calibration, canonical_file, chopper);
    calibration->file_path_in = canonical_file;
    calibrations.emplace_back(std::move(calibration));
  }
}

void calibration_collection::load_directory(const std::filesystem::path &directory) {
  if (!std::filesystem::exists(directory) || !std::filesystem::is_directory(directory)) {
    throw std::invalid_argument("Calibration path is not a directory: " + directory.string());
  }

  std::vector<std::filesystem::path> files;
  for (const auto &entry : std::filesystem::recursive_directory_iterator(directory)) {
    if (entry.is_regular_file() && is_txt_calibration_file(entry.path()) && !chopper_sections(entry.path()).empty()) {
      files.emplace_back(entry.path());
    }
  }
  std::sort(files.begin(), files.end());

  for (const auto &file : files) {
    load_file(file);
  }
}
