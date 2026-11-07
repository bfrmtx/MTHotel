#include "sqlite_handler.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <locale>

static_assert(!std::is_copy_constructible_v<sqlite_handler>);
static_assert(!std::is_copy_assignable_v<sqlite_handler>);
static_assert(std::is_nothrow_move_constructible_v<sqlite_handler>);
static_assert(std::is_nothrow_move_assignable_v<sqlite_handler>);

namespace {

void require(const bool condition, const char *message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

template <typename Function>
void require_error(Function function, const std::string_view message) {
  try {
    function();
  } catch (const std::exception &error) {
    require(std::string_view(error.what()).find(message) != std::string_view::npos, error.what());
    return;
  }
  throw std::runtime_error("Expected an exception containing: " + std::string(message));
}

struct temporary_database {
  std::filesystem::path directory =
      std::filesystem::temp_directory_path() /
      ("mthotel-sqlite-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  std::filesystem::path file = directory / "test.db";
  std::filesystem::path missing = directory / "missing.db";

  temporary_database() {
    if (!std::filesystem::create_directory(directory)) {
      throw std::runtime_error("Could not create SQLite test directory: " + directory.string());
    }
  }

  ~temporary_database() {
    for (const auto &path : {file, missing, directory}) {
      std::error_code error;
      std::filesystem::remove(path, error);
      if (error) {
        std::cerr << "Cleaning SQLite test path " << path << ": " << error.message() << '\n';
      }
    }
  }
};

void test_strings(sqlite_handler &handler) {
  const auto rows = handler.sqlite_select_strs("SELECT NULL, 'NULL', '', 123, 0.5, char(65, 0, 66);");
  require(rows.size() == 1 && rows[0].size() == 6, "Incorrect string table shape");
  require(rows[0][0] == "NULL" && rows[0][1] == "NULL" && rows[0][2].empty(), "Incorrect NULL or empty-string handling");
  require(rows[0][3] == "123" && rows[0][4] == "0.5", "Incorrect numeric string conversion");
  require(rows[0][5] == std::string("A\0B", 3), "Embedded NUL text was truncated");
  require(handler.sqlite_vector_get_column("SELECT 'NULL';") == std::vector<std::string>{"NULL"}, "Literal NULL text was rejected");
  require_error([&] { handler.sqlite_vector_get_column("SELECT NULL;"); }, "SQL NULL");
  require(!handler.is_open(), "Failed string read retained its connection");
}

void test_numbers(sqlite_handler &handler) {
  require(handler.sqlite_vector_double("SELECT 2; SELECT 2.5; SELECT ' +1.25e2 ';") == std::vector<double>({2.0, 2.5, 125.0}),
          "Incorrect numeric reads");
  require(handler.sqlite_vector_int64_t("SELECT -9223372036854775808; SELECT '9223372036854775807'; SELECT 2.0; SELECT ' +12 ';") ==
              std::vector<int64_t>({std::numeric_limits<int64_t>::min(), std::numeric_limits<int64_t>::max(), 2, 12}),
          "Incorrect signed integer reads");
  require(handler.sqlite_vector_int64_t("SELECT -9223372036854775808.0; SELECT 9223372036854774784.0;") ==
              std::vector<int64_t>({std::numeric_limits<int64_t>::min(), std::numeric_limits<int64_t>::max() - 1023}),
          "Representable signed REAL boundaries were rejected");
  require(handler.sqlite_vector_uint64_t("SELECT 0; SELECT '18446744073709551615'; SELECT 2.0;") ==
              std::vector<uint64_t>({0, std::numeric_limits<uint64_t>::max(), 2}),
          "Incorrect unsigned integer reads");
  require(handler.sqlite_vector_uint64_t("SELECT 18446744073709549568.0;") ==
              std::vector<uint64_t>{std::numeric_limits<uint64_t>::max() - 2047},
          "Representable unsigned REAL boundary was rejected");
  require(handler.sqlite_vector_double("SELECT '1.7976931348623157e308'; SELECT '4.9406564584124654e-324';") ==
              std::vector<double>({std::numeric_limits<double>::max(), std::numeric_limits<double>::denorm_min()}),
          "Representable double boundaries were rejected");

  for (const std::string query : {"SELECT 'not-a-number';", "SELECT '12oops';", "SELECT '';", "SELECT ' ';",
                                  "SELECT '1e999';", "SELECT '1e-999';", "SELECT 'nan';", "SELECT 'inf';",
                                  "SELECT 1e999;", "SELECT '+-1';", "SELECT NULL;", "SELECT x'3132';",
                                  "SELECT '1,25';", "SELECT char(49, 0, 50);"}) {
    require_error([&] { handler.sqlite_vector_double(query, false); }, "column");
    require(!handler.is_open(), "Invalid numeric read retained its connection");
  }
  for (const std::string query : {"SELECT '12oops';", "SELECT '9223372036854775808';", "SELECT '-9223372036854775809';",
                                  "SELECT 9223372036854775808.0;", "SELECT -9223372036854777856.0;", "SELECT 1.5;",
                                  "SELECT NULL;", "SELECT x'3132';"}) {
    require_error([&] { handler.sqlite_vector_int64_t(query); }, "column");
  }
  for (const std::string query : {"SELECT -1;", "SELECT -1.0;", "SELECT '-1';", "SELECT '18446744073709551616';",
                                  "SELECT 18446744073709551616.0;", "SELECT 1.5;", "SELECT NULL;"}) {
    require_error([&] { handler.sqlite_vector_uint64_t(query); }, "column");
  }
}

void test_locale(sqlite_handler &handler) {
  struct comma_decimal : std::numpunct<char> {
    char do_decimal_point() const override {
      return ',';
    }
  };
  struct restore_locale {
    std::locale previous = std::locale();
    ~restore_locale() {
      std::locale::global(previous);
    }
  } restore;
  std::locale::global(std::locale(restore.previous, new comma_decimal));
  require(handler.sqlite_vector_double("SELECT '1.25';") == std::vector<double>{1.25}, "Numeric parsing depends on the global locale");
}

void test_shapes_and_queries(sqlite_handler &handler) {
  require(handler.sqlite_vector_two_doubles_column("SELECT 1, 2;") == std::vector<std::vector<double>>{{1.0, 2.0}},
          "Incorrect two-column read");
  require(handler.sqlite_vector_three_doubles_column("SELECT 1, 2, 3;") == std::vector<std::vector<double>>{{1.0, 2.0, 3.0}},
          "Incorrect three-column read");
  require(handler.sqlite_vector_three_doubles_column("SELECT 1, 2, 3 WHERE 0;").empty(), "Empty three-column read failed");
  require_error([&] { handler.sqlite_vector_double("SELECT 1, 2;"); }, "expected 1");
  require_error([&] { handler.sqlite_vector_get_column("SELECT 'a', 'b';"); }, "expected 1");
  require_error([&] { handler.sqlite_vector_two_doubles_column("SELECT 1;"); }, "expected 2");
  require_error([&] { handler.sqlite_vector_three_doubles_column("SELECT 1, 2 WHERE 0;"); }, "expected 3");
  require_error([&] { handler.sqlite_vector_three_doubles_column("SELECT 1, 2, 3, 4;"); }, "expected 3");
  require_error([&] { handler.sqlite_vector_three_doubles_column("SELECT 1, 'bad', 3;"); }, "column 2");

  std::vector<double> one{9.0}, two{8.0}, three{7.0};
  handler.vec_vec_to_three_vec({{1.0, 2.0, 3.0}}, one, two, three);
  require(one == std::vector<double>({9.0, 1.0}) && two == std::vector<double>({8.0, 2.0}) && three == std::vector<double>({7.0, 3.0}),
          "Vector conversion no longer appends");
  require_error([&] { handler.vec_vec_to_two_vec({{1.0, 2.0}, {3.0}}, one, two); }, "at least 2");
  require_error([&] { handler.vec_vec_to_three_vec({{1.0, 2.0}}, one, two, three); }, "at least 3");
  require(one.size() == 2 && two.size() == 2 && three.size() == 2, "Malformed rows partially modified output vectors");

  require(handler.sqlite_vector_double(" ; -- comment\n SELECT 1; /* comment */ SELECT 2; ;") == std::vector<double>({1.0, 2.0}),
          "Multiple statements were not fully read");
  require(handler.sqlite_vector_double(" -- comment").empty(), "Comment-only query failed");
  require(handler.sqlite_vector_double("").empty(), "Empty query failed");
  require_error([&] { handler.sqlite_vector_double("SELECT 1; SELECT missing_column;"); }, "SQLite error");
  require(!handler.is_open(), "Failed SQL retained its connection");
  require_error([&] { handler.sqlite_vector_double(std::string("SELECT 1;\0SELECT 2;", 19)); }, "NUL");
  require_error([] { sqlite_handler::quote_identifier(std::string("a\0b", 3)); }, "NUL");
  require_error([&] { handler.sqlite_vector_double("DELETE FROM calibration_statistics;"); }, "expected 1");
  require_error([&] { handler.sqlite_select_strs("CREATE TABLE read_only_violation (value);", false); }, "readonly");
  require(!handler.is_open(), "Attempted read-only write retained its connection");
}

void test_writes(sqlite_handler &handler) {
  const double frequency = 0.12345678901234567;
  const double amplitude = 1.2345678901234567;
  const double phase = -123.45678901234567;
  handler.insert("BEGIN;", false);
  handler.insert_calibration_statistics(1, 1, frequency, amplitude, phase, 0.1, 0.2, false);
  require(handler.is_open(), "Calibration insert did not retain its connection");
  handler.insert("COMMIT;");
  require(!handler.is_open(), "Commit did not close its connection");
  const auto rows = handler.sqlite_vector_three_doubles_column("SELECT f, a, p FROM calibration_statistics;");
  require(rows == std::vector<std::vector<double>>{{frequency, amplitude, phase}}, "Calibration values did not round-trip exactly");

  const std::string table = "sensor\"quoted";
  handler.create_table("CREATE TABLE " + sqlite_handler::quote_identifier(table) +
                       " (serial INTEGER, chopper INTEGER, f REAL, a REAL, p REAL, da REAL, dp REAL);");
  handler.insert_calibration_statistics(1, 0, 2.0, 3.0, 4.0, 0.1, 0.2, true, table);
  require(handler.sqlite_vector_double("SELECT f FROM " + sqlite_handler::quote_identifier(table) + ";") == std::vector<double>{2.0},
          "Quoted calibration table insert failed");

  handler.insert("BEGIN;", false);
  handler.insert_calibration_statistics(2, 1, 1.0, 2.0, 3.0, 0.1, 0.2, false);
  require_error([&] { handler.insert_calibration_statistics(3, 1, std::numeric_limits<double>::quiet_NaN(), 2.0, 3.0, 0.1, 0.2, false); }, "finite");
  require(!handler.is_open(), "Failed calibration insert retained its connection");
  require(handler.sqlite_vector_int64_t("SELECT count(*) FROM calibration_statistics;") == std::vector<int64_t>{1},
          "Closing failed transaction did not roll it back");
  require_error([&] { handler.insert_calibration_statistics(3, 1, 1.0, 2.0, 3.0, std::numeric_limits<double>::infinity(), 0.2); }, "finite");
  require_error([&] { handler.insert_calibration_statistics(1, 1, 1.0, 2.0, 3.0, 0.1, 0.2, false, "missing_table"); }, "SQLite error");

  handler.insert("INSERT INTO unique_values VALUES (1);");
  require_error([&] { handler.insert("INSERT INTO unique_values VALUES (1);", false); }, "UNIQUE");
  require(!handler.is_open(), "Failed generic insert retained its connection");
  require_error([&] { handler.insert(std::string("SELECT 1;\0", 10)); }, "NUL");
  handler.insert("BEGIN;", false);
  require_error([&] { handler.vacuum(); }, "SQLite error");
  require(!handler.is_open(), "Failed vacuum retained its connection");
  handler.vacuum();
  require(handler.is_open(), "Successful vacuum did not retain its connection");
  handler.close();
}

void test_connections(const temporary_database &temporary) {
  sqlite_handler handler(temporary.file);
  require(!handler.is_open(), "Constructor unexpectedly opened a database");
  handler.sqlite_vector_double("SELECT 1;", false);
  require(handler.is_open(), "Read did not retain its connection");
  handler.open(SQLITE_OPEN_READONLY);
  handler.sqlite_vector_double("SELECT 2;", false);
  sqlite_handler moved(std::move(handler));
  require(!handler.is_open() && moved.is_open(), "Move constructor did not transfer connection ownership");
  sqlite_handler assigned(temporary.file);
  assigned.open(SQLITE_OPEN_READONLY);
  assigned = std::move(moved);
  require(!moved.is_open() && assigned.is_open(), "Move assignment did not transfer connection ownership");
  require(assigned.sqlite_vector_double("SELECT 3;") == std::vector<double>{3.0}, "Moved connection is unusable");
  require(!assigned.is_open(), "Default read did not close its connection");
  assigned.close();
  assigned.close();
  require_error([&] { assigned.open(-1); }, "Unsupported");
  require_error([] { sqlite_handler empty(std::filesystem::path{}); }, "empty");
  const auto nul_path = temporary.directory / std::string("bad\0.db", 7);
  sqlite_handler nul_database(nul_path);
  require_error([&] { nul_database.open(SQLITE_OPEN_CREATE); }, "NUL");
  require(!std::filesystem::exists(temporary.directory / "bad"), "Database path was silently truncated");

  sqlite_handler missing(temporary.missing);
  for (int attempt = 0; attempt < 2; ++attempt) {
    require_error([&] { missing.sqlite_vector_double("SELECT 1;"); }, "Opening SQLite database");
    require(!missing.is_open(), "Failed open retained its connection");
    require(!std::filesystem::exists(temporary.missing), "Read-only open created a missing database");
  }
  require_error([&] { missing.insert("CREATE TABLE unexpected (a);"); }, "Opening SQLite database");
  require(!std::filesystem::exists(temporary.missing), "Read-write open created a missing database");
  sqlite_handler creator(temporary.missing);
  creator.open(SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE);
  creator.close();
  require(missing.sqlite_vector_double("SELECT 1;") == std::vector<double>{1.0}, "Failed-open handler could not recover");
}

void test_repository_reads(const std::filesystem::path &data) {
  sqlite_handler info(data / "info.db");
  require(!info.sqlite_select_strs("SELECT * FROM sensor_aliases;").empty(), "Repository sensor aliases are empty");

  sqlite_handler filters(data / "filter.db");
  const auto filter_tables = filters.sqlite_vector_get_column("SELECT name FROM sqlite_master WHERE type = 'table';");
  std::size_t checked_filters = 0;
  for (const auto &table : filter_tables) {
    if (table.starts_with("mtx")) {
      const auto coefficients = filters.sqlite_vector_double("SELECT * FROM " + sqlite_handler::quote_identifier(table) + ";");
      require(!coefficients.empty(), "Repository filter coefficients are empty");
      ++checked_filters;
    }
  }
  require(checked_filters > 0, "No repository filter tables were checked");

  sqlite_handler master(data / "master_calibration.db");
  const auto calibration_tables = master.sqlite_vector_get_column("SELECT name FROM sqlite_master WHERE type = 'table';");
  std::size_t checked_calibrations = 0;
  std::size_t calibration_rows = 0;
  for (const auto &table : calibration_tables) {
    const auto schema = master.sqlite_select_strs("PRAGMA table_info(" + sqlite_handler::quote_identifier(table) + ");");
    const auto has_column = [&](const std::string &name) {
      return std::any_of(schema.begin(), schema.end(), [&](const auto &row) { return row.at(1) == name; });
    };
    if (has_column("f") && has_column("a") && has_column("p")) {
      std::string query = "SELECT f, a, p FROM " + sqlite_handler::quote_identifier(table);
      if (has_column("serial") && has_column("chopper")) {
        // Master-calibration callers select by serial and chopper, excluding placeholder rows.
        query += " WHERE serial IS NOT NULL AND chopper IS NOT NULL";
      }
      const auto values = master.sqlite_vector_three_doubles_column(query + ";");
      calibration_rows += values.size();
      ++checked_calibrations;
    }
  }
  require(checked_calibrations > 0, "No repository master calibration tables were checked");
  require(calibration_rows > 0, "Repository master calibration has no data");
  std::cout << "Repository reads: " << checked_filters << " filters, " << checked_calibrations
            << " calibration tables (" << calibration_rows << " rows)\n";
}

} // namespace

int main(int argc, char *argv[]) {
  try {
    temporary_database temporary;
    sqlite_handler handler(temporary.file);
    handler.create_table("CREATE TABLE calibration_statistics (serial INTEGER, chopper INTEGER, f REAL, a REAL, p REAL, da REAL, dp REAL);"
                         "CREATE TABLE unique_values (value INTEGER UNIQUE);",
                         false);
    require(handler.is_open(), "Create did not retain its connection");
    test_strings(handler);
    test_numbers(handler);
    test_locale(handler);
    test_shapes_and_queries(handler);
    test_writes(handler);
    test_connections(temporary);
    if (argc == 2) {
      test_repository_reads(argv[1]);
    } else if (argc != 1) {
      throw std::invalid_argument("Usage: test_sqlite_handler [cpp/data directory]");
    }
  } catch (const std::exception &error) {
    std::cerr << "test_sqlite_handler: " << error.what() << '\n';
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
