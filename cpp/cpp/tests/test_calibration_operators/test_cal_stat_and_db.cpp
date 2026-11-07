#include "cal/get_set_master_sql.hpp"

static_assert(sizeof(cal_statistics) > 0);

#include "cal/calstat_and_db/cal_stat_and_db.h"
#include "cal/calstat_and_db/calibration_collection.h"
#include "cal/calstat_and_db/fgs_calibration_db.h"

#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <type_traits>
#include <utility>

static_assert(std::is_same_v<decltype(std::declval<const cal_frequency_bin &>().calc_statistics()), cal_statistics>);
static_assert(std::is_same_v<decltype(std::declval<const cal_frequency_bins &>().calc_statistics()), std::vector<cal_statistics>>);
static_assert(!std::is_constructible_v<cal_frequency_bin, double, std::complex<double>>);

namespace {

void require(bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

void require_close(double actual, double expected, const char *message) {
  require(std::abs(actual - expected) < 1e-12, message);
}

void test_statistics_from_amplitudes_and_phases() {
  cal_frequency_bin bin(1.0, 1.0, 45.0);
  require(bin.add_entry(1.0, 2.0, 45.0, ChopperStatus::off), "second entry rejected");
  require(bin.add_entry(1.0, 6.0, 45.0, ChopperStatus::off), "third entry rejected");

  const auto stats = bin.calc_statistics();
  require_close(stats.frequency, 1.0, "incorrect frequency");
  require_close(stats.mean_amplitude, 3.0, "incorrect mean amplitude");
  require_close(stats.mean_phase, 45.0, "incorrect mean phase in degrees");
  require_close(stats.amplitude_standard_deviation, std::sqrt(14.0 / 3.0), "incorrect amplitude standard deviation");
  require(stats.chopper == ChopperStatus::off, "chopper state was lost from statistics");

  std::ostringstream stream;
  stream << stats;
  require(stream.str().find("frequency=1") != std::string::npos, "statistics stream output is missing frequency");
  require(stream.str().find("chopper=off") != std::string::npos, "statistics stream output is missing chopper state");
}

void test_circular_phase_statistics() {
  cal_frequency_bin bin(1.0, 2.0, 179.0);
  require(bin.add_entry(1.0, 2.0, -179.0, ChopperStatus::off), "entry rejected");

  const auto stats = bin.calc_statistics();
  require_close(stats.mean_amplitude, 2.0, "incorrect polar mean amplitude");
  require(std::abs(std::abs(stats.mean_phase) - 180.0) < 1e-12, "phase wrap was not handled");
  require_close(stats.phase_standard_deviation, std::sqrt(-2.0 * std::log(std::cos(std::acos(-1.0) / 180.0))) * 180.0 / std::acos(-1.0),
                "incorrect circular phase standard deviation in degrees");
  require_close(stats.amplitude_standard_deviation, 0.0, "incorrect amplitude standard deviation");
}

void test_statistics_stream_units() {
  const cal_statistics stats{1.0, 2.0, 90.0, 0.5, 45.0, ChopperStatus::on};
  std::ostringstream stream;
  stream << stats;
  require(stream.str() == "frequency=1, mean_amplitude=2, mean_phase=90 deg, amplitude_standard_deviation=0.5, "
                          "phase_standard_deviation=45 deg, chopper=on",
          "statistics stream output has incorrect values or units");
}

void test_compatibility_output() {
  cal_frequency_bin bin(2.0, 3.0, 90.0);
  double frequency;
  double amplitude;
  double phase;
  double amplitude_stddev;
  double phase_stddev;
  bin.calc_stat(frequency, amplitude, phase, amplitude_stddev, phase_stddev);

  require_close(frequency, 2.0, "incorrect compatibility frequency");
  require_close(amplitude, 3.0, "incorrect compatibility amplitude");
  require_close(phase, 90.0, "incorrect compatibility phase");
  require_close(amplitude_stddev, 0.0, "incorrect compatibility amplitude standard deviation");
  require_close(phase_stddev, 0.0, "incorrect compatibility phase standard deviation");
}

void test_bin_validation() {
  cal_frequency_bin bin(1.0, 2.0, 10.0, ChopperStatus::on);
  require(!bin.add_entry(2.0, 3.0, 20.0, ChopperStatus::on), "different frequency accepted");
  require(!bin.add_entry(1.0, 3.0, 20.0, ChopperStatus::off), "different chopper accepted");
  require(bin.sample_count() == 1, "rejected entries changed the bin");
  bool rejected = false;
  try {
    bin.add_entry(1.0, -1.0, 20.0, ChopperStatus::on);
  } catch (const std::invalid_argument &) {
    rejected = true;
  }
  require(rejected && bin.sample_count() == 1, "negative amplitude was not rejected");
  cal_frequency_bin zero(1.0, 0.0, 90.0);
  rejected = false;
  try {
    static_cast<void>(zero.calc_statistics());
  } catch (const std::domain_error &) {
    rejected = true;
  }
  require(rejected, "zero-amplitude phase statistics were not rejected");
}

void test_calibration_bin_aggregation() {
  calibration chopper_on_one;
  chopper_on_one.chopper = ChopperStatus::on;
  chopper_on_one.f = {1.0, 2.0};
  chopper_on_one.a = {2.0, 3.0};
  chopper_on_one.p = {0.0, 90.0};

  calibration chopper_off;
  chopper_off.chopper = ChopperStatus::off;
  chopper_off.f = {1.0, 2.0};
  chopper_off.a = {4.0, 5.0};
  chopper_off.p = {180.0, -90.0};
  const auto raw_bins = chopper_off.get_bins();
  require(raw_bins.size() == 2, "incorrect raw bin count");
  require_close(raw_bins[0].frequency, 1.0, "incorrect raw bin frequency");
  require_close(raw_bins[0].amplitude, 4.0, "incorrect raw bin amplitude");
  require_close(raw_bins[0].phase, 180.0, "incorrect raw bin phase in degrees");
  require(raw_bins[0].chopper == ChopperStatus::off, "incorrect raw bin chopper");

  calibration chopper_on_two;
  chopper_on_two.chopper = ChopperStatus::on;
  chopper_on_two.f = {1.0, 2.0};
  chopper_on_two.a = {6.0, 7.0};
  chopper_on_two.p = {0.0, 90.0};

  cal_frequency_bins bins;
  bins.add(chopper_on_one);
  bins.add(chopper_off);
  bins.add(chopper_on_two);

  require(bins.size() == 4, "frequency and chopper entries were not grouped into four bins");
  std::size_t two_sample_bins = 0;
  for (const auto &bin : bins.entries()) {
    require(bin.calc_statistics().chopper == bin.chopper_status(), "bin chopper state was lost from statistics");
    if (bin.chopper_status() == ChopperStatus::on) {
      require(bin.sample_count() == 2, "chopper-on bin has the wrong number of samples");
      ++two_sample_bins;
    } else {
      require(bin.sample_count() == 1, "chopper-off bin has the wrong number of samples");
    }
  }
  require(two_sample_bins == 2, "expected two chopper-on bins");

  const auto statistics = bins.calc_statistics();
  require(statistics.size() == 4, "expected one statistics result per bin");
  std::size_t on_statistics = 0;
  for (const auto &result : statistics) {
    if (result.chopper == ChopperStatus::on) {
      ++on_statistics;
    }
  }
  require(on_statistics == 2, "expected two chopper-on statistics results");
}

void test_txt_conversion() {
  calibration_collection collection;
  collection.load_file(std::filesystem::path(CAL_TEST_DATA_DIR) / "MFS07e502.TXT");
  require(collection.size() == 2, "expected both chopper sections");
  cal_frequency_bins bins;
  for (const auto &cal : collection.entries()) {
    require(cal->ct == CalibrationType::mtx, "TXT calibration not converted to mtx");
    require(cal->units_frequency == "Hz" && cal->units_amplitude == "mV/nT" && cal->units_phase == "degrees",
            "incorrect TXT calibration units");
    require_close(cal->f[0], 0.4, "incorrect TXT frequency");
    const bool on = cal->chopper == ChopperStatus::on;
    require_close(cal->a[0], (on ? 0.019971 : 0.010864) * 1000.0 * 0.4, "incorrect converted TXT amplitude");
    require_close(cal->p[0], on ? 89.223 : 147.34, "incorrect TXT phase");
    const auto data = cal->get_bins();
    require_close(data[0].amplitude, cal->a[0], "get_bins changed converted amplitude");
    require_close(data[0].phase, cal->p[0], "get_bins changed phase");
    bins.add(*cal);
  }
  std::size_t checked = 0;
  for (const auto &stat : bins.calc_statistics()) {
    if (std::abs(stat.frequency - 0.4) < 1e-12) {
      const bool on = stat.chopper == ChopperStatus::on;
      require_close(stat.mean_amplitude, (on ? 0.019971 : 0.010864) * 1000.0 * 0.4, "incorrect TXT bin amplitude");
      require_close(stat.mean_phase, on ? 89.223 : 147.34, "incorrect TXT bin phase");
      ++checked;
    }
  }
  require(checked == 2, "missing TXT frequency/chopper statistics");
}

void test_master_cal_database() {
  const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto directory = std::filesystem::temp_directory_path() / ("mthotel-cal-test-" + std::to_string(unique));
  if (!std::filesystem::create_directory(directory)) {
    throw std::runtime_error("Could not create a unique calibration test directory");
  }
  struct cleanup {
    std::filesystem::path directory;
    std::vector<std::filesystem::path> files;
    ~cleanup() {
      std::error_code error;
      for (const auto &file : files) {
        std::filesystem::remove(file, error);
      }
      std::filesystem::remove(directory, error);
    }
  } temporary{directory, {}};

  auto verify_read = [](const std::filesystem::path &db) {
    auto cal = std::make_shared<calibration>();
    cal->serial = 1;
    cal->chopper = ChopperStatus::on;
    get_from_master_cal reader(db);
    reader.get_master_cal(cal);
    std::vector<double> f, a, p;
    require(cal->get_master_cal(f, a, p) == 1, "incorrect master calibration row count");
    require_close(f[0], 2.0, "incorrect master calibration frequency");
    require_close(a[0], 3.0, "incorrect master calibration amplitude");
    require_close(p[0], 90.0, "incorrect master calibration phase");
  };

  auto verify_named_table = [&](const std::string &filename) {
    const auto db = directory / filename;
    temporary.files.push_back(db);
    set_to_master_cal writer(db);
    const std::vector<cal_statistics> stats{{2.0, 3.0, 90.0, 0.1, 45.0, ChopperStatus::on},
                                            {4.0, 5.0, -30.0, 0.2, 12.0, ChopperStatus::off}};
    writer.set_master_cal(stats);
    sqlite_handler handler(db);
    const auto rows = handler.sqlite_select_strs("SELECT name FROM sqlite_master WHERE type = 'table';");
    require(rows.size() == 1 && rows[0][0] == db.stem().string(), "incorrect master calibration table name");
    const auto values = handler.sqlite_select_strs("SELECT serial, chopper, f, a, p, da, dp FROM " +
                                                   sqlite_handler::quote_identifier(db.stem().string()) + " ORDER BY chopper DESC;");
    require(values.size() == 2 && values[0].size() == 7 && values[1].size() == 7, "incorrect statistics rows");
    require(values[0][0] == "1" && values[0][1] == "1" && values[1][1] == "0", "incorrect serial or chopper");
    require_close(std::stod(values[0][2]), 2.0, "incorrect stored frequency");
    require_close(std::stod(values[0][3]), 3.0, "incorrect stored amplitude");
    require_close(std::stod(values[0][4]), 90.0, "incorrect stored phase");
    require_close(std::stod(values[0][5]), 0.1, "incorrect stored amplitude deviation");
    require_close(std::stod(values[0][6]), 45.0, "incorrect stored phase deviation");
    require_close(std::stod(values[1][2]), 4.0, "incorrect stored chopper-off frequency");
    require_close(std::stod(values[1][4]), -30.0, "incorrect stored chopper-off phase");
    require_close(std::stod(values[1][6]), 12.0, "incorrect stored chopper-off phase deviation");
    verify_read(db);
  };

  verify_named_table("MFS-12e.db");
#ifndef _WIN32
  verify_named_table("sensor\"quoted.db");
#endif

  const auto legacy_db = directory / "legacy.db";
  temporary.files.push_back(legacy_db);
  sqlite_handler legacy(legacy_db);
  legacy.create_table("CREATE TABLE calibration_statistics (serial INTEGER, chopper INTEGER, f REAL, a REAL, p REAL, da REAL, dp REAL);");
  legacy.insert_calibration_statistics(1, 1, 2.0, 3.0, 90.0, 0.1, 45.0);
  verify_read(legacy_db);

  const auto mismatch_db = directory / "mismatch.db";
  temporary.files.push_back(mismatch_db);
  set_to_master_cal writer(mismatch_db);
  bool rejected = false;
  try {
    writer.set_master_cal(1, {1.0}, {1.0}, {1.0}, {1.0}, {1.0}, {});
  } catch (const std::invalid_argument &) {
    rejected = true;
  }
  require(rejected, "mismatched chopper vector was not rejected");
}

void test_fgs_calibration_databases() {
  const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
  auto dirname = std::filesystem::path(u8"mthotel-fgs-test-\u00e4-");
  dirname += std::to_string(unique);
  const auto directory = std::filesystem::temp_directory_path() / dirname;
  if (!std::filesystem::create_directory(directory)) {
    throw std::runtime_error("Could not create a unique FGS test directory");
  }
  const std::array<std::pair<std::string, double>, 5> sensors = {{{"FGS-02", 0.75}, {"FGS-03", 0.1},
                                                                  {"FGS-03e", 0.1}, {"FGS-04e", 0.1},
                                                                  {"FGS-05e", 0.143}}};
  struct cleanup {
    std::filesystem::path directory;
    std::vector<std::filesystem::path> files;
    ~cleanup() {
      std::error_code error;
      for (const auto &file : files) {
        std::filesystem::remove(file, error);
      }
      std::filesystem::remove(directory, error);
    }
  } temporary{directory, {}};
  for (const auto &[sensor, amplitude] : sensors) {
    temporary.files.push_back(directory / (sensor + ".db"));
  }

  write_fgs_calibration_databases(directory);
  for (const auto &[sensor, amplitude] : sensors) {
    const auto db = directory / (sensor + ".db");
    sqlite_handler handler(db);
    const auto rows = handler.sqlite_select_strs("SELECT serial, chopper, f, a, p, da, dp FROM " +
                                                  sqlite_handler::quote_identifier(sensor) + " ORDER BY chopper DESC, f;");
    require(rows.size() == 74, "FGS database must contain exactly 37 rows for each chopper state");
    for (std::size_t i = 0; i < rows.size(); ++i) {
      require(rows[i].size() == 7 && rows[i][0] == "1", "incorrect FGS serial or row shape");
      require(rows[i][1] == (i < 37 ? "1" : "0"), "incorrect FGS chopper pair");
      require_close(std::stod(rows[i][3]), amplitude, "incorrect FGS amplitude");
      require_close(std::stod(rows[i][4]), 0.0, "incorrect FGS phase");
      require_close(std::stod(rows[i][5]), amplitude * 0.001, "incorrect FGS amplitude deviation");
      require_close(std::stod(rows[i][6]), 0.0, "incorrect FGS phase deviation");
      if (i >= 37) {
        require_close(std::stod(rows[i][2]), std::stod(rows[i - 37][2]), "FGS chopper frequency grids differ");
      }
    }
    require_close(std::stod(rows.front()[2]), 0.000001, "incorrect FGS minimum frequency");
    require_close(std::stod(rows[36][2]), 1000.0, "incorrect FGS maximum frequency");
  }

  bool rejected = false;
  try {
    write_fgs_calibration_databases(directory);
  } catch (const std::runtime_error &) {
    rejected = true;
  }
  require(rejected, "existing FGS databases were not protected");
  sqlite_handler handler(directory / "FGS-02.db");
  const auto rows = handler.sqlite_select_strs("SELECT COUNT(*) FROM \"FGS-02\";");
  require(rows.size() == 1 && rows[0][0] == "74", "existing FGS database was changed");
}

void test_fgs_home_directory() {
#ifdef _WIN32
  struct environment_variable {
    const wchar_t *name;
    std::optional<std::wstring> original;
    explicit environment_variable(const wchar_t *name) : name(name) {
      if (const auto *value = _wgetenv(name)) {
        original = value;
      }
    }
    ~environment_variable() {
      _wputenv_s(name, original ? original->c_str() : L"");
    }
    void set(const std::wstring &value) const {
      if (_wputenv_s(name, value.c_str()) != 0) {
        throw std::runtime_error("Could not set test environment");
      }
    }
  };
  environment_variable home(L"USERPROFILE"), drive(L"HOMEDRIVE"), path(L"HOMEPATH");
  drive.set(L"");
  path.set(L"");
  const auto expected = std::filesystem::temp_directory_path();
  home.set(expected.native());
#else
  struct environment_variable {
    std::optional<std::string> original;
    environment_variable() {
      if (const auto *value = std::getenv("HOME")) {
        original = value;
      }
    }
    ~environment_variable() {
      if (original) {
        setenv("HOME", original->c_str(), 1);
      } else {
        unsetenv("HOME");
      }
    }
    void set(const std::string &value) const {
      if (setenv("HOME", value.c_str(), 1) != 0) {
        throw std::runtime_error("Could not set test environment");
      }
    }
  };
  const auto expected = std::filesystem::temp_directory_path();
  environment_variable home;
  home.set(expected.native());
#endif
  require(fgs_home_directory() == expected, "home directory was not resolved from the environment");
#ifdef _WIN32
  home.set(L"relative-home");
#else
  home.set("relative-home");
#endif
  bool rejected = false;
  try {
    static_cast<void>(fgs_home_directory());
  } catch (const std::runtime_error &) {
    rejected = true;
  }
  require(rejected, "relative home directory was accepted");
#ifdef _WIN32
  home.set(L"");
#else
  home.set("");
#endif
  rejected = false;
  try {
    static_cast<void>(fgs_home_directory());
  } catch (const std::runtime_error &) {
    rejected = true;
  }
  require(rejected, "missing home directory was accepted");
#ifdef _WIN32
  const auto root_name = expected.root_name().native();
  if (!root_name.empty()) {
    drive.set(root_name);
    path.set(expected.native().substr(root_name.size()));
    require(fgs_home_directory() == expected, "home directory fallback was not resolved");
  }
#endif
}

} // namespace

int main() {
  try {
    test_statistics_from_amplitudes_and_phases();
    test_circular_phase_statistics();
    test_statistics_stream_units();
    test_compatibility_output();
    test_bin_validation();
    test_calibration_bin_aggregation();
    test_txt_conversion();
    test_master_cal_database();
    test_fgs_calibration_databases();
    test_fgs_home_directory();
  } catch (const std::exception &error) {
    std::cerr << "test_cal_stat_and_db: " << error.what() << '\n';
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
