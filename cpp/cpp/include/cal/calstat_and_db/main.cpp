#include "cal/cal_base.hpp"
#include "cal_stat_and_db.h"
#include "calibration_collection.h"
#include "fgs_calibration_db.h"
#include "get_set_master_sql.hpp"
#include <exception>
#include <filesystem>
#include <iostream>
#include <stdexcept>

int main(int argc, char *argv[]) {

  std::filesystem::path input;
  if (argc != 2) {
    std::cerr << "Usage: cal_stat_and_db <calibration-file-or-directory \n or simply FGS>\n"
                 "FGS writes one database per sensor in the user's home directory and does not replace existing databases.\n";
    return 1;
  } else
    input = argv[1];

  if (input == "FGS") {
    try {
      const auto home = fgs_home_directory();
      write_fgs_calibration_databases(home);
      const auto utf8_home = home.u8string();
      std::cout << "Generated synthetic calibration databases for FGS sensors in "
                << std::string(utf8_home.begin(), utf8_home.end()) << '\n';
    } catch (const std::exception &error) {
      std::cerr << error.what() << '\n';
      return 1;
    }
    return 0;
  }

  std::cout << "Using input path: " << input << '\n';
  if (input.empty() || (!std::filesystem::is_directory(input) && !std::filesystem::is_regular_file(input))) {
    std::cerr << "Input path does not exist or is invalid: " << input << '\n';
    return 1;
  }

  cal_frequency_bins bins;
  std::vector<cal_statistics> statistics;
  try {
    calibration_collection calibrations;
    if (std::filesystem::is_directory(input)) {
      calibrations.load_directory(input);
    } else {
      calibrations.load_file(input);
    }
    std::cout << "Loaded " << calibrations.size() << " calibration object(s).\n";
    for (const auto &cal : calibrations.entries()) {
      std::cout << "Sensor: " << cal->sensor << ", Serial: " << cal->serial << ", Chopper: " << cal->get_chopper_status() << '\n';
      bins.add(*cal);
    }
    // less than 3 entries in a bin will be eliminated
    bins.eliminate_empty_bins();
    statistics = bins.calc_statistics();
    std::cout << "Created " << statistics.size() << " frequency/chopper statistic(s).\n";
    // Print out the statistics for each frequency/chopper bin
    for (const auto &stat : statistics) {
      std::cout << stat << '\n';
    }

    std::filesystem::path output_database_filename = input;
    std::unique_ptr<set_to_master_cal> db_creator_ptr;
    if (std::filesystem::is_directory(input)) {
      output_database_filename = std::filesystem::absolute(input);
      if (output_database_filename.filename().empty()) {
        output_database_filename = output_database_filename.parent_path();
      }
      if (output_database_filename.filename() == "." || output_database_filename.filename() == "..") {
        output_database_filename = std::filesystem::canonical(input);
      }
      if (output_database_filename.filename().empty()) {
        throw std::invalid_argument("Cannot derive a database name from the root directory");
      }
    }
    output_database_filename += ".db";
    // creates always a new database file with the derived name
    db_creator_ptr = std::make_unique<set_to_master_cal>(output_database_filename);
    db_creator_ptr->set_master_cal(statistics);
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }

  return 0;
}