#ifndef GET_SET_MASTER_SQL_HPP
#define GET_SET_MASTER_SQL_HPP
#include "cal_base.hpp"
#include "sqlite_handler.hpp"
#include <algorithm>
#include <filesystem>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

/// \brief Class to retrieve calibration data from a SQLite database
class get_from_master_cal {
public:
  get_from_master_cal(const std::filesystem::path &db_path) {
    if (!std::filesystem::exists(db_path)) {
      std::ostringstream err_str(__func__, std::ios_base::ate);
      err_str << ":: db file does not exist -> " << db_path;
      throw std::runtime_error(err_str.str());
    }
    if (!std::filesystem::is_regular_file(db_path)) {
      std::ostringstream err_str(__func__, std::ios_base::ate);
      err_str << ":: db file is not a regular file -> " << db_path;
      throw std::runtime_error(err_str.str());
    }
    this->master_cal = std::make_unique<sqlite_handler>(db_path);
    this->table_name = db_path.stem().string();
  }
  ~get_from_master_cal() = default;

  void get_master_cal(std::shared_ptr<calibration> &cal) {
    auto sensor = cal->sensor;
    auto chopper = cal->chopper;
    // get chopper status as integer from enum
    int chopper_status = static_cast<int>(chopper);
    std::vector<std::vector<double>> fap;
    try {
      const auto tables = this->master_cal->sqlite_select_strs("SELECT name FROM sqlite_master WHERE type = 'table';");
      const auto named_table = std::find_if(tables.begin(), tables.end(), [this](const auto &row) {
        return !row.empty() && row.front() == this->table_name;
      });
      const std::string &selected_table = named_table == tables.end() ? legacy_table_name : this->table_name;
      this->sql_query = "SELECT f, a, p FROM " + sqlite_handler::quote_identifier(selected_table) + " WHERE serial = " + std::to_string(cal->serial) +
                        " AND chopper = " + std::to_string(chopper_status) + ";";
      fap = this->master_cal->sqlite_vector_three_doubles_column(this->sql_query);
      if (fap.empty()) {
        std::ostringstream err_str(__func__, std::ios_base::ate);
        err_str << ":: no master cal found for sensor -> " << sensor;
      }
    } catch (const std::exception &e) {
      std::ostringstream err_str(__func__, std::ios_base::ate);
      err_str << ":: error getting master cal for sensor -> " << sensor << " -> " << e.what();
      throw std::runtime_error(err_str.str());
    }
    std::vector<double> f, a, p;
    master_cal->vec_vec_to_three_vec(fap, f, a, p);
    cal->set_master_cal(f, a, p);
    this->sql_query.clear();
  }

private:
  std::unique_ptr<sqlite_handler> master_cal;
  std::string sql_query;
  std::string table_name;
  const std::string legacy_table_name = "calibration_statistics";

  // std::vector<std::string> get_all_sensor_names() {
  //   std::vector<std::string> sensor_names;
  //   try {
  //     sqlite_handler db(db_path);
  //     auto res = db.get_all_sensor_names();
  //     for (const auto &row : res) {
  //       sensor_names.push_back(row);
  //     }
  //   } catch (const std::exception &e) {
  //     std::ostringstream err_str(__func__, std::ios_base::ate);
  //     err_str << ":: error getting all sensor names -> " << e.what();
  //     throw std::runtime_error(err_str.str());
  //   }
  //   return sensor_names;
  // }

  // std::vector<std::string> get_all_sensor_serials() {
  //   std::vector<std::string> sensor_serials;
  //   try {
  //     sqlite_handler db(db_path);
  //     auto res = db.get_all_sensor_serials();
  //     for (const auto &row : res) {
  //       sensor_serials.push_back(row);
  //     }
  //   } catch (const std::exception &e) {
  //     std::ostringstream err_str(__func__, std::ios_base::ate);
  //     err_str << ":: error getting all sensor serials ->  " << e.what();
  //     throw std::runtime_error(err_str.str());
  //   }
  //   return sensor_serials;
  // }
}; // end class get_from_master_cal

/*
// MFS-06e ... MFS-12e ... SHFT-03e
CREATE TABLE `MFS-06e` (
        `serial`	INTEGER,
        `chopper`	INTEGER,
        `f`	REAL,
        `a`	REAL,
        `p`	REAL,
        `da`	REAL,
        `dp`	REAL
)
struct table_data {
  int serial;  // sensor serial number
  int chopper; // chopper status (0 = off, 1 = on)
  double f;    // frequency Hz
  double a;    // amplitude mV
  double p;    // phase DEGREES
  double da;   // amplitude standard deviation
  double dp;   // phase standard deviation, DEGREES
};
*/
/// Class for storing calibration statistics in one numeric SQLite table.
class set_to_master_cal {
public:
  explicit set_to_master_cal(const std::filesystem::path &db_path) {
    if (db_path.empty()) {
      std::ostringstream err_str(__func__, std::ios_base::ate);
      err_str << ":: db path is empty";
      throw std::runtime_error(err_str.str());
    }
    this->db_path = db_path;
    if (this->db_path.extension() != ".db") {
      std::ostringstream err_str(__func__, std::ios_base::ate);
      err_str << ":: database path must end with .db -> " << this->db_path;
      throw std::runtime_error(err_str.str());
    }

    if (std::filesystem::exists(this->db_path)) {
      std::filesystem::remove(this->db_path);
    } else if (!this->db_path.parent_path().empty()) {
      std::filesystem::create_directories(this->db_path.parent_path());
    }
    this->master_cal = std::make_unique<sqlite_handler>(this->db_path);
    this->table_name = db_path.stem().string();
    this->master_cal->create_table(
        "CREATE TABLE " + sqlite_handler::quote_identifier(this->table_name) + " (serial INTEGER NOT NULL, chopper INTEGER NOT NULL, f REAL NOT NULL, a REAL NOT NULL, "
                                       "p REAL NOT NULL, da REAL NOT NULL, dp REAL NOT NULL);");
  }
  ~set_to_master_cal() = default;

  void set_master_cal(const int serial, const std::vector<double> &f, const std::vector<double> &a, const std::vector<double> &p,
                      const std::vector<double> &da, const std::vector<double> &dp, const std::vector<int> &chopper_status_int) {
    if (f.size() != a.size() || f.size() != p.size() || f.size() != da.size() || f.size() != dp.size() ||
        f.size() != chopper_status_int.size()) {
      throw std::invalid_argument("Calibration statistics vectors must have equal sizes");
    }
    for (const auto &status : chopper_status_int) {
      if (status != 0 && status != 1) {
        throw std::invalid_argument("Chopper status must be 0 (off) or 1 (on)");
      }
    }

    for (std::size_t i = 0; i < f.size(); ++i) {
      this->master_cal->insert_calibration_statistics(serial, chopper_status_int[i], f[i], a[i], p[i], da[i], dp[i], false, this->table_name);
    }
    this->master_cal->close();
  }
  void set_master_cal(const std::vector<cal_statistics> &stats, const int serial = 1) {
    std::vector<double> f, a, p, da, dp;
    std::vector<double> f_off, a_off, p_off, da_off, dp_off;
    std::vector<int> chopper_status_int;
    std::vector<int> chopper_status_int_off;
    for (const auto &stat : stats) {
      if (stat.chopper == ChopperStatus::on) {
        f.push_back(stat.frequency);
        a.push_back(stat.mean_amplitude);
        p.push_back(stat.mean_phase);
        da.push_back(stat.amplitude_standard_deviation);
        dp.push_back(stat.phase_standard_deviation);
        chopper_status_int.push_back(1);
      } else {
        f_off.push_back(stat.frequency);
        a_off.push_back(stat.mean_amplitude);
        p_off.push_back(stat.mean_phase);
        da_off.push_back(stat.amplitude_standard_deviation);
        dp_off.push_back(stat.phase_standard_deviation);
        chopper_status_int_off.push_back(0);
      }
    }
    // merge into
    f.insert(f.end(), f_off.begin(), f_off.end());
    a.insert(a.end(), a_off.begin(), a_off.end());
    p.insert(p.end(), p_off.begin(), p_off.end());
    da.insert(da.end(), da_off.begin(), da_off.end());
    dp.insert(dp.end(), dp_off.begin(), dp_off.end());
    chopper_status_int.insert(chopper_status_int.end(), chopper_status_int_off.begin(), chopper_status_int_off.end());
    this->set_master_cal(serial, f, a, p, da, dp, chopper_status_int);
  }

private:
  std::unique_ptr<sqlite_handler> master_cal;
  std::filesystem::path db_path;
  std::string table_name;
}; // end class set_to_master_cal

#endif // GET_SET_MASTER_SQL_HPP
