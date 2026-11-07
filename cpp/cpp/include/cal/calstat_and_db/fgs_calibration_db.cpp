#include "fgs_calibration_db.h"

#include "cal_base.hpp"
#include "get_set_master_sql.hpp"

#include <array>
#include <cmath>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
std::string path_utf8(const std::filesystem::path &path) {
  const auto utf8 = path.u8string();
  return std::string(utf8.begin(), utf8.end());
}
} // namespace

std::filesystem::path fgs_home_directory() {
  std::filesystem::path home;
#ifdef _WIN32
  if (const wchar_t *profile = _wgetenv(L"USERPROFILE"); profile && *profile) {
    home = profile;
  } else {
    const wchar_t *drive = _wgetenv(L"HOMEDRIVE");
    const wchar_t *path = _wgetenv(L"HOMEPATH");
    if (drive && *drive && path && *path) {
      home = std::wstring(drive) + path;
    }
  }
#else
  if (const char *value = std::getenv("HOME"); value && *value) {
    home = value;
  }
#endif
  if (home.empty() || !home.is_absolute() || !std::filesystem::is_directory(home)) {
    throw std::runtime_error("Cannot determine a valid absolute user home directory");
  }
  return home;
}

void write_fgs_calibration_databases(const std::filesystem::path &directory) {
  const std::array<std::string, 5> sensors = {"FGS-02", "FGS-03", "FGS-03e", "FGS-04e", "FGS-05e"};
  constexpr int serial = 1;
  constexpr double relative_error = 0.001;

  if (!std::filesystem::is_directory(directory)) {
    throw std::invalid_argument("FGS output path is not a directory: " + path_utf8(directory));
  }
  for (const auto &sensor : sensors) {
    const auto path = directory / (sensor + ".db");
    if (std::filesystem::exists(path)) {
      throw std::runtime_error("FGS database already exists, refusing to replace it: " + path_utf8(path));
    }
  }

  for (const auto &sensor : sensors) {
    std::vector<double> f, a, p, da, dp;
    std::vector<int> chopper;
    for (const auto status : {ChopperStatus::on, ChopperStatus::off}) {
      calibration cal(sensor, serial, status, CalibrationType::mtx);
      cal.set_input_div(ADU::div_8);
      cal.gen_freqs(0.000001, 1000.0, 4);
      cal.gen_synthetic_cal({});
      cal.theo_to_data();
      const auto bins = cal.get_bins();
      if (bins.empty()) {
        throw std::runtime_error("No synthetic calibration data generated for " + sensor);
      }
      for (const auto &bin : bins) {
        f.push_back(bin.frequency);
        a.push_back(bin.amplitude);
        p.push_back(bin.phase);
        da.push_back(std::abs(bin.amplitude) * relative_error);
        dp.push_back(std::abs(bin.phase) * relative_error);
        chopper.push_back(cal.get_chopper_status_int());
      }
    }
    set_to_master_cal writer(directory / (sensor + ".db"));
    writer.set_master_cal(serial, f, a, p, da, dp, chopper);
  }
}
