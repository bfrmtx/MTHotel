#ifndef SQLITE_HANDLER_HPP
#define SQLITE_HANDLER_HPP

#include "strings_etc.hpp"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <limits>
#include <memory>
#include <sqlite3.h>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

/// @file sqlite_handler.hpp
/// Small, move-only SQLite wrapper returning standard vectors.
/// Reads use read-only connections and checked, locale-independent conversions.
/// Numeric readers reject NULL, BLOB, malformed text, overflow and non-finite values.
/// Integer readers also reject fractional values; unsigned readers reject negatives.
/// Fixed-column readers require the exact result column count, even for empty results.
/// String tables represent SQL NULL as "NULL"; single-string readers reject SQL NULL.
/// Queries may contain multiple statements, but not embedded NUL characters.
/// Reads and inserts close by default; vacuum retains its read-write connection.
/// Query exceptions always close the connection.
/// Retaining a connection preserves transactions only while its open mode is unchanged.
class sqlite_handler {
public:
  explicit sqlite_handler(const std::filesystem::path &db_name) : db_name_(db_name) {
    if (db_name_.empty()) {
      throw std::invalid_argument("SQLite database path must not be empty");
    }
  }

  sqlite_handler(const sqlite_handler &) = delete;
  sqlite_handler &operator=(const sqlite_handler &) = delete;

  sqlite_handler(sqlite_handler &&other) noexcept
      : db_name_(std::move(other.db_name_)), database_(std::move(other.database_)),
        open_mode_(std::exchange(other.open_mode_, -1)) {
  }

  sqlite_handler &operator=(sqlite_handler &&other) noexcept {
    if (this != &other) {
      close();
      db_name_ = std::move(other.db_name_);
      database_ = std::move(other.database_);
      open_mode_ = std::exchange(other.open_mode_, -1);
    }
    return *this;
  }

  ~sqlite_handler() = default;

  static std::string quote_identifier(const std::string &identifier) {
    if (identifier.find('\0') != std::string::npos) {
      throw std::invalid_argument("SQLite identifiers must not contain NUL characters");
    }
    std::string quoted = "\"";
    for (const char character : identifier) {
      if (character == '"') {
        quoted += '"';
      }
      quoted += character;
    }
    return quoted + '"';
  }

  void create_table(const std::string &query, const bool close_after_read = true) {
    execute(query, SQLITE_OPEN_CREATE, close_after_read);
  }

  void insert(const std::string &query, const bool close_after_read = true) {
    execute(query, SQLITE_OPEN_READWRITE, close_after_read);
  }

  void insert_calibration_statistics(const int serial, const int chopper, const double frequency, const double amplitude, const double phase,
                                     const double amplitude_standard_deviation, const double phase_standard_deviation, const bool close_after_write = true,
                                     const std::string &table_name = "calibration_statistics") {
    open(SQLITE_OPEN_READWRITE);
    query_scope scope(*this, close_after_write);
    const double values[]{frequency, amplitude, phase, amplitude_standard_deviation, phase_standard_deviation};
    for (const double value : values) {
      if (!std::isfinite(value)) {
        throw std::invalid_argument("Calibration statistics must contain only finite values: " + mstr::path_to_utf8(db_name_));
      }
    }
    const std::string query = "INSERT INTO " + quote_identifier(table_name) +
                              " (serial, chopper, f, a, p, da, dp) VALUES (?, ?, ?, ?, ?, ?, ?);";
    auto statement = prepare(query.c_str());
    check(sqlite3_bind_int(statement.get(), 1, serial), "Binding calibration serial");
    check(sqlite3_bind_int(statement.get(), 2, chopper), "Binding calibration chopper");
    for (int i = 0; i < 5; ++i) {
      check(sqlite3_bind_double(statement.get(), i + 3, values[i]), "Binding calibration statistics");
    }
    const int rc = sqlite3_step(statement.get());
    if (rc != SQLITE_DONE) {
      fail(rc, "Inserting calibration statistics");
    }
    finalize(statement);
  }

  std::vector<std::vector<std::string>> sqlite_select_strs(const std::string &query, const bool close_after_read = true) {
    return select<std::vector<std::string>>(query, close_after_read, -1, [this](sqlite3_stmt *statement) {
      std::vector<std::string> row;
      const int columns = sqlite3_column_count(statement);
      row.reserve(static_cast<std::size_t>(columns));
      for (int i = 0; i < columns; ++i) {
        row.push_back(read_string(statement, i, true));
      }
      return row;
    });
  }

  std::vector<std::string> sqlite_vector_get_column(const std::string &query, const bool close_after_read = true) {
    return select<std::string>(query, close_after_read, 1, [this](sqlite3_stmt *statement) {
      return read_string(statement, 0, false);
    });
  }

  std::vector<double> sqlite_vector_double(const std::string &query, const bool close_after_read = true) {
    return select<double>(query, close_after_read, 1, [this](sqlite3_stmt *statement) {
      return read_number<double>(statement, 0);
    });
  }

  std::vector<std::vector<double>> sqlite_vector_three_doubles_column(const std::string &query, const bool close_after_read = true) {
    return select_double_rows(query, close_after_read, 3);
  }

  std::vector<std::vector<double>> sqlite_vector_two_doubles_column(const std::string &query, const bool close_after_read = true) {
    return select_double_rows(query, close_after_read, 2);
  }

  void vec_vec_to_two_vec(const std::vector<std::vector<double>> &vec, std::vector<double> &v1, std::vector<double> &v2) const {
    validate_rows(vec, 2);
    v1.reserve(v1.size() + vec.size());
    v2.reserve(v2.size() + vec.size());
    for (const auto &row : vec) {
      v1.push_back(row[0]);
      v2.push_back(row[1]);
    }
  }

  void vec_vec_to_three_vec(const std::vector<std::vector<double>> &vec, std::vector<double> &v1, std::vector<double> &v2, std::vector<double> &v3) const {
    validate_rows(vec, 3);
    v1.reserve(v1.size() + vec.size());
    v2.reserve(v2.size() + vec.size());
    v3.reserve(v3.size() + vec.size());
    for (const auto &row : vec) {
      v1.push_back(row[0]);
      v2.push_back(row[1]);
      v3.push_back(row[2]);
    }
  }

  std::vector<int64_t> sqlite_vector_int64_t(const std::string &query, const bool close_after_read = true) {
    return select<int64_t>(query, close_after_read, 1, [this](sqlite3_stmt *statement) {
      return read_number<int64_t>(statement, 0);
    });
  }

  std::vector<uint64_t> sqlite_vector_uint64_t(const std::string &query, const bool close_after_read = true) {
    return select<uint64_t>(query, close_after_read, 1, [this](sqlite3_stmt *statement) {
      return read_number<uint64_t>(statement, 0);
    });
  }

  void show_table(const std::vector<std::vector<std::string>> &table) const {
    for (const auto &row : table) {
      for (const auto &column : row) {
        std::cout << std::setw(3) << column << " ";
      }
      std::cout << '\n';
    }
    std::cout << std::endl;
  }

  [[nodiscard]] bool is_open() const noexcept {
    return database_ != nullptr;
  }

  void close() noexcept {
    database_.reset();
    open_mode_ = -1;
  }

  void exec_query_error(const int &rc) {
    check(rc, "Executing SELECT / INSERT");
  }

  void open(const int &open_mode) {
    int mode = open_mode;
    if (mode == (SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE)) {
      mode = SQLITE_OPEN_CREATE;
    }
    if (mode != SQLITE_OPEN_READONLY && mode != SQLITE_OPEN_READWRITE && mode != SQLITE_OPEN_CREATE) {
      throw std::invalid_argument("Unsupported SQLite open mode: " + std::to_string(open_mode));
    }
    if (database_ && open_mode_ == mode) {
      return;
    }
    close();
    if (db_name_.empty()) {
      throw std::invalid_argument("SQLite database path must not be empty");
    }
    const std::string filename = mstr::path_to_utf8(db_name_);
    if (filename.find('\0') != std::string::npos) {
      throw std::invalid_argument("SQLite database paths must not contain NUL characters");
    }
    const int flags = mode == SQLITE_OPEN_CREATE ? SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE : mode;
    sqlite3 *raw_database = nullptr;
    const int rc = sqlite3_open_v2(filename.c_str(), &raw_database, flags, nullptr);
    database_ptr database(raw_database);
    if (rc != SQLITE_OK) {
      throw std::runtime_error("Opening SQLite database " + mstr::path_to_utf8(db_name_) + ": " +
                               (database ? sqlite3_errmsg(database.get()) : sqlite3_errstr(rc)) +
                               " (SQLite error " + std::to_string(rc) + ")");
    }
    database_ = std::move(database);
    open_mode_ = mode;
  }

  void vacuum() {
    open(SQLITE_OPEN_READWRITE);
    query_scope scope(*this, false);
    check(sqlite3_exec(database_.get(), "VACUUM", nullptr, nullptr, nullptr), "Vacuuming database");
  }

private:
  struct database_deleter {
    void operator()(sqlite3 *database) const noexcept {
      const int rc = sqlite3_close_v2(database);
      if (rc != SQLITE_OK) {
        std::cerr << "Closing SQLite database: " << sqlite3_errstr(rc) << '\n';
      }
    }
  };

  struct statement_deleter {
    void operator()(sqlite3_stmt *statement) const noexcept {
      sqlite3_finalize(statement);
    }
  };

  using database_ptr = std::unique_ptr<sqlite3, database_deleter>;
  using statement_ptr = std::unique_ptr<sqlite3_stmt, statement_deleter>;

  class query_scope {
  public:
    query_scope(sqlite_handler &handler, const bool close_after) : handler_(handler), close_after_(close_after), exceptions_(std::uncaught_exceptions()) {
    }
    ~query_scope() {
      if (close_after_ || std::uncaught_exceptions() > exceptions_) {
        handler_.close();
      }
    }
    query_scope(const query_scope &) = delete;
    query_scope &operator=(const query_scope &) = delete;

  private:
    sqlite_handler &handler_;
    bool close_after_;
    int exceptions_;
  };

  [[noreturn]] void fail(const int rc, const std::string_view operation) {
    const std::string message = std::string(operation) + " -> " + mstr::path_to_utf8(db_name_) + ": " +
                                (database_ ? sqlite3_errmsg(database_.get()) : sqlite3_errstr(rc)) +
                                " (SQLite error " + std::to_string(rc) + ")";
    close();
    throw std::runtime_error(message);
  }

  void check(const int rc, const std::string_view operation) {
    if (rc != SQLITE_OK) {
      fail(rc, operation);
    }
  }

  [[noreturn]] void invalid_column(const int column, const std::string_view reason) const {
    throw std::runtime_error("Invalid SQLite result column " + std::to_string(column + 1) + " in " + mstr::path_to_utf8(db_name_) + ": " + std::string(reason));
  }

  static void validate_query(const std::string &query) {
    if (query.find('\0') != std::string::npos) {
      throw std::invalid_argument("SQLite queries must not contain NUL characters");
    }
  }

  statement_ptr prepare(const char *query, const char **tail = nullptr) {
    sqlite3_stmt *raw_statement = nullptr;
    const int rc = sqlite3_prepare_v2(database_.get(), query, -1, &raw_statement, tail);
    statement_ptr statement(raw_statement);
    check(rc, "Preparing SQL");
    return statement;
  }

  void finalize(statement_ptr &statement) {
    check(sqlite3_finalize(statement.release()), "Finalizing SQL");
  }

  void execute(const std::string &query, const int mode, const bool close_after) {
    open(mode);
    query_scope scope(*this, close_after);
    validate_query(query);
    check(sqlite3_exec(database_.get(), query.c_str(), nullptr, nullptr, nullptr), "Executing SQL");
  }

  template <typename Row, typename ReadRow>
  std::vector<Row> select(const std::string &query, const bool close_after, const int expected_columns, ReadRow read_row) {
    open(SQLITE_OPEN_READONLY);
    query_scope scope(*this, close_after);
    validate_query(query);
    std::vector<Row> rows;
    const char *tail = query.c_str();
    while (*tail != '\0') {
      auto statement = prepare(tail, &tail);
      if (!statement) {
        continue;
      }
      const int columns = sqlite3_column_count(statement.get());
      if (expected_columns >= 0 && columns != expected_columns) {
        throw std::runtime_error("SQLite query in " + mstr::path_to_utf8(db_name_) + " returned " + std::to_string(columns) +
                                 " columns; expected " + std::to_string(expected_columns));
      }
      int rc;
      while ((rc = sqlite3_step(statement.get())) == SQLITE_ROW) {
        rows.push_back(read_row(statement.get()));
      }
      if (rc != SQLITE_DONE) {
        fail(rc, "Reading SQL");
      }
      finalize(statement);
    }
    return rows;
  }

  std::vector<std::vector<double>> select_double_rows(const std::string &query, const bool close_after, const int columns) {
    return select<std::vector<double>>(query, close_after, columns, [this, columns](sqlite3_stmt *statement) {
      std::vector<double> row;
      row.reserve(static_cast<std::size_t>(columns));
      for (int i = 0; i < columns; ++i) {
        row.push_back(read_number<double>(statement, i));
      }
      return row;
    });
  }

  std::string read_string(sqlite3_stmt *statement, const int column, const bool allow_null) {
    if (sqlite3_column_type(statement, column) == SQLITE_NULL) {
      if (allow_null) {
        return "NULL";
      }
      invalid_column(column, "SQL NULL is not allowed");
    }
    const unsigned char *text = sqlite3_column_text(statement, column);
    if (text == nullptr) {
      fail(SQLITE_NOMEM, "Reading column text");
    }
    const int bytes = sqlite3_column_bytes(statement, column);
    return std::string(reinterpret_cast<const char *>(text), static_cast<std::size_t>(bytes));
  }

  template <typename Number>
  Number read_number(sqlite3_stmt *statement, const int column) {
    static_assert(std::is_same_v<Number, double> || std::is_same_v<Number, int64_t> || std::is_same_v<Number, uint64_t>);
    const int type = sqlite3_column_type(statement, column);
    if (type == SQLITE_INTEGER) {
      const auto value = sqlite3_column_int64(statement, column);
      if constexpr (std::is_same_v<Number, uint64_t>) {
        if (value < 0) {
          invalid_column(column, "negative unsigned integer");
        }
      }
      return static_cast<Number>(value);
    }
    if (type == SQLITE_FLOAT) {
      const double value = sqlite3_column_double(statement, column);
      if (!std::isfinite(value)) {
        invalid_column(column, "non-finite number");
      }
      if constexpr (!std::is_same_v<Number, double>) {
        constexpr double lower = static_cast<double>(std::numeric_limits<Number>::min());
        constexpr double upper = static_cast<double>(std::numeric_limits<Number>::max());
        // Both 64-bit maxima round up to the first unrepresentable integer.
        if (std::trunc(value) != value || value < lower || value >= upper) {
          invalid_column(column, "fractional or out-of-range integer");
        }
      }
      return static_cast<Number>(value);
    }
    if (type != SQLITE_TEXT) {
      invalid_column(column, "expected a number or numeric text, not NULL or BLOB");
    }
    const std::string text = read_string(statement, column, false);
    std::string_view number(text);
    const auto first = number.find_first_not_of(" \t\n\r\f\v");
    if (first == std::string_view::npos) {
      invalid_column(column, "empty numeric text");
    }
    number.remove_prefix(first);
    number = number.substr(0, number.find_last_not_of(" \t\n\r\f\v") + 1);
    if (number.front() == '+') {
      number.remove_prefix(1);
      if (number.empty() || number.front() == '+' || number.front() == '-') {
        invalid_column(column, "malformed numeric text");
      }
    }
    Number value{};
    const auto result = std::from_chars(number.data(), number.data() + number.size(), value);
    if (result.ec != std::errc{} || result.ptr != number.data() + number.size()) {
      invalid_column(column, "malformed or out-of-range numeric text");
    }
    if constexpr (std::is_same_v<Number, double>) {
      if (!std::isfinite(value)) {
        invalid_column(column, "non-finite number");
      }
    }
    return value;
  }

  static void validate_rows(const std::vector<std::vector<double>> &rows, const std::size_t columns) {
    for (const auto &row : rows) {
      if (row.size() < columns) {
        throw std::invalid_argument("SQLite vector conversion requires at least " + std::to_string(columns) + " values per row");
      }
    }
  }

  std::filesystem::path db_name_;
  database_ptr database_;
  int open_mode_ = -1;
};

#endif // SQLITE_HANDLER_HPP
