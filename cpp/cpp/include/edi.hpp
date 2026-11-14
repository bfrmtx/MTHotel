#ifndef EDI_HPP
#define EDI_HPP

#include "mt_response.hpp"
#include <algorithm>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

/// @file edi.hpp
/// @brief Defines the EDI element and EDI values classes for handling EDI data.
/// @details we have entries like >HEAD or >EMEAS in the EDI file. A next line starting with '>' indicates a new EDI segment.
/// @details a >= contains a DATA BLOCK which can contain multiple EDI segments, each starting with '>'.
/// @details the biggest section is >=MTSECT, which finally ends with >END or another section starting with '>='.
/// @details >=SPECTRASECT is skipped; parsing it will be implemented later.

class edi_block_id {
public:
  edi_block_id() = default;
  bool operator==(const edi_block_id &other) const {
    return !id.empty() && id == other.id && rot == other.rot && MEAS1 == other.MEAS1 && MEAS2 == other.MEAS2;
  }

  /// @brief Parse a numeric-block header and return its declared number of values.
  /// @throws std::runtime_error if the identifier, attributes or count are malformed.
  std::size_t parse(const std::string &line) {
    const auto separator = line.find("//");
    if (separator == std::string::npos)
      throw std::runtime_error("edi_block_id::parse: missing number count: " + line);

    edi_block_id parsed;
    std::istringstream header(line.substr(0, separator));
    char marker;
    if (!(header >> marker >> parsed.id) || marker != '>' ||
        !std::isupper(static_cast<unsigned char>(parsed.id.front())) ||
        !std::all_of(parsed.id.begin(), parsed.id.end(), [](const unsigned char c) {
          return std::isupper(c) || std::isdigit(c) || c == '.' || c == '_';
        }))
      throw std::runtime_error("edi_block_id::parse: invalid identifier: " + line);

    while (header >> std::ws && !header.eof()) {
      std::string key, value;
      if (!std::getline(header, key, '=') || header.eof())
        throw std::runtime_error("edi_block_id::parse: invalid attributes: " + line);
      key.erase(key.find_last_not_of(" \t\r\n") + 1);
      if (key.empty() || key.find_first_of(" \t\r\n") != std::string::npos || !(header >> value) ||
          value.find('=') != std::string::npos)
        throw std::runtime_error("edi_block_id::parse: invalid attribute: " + line);
      std::string *field = nullptr;
      if (key == "ROT")
        field = &parsed.rot;
      else if (key == "MEAS1")
        field = &parsed.MEAS1;
      else if (key == "MEAS2")
        field = &parsed.MEAS2;
      if (field) {
        if (!field->empty())
          throw std::runtime_error("edi_block_id::parse: repeated attribute " + key + ": " + line);
        *field = value;
      }
    }

    std::istringstream count_line(line.substr(separator + 2));
    std::string count_text, extra;
    count_line >> count_text;
    std::size_t count = 0;
    const auto result = std::from_chars(count_text.data(), count_text.data() + count_text.size(), count);
    if (result.ec != std::errc{} || result.ptr != count_text.data() + count_text.size() || count_line >> extra)
      throw std::runtime_error("edi_block_id::parse: invalid number count: " + line);
    *this = std::move(parsed);
    return count;
  }
  std::string id;    //< The identifier of the EDI block. like FREQ, TYI.EXP, COH, ZXYR, without leading '>'.
  std::string rot;   //< The rotation associated with the EDI block. ROT=ZROT, rot becomes ZROT, ROT=TROT rot becomes TROT.
  std::string MEAS1; //< used in COH block
  std::string MEAS2; //< used in COH block
};

/// @brief Read one numeric block, starting at its header, from a seekable stream.
/// @details The header ends with "// N" or "//N". Read until the next '>' or EOF,
/// validate the declared count, and leave the next marker unread.
/// @param existing_block_ids Previously read identities, including rotation and measurement pairs.
/// @param is The input stream positioned at a numeric-block header.
/// @return The parsed identity and values.
/// @throws std::runtime_error on malformed data, duplicate blocks or stream errors.
inline std::pair<edi_block_id, std::vector<double>> parse_edi_number_block(const std::vector<edi_block_id> &existing_block_ids, std::istream &is) {
  std::string line;
  if (!std::getline(is, line))
    throw std::runtime_error("parse_edi_number_block: cannot read block header");
  edi_block_id header;
  const auto count = header.parse(line);
  if (std::find(existing_block_ids.begin(), existing_block_ids.end(), header) != existing_block_ids.end())
    throw std::runtime_error("parse_edi_number_block: duplicate block: " + line);

  std::vector<double> numbers;
  while (is && !is.eof()) {
    const auto position = is.tellg();
    if (position == std::streampos(-1))
      throw std::runtime_error("parse_edi_number_block: cannot determine stream position");
    if (!std::getline(is, line))
      break;
    const auto marker = line.find('>');
    std::istringstream values(line.substr(0, marker));
    values.imbue(std::locale::classic());
    std::string token;
    while (values >> token) {
      std::istringstream number(token);
      number.imbue(std::locale::classic());
      double value;
      if (!(number >> value) || !(number >> std::ws).eof() || !std::isfinite(value))
        throw std::runtime_error("parse_edi_number_block: invalid number in " + header.id + ": " + token);
      numbers.push_back(value);
    }
    if (marker != std::string::npos) {
      is.clear();
      is.seekg(position);
      is.ignore(static_cast<std::streamsize>(marker));
      if (!is)
        throw std::runtime_error("parse_edi_number_block: cannot rewind to next block");
      break;
    }
  }
  if (is.bad() || (is.fail() && !is.eof()))
    throw std::runtime_error("parse_edi_number_block: stream read error in " + header.id);
  if (numbers.size() != count)
    throw std::runtime_error("parse_edi_number_block: " + header.id + " declares " + std::to_string(count) +
                             " values, read " + std::to_string(numbers.size()));
  return {std::move(header), std::move(numbers)};
}

namespace edi_detail {
inline std::string trim(const std::string &text) {
  const auto first = std::find_if_not(text.begin(), text.end(), [](const unsigned char c) { return std::isspace(c); });
  const auto last = std::find_if_not(text.rbegin(), text.rend(), [](const unsigned char c) { return std::isspace(c); }).base();
  return first >= last ? std::string{} : std::string(first, last);
}

inline void find_section(std::ifstream &file, const std::string &marker, const std::string &parser) {
  file.clear();
  file.seekg(0);
  if (!file)
    throw std::runtime_error(parser + ": cannot rewind file");
  std::string line, record;
  while (std::getline(file, line)) {
    std::istringstream input(line);
    if (input >> record && record == marker)
      return;
  }
  if (file.bad() || (file.fail() && !file.eof()))
    throw std::runtime_error(parser + ": stream read error");
  throw std::runtime_error(parser + ": '" + marker + "' block not found in the file");
}

inline bool read_section_line(std::ifstream &file, std::string &line, const std::string &parser) {
  if (file.eof())
    return false;
  const auto position = file.tellg();
  if (position == std::streampos(-1))
    throw std::runtime_error(parser + ": cannot determine stream position");
  if (!std::getline(file, line)) {
    if (file.bad() || !file.eof())
      throw std::runtime_error(parser + ": stream read error");
    return false;
  }
  if (line.starts_with(">")) {
    file.clear();
    file.seekg(position);
    if (!file)
      throw std::runtime_error(parser + ": cannot rewind to next block");
    return false;
  }
  return true;
}

template <typename Integer>
inline Integer parse_unsigned(const std::string &value, const std::string &field) {
  Integer result{};
  const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result);
  if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size())
    throw std::runtime_error("parse_mtsect: invalid " + field + ": " + value);
  return result;
}
} // namespace edi_detail

/// @brief Class representing the EDI file header block, ">HEAD" in an EDI file.
class edi_head {
public:
  edi_head(const double empty = 1E+32) : empty(empty) {}
  edi_head(const edi_head &other) {
    ACQBY = other.ACQBY;
    ACQDATE = other.ACQDATE;
    COUNTRY = other.COUNTRY;
    DATAID = other.DATAID;
    ELEV = other.ELEV;
    empty = other.empty;
    ENDDATE = other.ENDDATE;
    FILEBY = other.FILEBY;
    FILEDATE = other.FILEDATE;
    LAT = other.LAT;
    LONG = other.LONG;
    MAXSECT = other.MAXSECT;
    PROGDATE = other.PROGDATE;
    PROGVERS = other.PROGVERS;
    PROSPECT = other.PROSPECT;
    REFLOC = other.REFLOC;
    STATE = other.STATE;
    STDVERS = other.STDVERS;
  }
  edi_head(edi_head &&) = default;
  edi_head &operator=(const edi_head &) = default;
  edi_head &operator=(edi_head &&) = default;
  ~edi_head() = default;

  void parse_head(std::ifstream &file) {
    edi_detail::find_section(file, ">HEAD", "parse_head");
    std::string line;
    while (edi_detail::read_section_line(file, line, "parse_head")) {
      const auto pos = line.find('=');
      if (pos == std::string::npos)
        continue;

      const auto key = edi_detail::trim(line.substr(0, pos));
      const auto value = edi_detail::trim(line.substr(pos + 1));
      if (key == "ACQBY")
        ACQBY = value;
      else if (key == "ACQDATE")
        ACQDATE = value;
      else if (key == "COUNTRY")
        COUNTRY = value;
      else if (key == "DATAID")
        DATAID = value;
      else if (key == "ELEV")
        ELEV = std::stod(value);
      else if (key == "EMPTY")
        empty = std::stod(value);
      else if (key == "ENDDATE")
        ENDDATE = value;
      else if (key == "FILEBY")
        FILEBY = value;
      else if (key == "FILEDATE")
        FILEDATE = value;
      else if (key == "LAT")
        LAT = value;
      else if (key == "LONG")
        LONG = value;
      else if (key == "MAXSECT")
        MAXSECT = std::stoi(value);
      else if (key == "PROGDATE")
        PROGDATE = value;
      else if (key == "PROGVERS")
        PROGVERS = value;
      else if (key == "PROSPECT")
        PROSPECT = value;
      else if (key == "REFLOC")
        REFLOC = value;
      else if (key == "STATE")
        STATE = value;
      else if (key == "STDVERS")
        STDVERS = value;
    }
  }

  // keep public so we do not need getters and setters for each of this trivial data fields
  std::string ACQBY;
  std::string ACQDATE;
  std::string COUNTRY;
  std::string DATAID = "GEO";
  double ELEV = 0.0;
  double empty = 1E+32;
  std::string ENDDATE;
  std::string FILEBY;
  std::string FILEDATE = "auto";
  std::string LAT;
  std::string LONG;
  int MAXSECT = 12;
  std::string PROGDATE;
  std::string PROGVERS;
  std::string PROSPECT = "auto";
  std::string REFLOC = "auto";
  std::string STATE;
  std::string STDVERS = "1.0";
};

/// @brief Class representing a measurement identifier block, ">INFO" in an EDI file. Not important for numeric parsing.
class edi_info {
public:
  edi_info(const int MAXINFO = 1000) : MAXINFO(MAXINFO) {}
  ~edi_info() = default;

  int MAXINFO = 1000; ///< maximum number of EDI info entries
};

/// @brief Class representing a measurement identifier block in an EDI file, >EMEAS or >HMEAS.
/// @details contains >EMEAS ID=1000.0001 CHTYPE=EX X=-3.000000e+01 Y=0.000000e+00 Z=0.000000e+00 X2=3.000000e+01  Y2=0.000000e+00 Z2=0.000000e+00 or >HMEAS ID=1002.0001 CHTYPE=HX X=0.000000e+00 Y=0.000000e+00 Z=0.000000e+00 X2=0.000000e+00 Y2=0.000000e+00 Z2=0.000000e+00 and so on
class edi_measid {
public:
  edi_measid() {}
  edi_measid(const edi_measid &other) {
    ID = other.ID;
    CHTYPE = other.CHTYPE;
    X = other.X;
    Y = other.Y;
    Z = other.Z;
    X2 = other.X2;
    Y2 = other.Y2;
    Z2 = other.Z2;
  }
  edi_measid &operator=(const edi_measid &other) {
    ID = other.ID;
    CHTYPE = other.CHTYPE;
    X = other.X;
    Y = other.Y;
    Z = other.Z;
    X2 = other.X2;
    Y2 = other.Y2;
    Z2 = other.Z2;
    return *this;
  }
  ~edi_measid() = default;

  /// @brief Sets the string ID for the measurement from a string like "1000.0001" and make a pair of integers for the major and minor parts.
  /// @param id The string ID to set.
  void set_string_id(const std::string &id) {
    const auto pos = id.find('.');
    if (pos == std::string::npos || pos == 0 || pos + 1 == id.size())
      throw std::runtime_error("edi_measid: invalid ID: " + id);
    uint64_t major = 0, minor = 0;
    const auto first = std::from_chars(id.data(), id.data() + pos, major);
    const auto second = std::from_chars(id.data() + pos + 1, id.data() + id.size(), minor);
    if (first.ec != std::errc{} || first.ptr != id.data() + pos ||
        second.ec != std::errc{} || second.ptr != id.data() + id.size())
      throw std::runtime_error("edi_measid: invalid ID: " + id);
    ID = {major, minor};
  }

  /// @brief Parses the input string to extract measurement information.
  /// @param input The input string containing measurement data.
  /// @details The input string should contain fields like ID, CHTYPE, X, Y, Z, X2, Y2, Z2.
  /// @details Example: >EMEAS ID=1000.0001 CHTYPE=EX X=-3.000000e+01 Y=0.000000e+00 Z=0.000000e+00 X2=3.000000e+01  Y2=0.000000e+00 Z2=0.000000e+00
  /// @details Example: >HMEAS ID=1003.0001 CHTYPE=HY X=0.000000e+00 Y=0.000000e+00 Z=0.000000e+00 X2=0.000000e+00 Y2=0.000000e+00 Z2=0.000000e+00
  /// @details ID and CHTYPE are required; coordinates are optional.
  /// @return True if parsing is successful, false otherwise.
  bool parse_definemeas(const std::string &input) {
    std::istringstream iss(input);
    std::string marker;
    if (!(iss >> marker) || (marker != ">EMEAS" && marker != ">HMEAS"))
      return false;
    edi_measid parsed;
    bool has_id = false, has_chtype = false;
    while (iss >> std::ws && !iss.eof()) {
      std::string key, value;
      if (!std::getline(iss, key, '=') || iss.eof())
        return false;
      key = edi_detail::trim(key);
      if (key.empty() || key.find_first_of(" \t\r\n") != std::string::npos)
        return false;
      iss >> std::ws;
      if (iss.peek() == '"') {
        iss.get();
        if (!std::getline(iss, value, '"'))
          return false;
      } else if (!(iss >> value)) {
        return false;
      }
      if (key == "ID") {
        if (has_id)
          return false;
        parsed.set_string_id(value);
        has_id = true;
      } else if (key == "CHTYPE") {
        if (has_chtype || value.empty())
          return false;
        parsed.CHTYPE = value;
        has_chtype = true;
      } else if (key == "X" || key == "Y" || key == "Z" || key == "X2" || key == "Y2" || key == "Z2") {
        std::size_t end = 0;
        const auto coordinate = std::stod(value, &end);
        if (end != value.size() || !std::isfinite(coordinate))
          throw std::runtime_error("edi_measid: invalid coordinate " + key + ": " + value);
        if (key == "X")
          parsed.X = coordinate;
        else if (key == "Y")
          parsed.Y = coordinate;
        else if (key == "Z")
          parsed.Z = coordinate;
        else if (key == "X2")
          parsed.X2 = coordinate;
        else if (key == "Y2")
          parsed.Y2 = coordinate;
        else
          parsed.Z2 = coordinate;
      }
    }
    if (!has_id || !has_chtype)
      return false;
    *this = parsed;
    return true;
  }

  /// @brief Parses the input string to extract inside MTSECT block information.
  /// @param input The input string
  /// @details string like EX=1000.0001 or  EY = 1001.0001 or HX = 1002.0001 ...
  /// @return True if parsing is successful, false otherwise.
  bool parse_mtsect(const std::string &input) {
    // check if we have a valid input string CONTAINING "=" AND "."
    if (input.find('=') == std::string::npos || input.find('.') == std::string::npos) {
      return false;
    }

    std::istringstream iss(input);
    std::string token;
    while (iss >> token) {
      auto pos = token.find('=');
      if (pos == std::string::npos) {
        continue;
      }
      this->CHTYPE = token.substr(0, pos);
      std::string value = token.substr(pos + 1);
      this->set_string_id(value);

      // Here you can store or process the key-value pairs as needed
    }
    return true;
  }

  std::string get_string_id() const {
    std::ostringstream oss;
    // second part of the ID after the dot must be 4 chars, filled with leading zeros if necessary
    oss << ID.first << '.' << std::setw(4) << std::setfill('0') << ID.second;
    return oss.str();
  }

  std::string get_chtype() const {
    return CHTYPE;
  }
  /// @brief Equality operator for edi_measid. we don't need the positions.
  /// @param other The other edi_measid object to compare with.
  /// @return True if both ID and CHTYPE are equal, false otherwise.
  bool operator==(const edi_measid &other) const {
    return ID == other.ID && CHTYPE == other.CHTYPE;
  }

  std::pair<uint64_t, uint64_t> ID;                               ///< channel identifier like 1000.0001
  std::string CHTYPE;                                             ///< channel type, string like EX or HY
  double X = 0.0, Y = 0.0, Z = 0.0, X2 = 0.0, Y2 = 0.0, Z2 = 0.0; ///< relative coordinates referenced to edi_definemeas
};

/// @brief Class representing the measurement definition block, ">=DEFINEMEAS" in an EDI file.
class edi_definemeas {
public:
  edi_definemeas() {}
  ~edi_definemeas() = default;

  /// @brief Rewind and read DEFINEMEAS metadata, leaving the first '>' line unread.
  void parse_definemeas(std::ifstream &file) {
    edi_detail::find_section(file, ">=DEFINEMEAS", "parse_definemeas");
    std::string line;
    while (edi_detail::read_section_line(file, line, "parse_definemeas")) {
      const auto pos = line.find('=');
      if (pos == std::string::npos)
        continue;

      const auto key = edi_detail::trim(line.substr(0, pos));
      const auto value = edi_detail::trim(line.substr(pos + 1));
      if (key == "MAXCHAN")
        MAXCHAN = std::stoi(value);
      else if (key == "MAXMEAS")
        MAXMEAS = std::stoi(value);
      else if (key == "MAXRUN")
        MAXRUN = std::stoi(value);
      else if (key == "REFELEV")
        REFELEV = std::stod(value);
      else if (key == "REFLAT")
        REFLAT = value;
      else if (key == "REFLOC")
        REFLOC = value;
      else if (key == "REFLONG")
        REFLONG = value;
      else if (key == "REFTYPE")
        REFTYPE = value;
    }
  }

  /// @brief Read measurement records following DEFINEMEAS metadata.
  /// @details Leave the next non-measurement section marker unread.
  void parse_measurements(std::ifstream &file) {
    std::vector<edi_measid> measurements;
    std::string line, record;
    const auto finish_record = [&] {
      if (record.empty())
        return;
      edi_measid measurement;
      if (!measurement.parse_definemeas(record))
        throw std::runtime_error("parse_measurements: invalid measurement: " + record);
      measurements.push_back(std::move(measurement));
      record.clear();
    };
    while (!file.eof()) {
      const auto position = file.tellg();
      if (position == std::streampos(-1))
        throw std::runtime_error("parse_measurements: cannot determine stream position");
      if (!std::getline(file, line)) {
        if (file.bad() || !file.eof())
          throw std::runtime_error("parse_measurements: stream read error");
        break;
      }
      const auto trimmed = edi_detail::trim(line);
      if (trimmed.starts_with(">")) {
        finish_record();
        if (trimmed.starts_with(">!"))
          continue;
        std::istringstream header(trimmed);
        std::string marker;
        header >> marker;
        if (marker != ">EMEAS" && marker != ">HMEAS") {
          file.clear();
          file.seekg(position);
          if (!file)
            throw std::runtime_error("parse_measurements: cannot rewind to next block");
          break;
        }
        record = trimmed;
      } else if (!record.empty() && !trimmed.empty()) {
        record += " " + trimmed;
      } else if (!trimmed.empty()) {
        throw std::runtime_error("parse_measurements: unexpected content after DEFINEMEAS metadata: " + trimmed);
      }
    }
    finish_record();
    MEAS = std::move(measurements);
  }

  int MAXCHAN = 9;
  int MAXMEAS = 1000;
  int MAXRUN = 999;
  double REFELEV = 0.0;
  std::string REFLAT = "00:00:00";
  std::string REFLOC = "auto";
  std::string REFLONG = "00:00:00";
  std::string REFTYPE = "CART";
  std::vector<edi_measid> MEAS;
};

class edi_mtsect {
public:
  edi_mtsect() {};
  edi_mtsect(const edi_mtsect &other) {
    SECTID = other.SECTID;
    NFREQ = other.NFREQ;
    MEAS = other.MEAS;
  }
  edi_mtsect(edi_mtsect &&) = default;
  edi_mtsect &operator=(const edi_mtsect &) = default;
  edi_mtsect &operator=(edi_mtsect &&) = default;
  ~edi_mtsect() = default;

  /// @brief Rewind and read MTSECT metadata, leaving the first '>' line unread.
  /// @throws std::runtime_error if the block is missing or its metadata is invalid.
  void parse_mtsect(std::ifstream &file) {
    edi_detail::find_section(file, ">=MTSECT", "parse_mtsect");
    std::string line;
    std::vector<edi_measid> measurements;
    while (edi_detail::read_section_line(file, line, "parse_mtsect")) {
      const auto pos = line.find('=');
      if (pos == std::string::npos)
        continue;
      const auto key = edi_detail::trim(line.substr(0, pos));
      const auto value = edi_detail::trim(line.substr(pos + 1));
      if (key == "SECTID")
        SECTID = value;
      else if (key == "NFREQ")
        NFREQ = edi_detail::parse_unsigned<decltype(NFREQ)>(value, key);
      else {
        edi_measid measurement;
        if (measurement.parse_mtsect(key + "=" + value))
          measurements.push_back(std::move(measurement));
        else if (key == "EX" || key == "EY" || key == "EZ" || key == "HX" || key == "HY" || key == "HZ" ||
                 key == "HXR" || key == "HYR" || key == "HZR")
          throw std::runtime_error("parse_mtsect: invalid measurement ID for " + key + ": " + value);
      }
    }
    MEAS = std::move(measurements);
  }
  std::string SECTID;
  size_t NFREQ = 0;
  std::vector<edi_measid> MEAS;
};

class edi_file {
public:
  edi_file() = default;
  explicit edi_file(const std::filesystem::path &path) : file_path(path), file(path) {
    if (!file.is_open())
      throw std::runtime_error("edi_file: cannot open " + file_path.string());
  }
  bool open_file(const std::filesystem::path &path) {
    file_path = path;
    file.open(path);
    return file.is_open();
  }

  /// @brief Close the currently open file.
  void close_file() {
    if (file.is_open())
      file.close();
  }
  ~edi_file() {
    close_file();
  }

  /// @brief Read the first MTSECT and its HEAD and measurement metadata.
  /// @details Previously read data is preserved if parsing fails. SPECTRASECT is skipped;
  /// a file without MTSECT or with other additional sections is not supported.
  /// @throws std::runtime_error on a missing section, invalid data or stream errors.
  /// @return Number of frequencies in the first numeric block.
  std::size_t read() {
    if (!file.is_open())
      throw std::runtime_error("edi_file::read: file is not open");

    edi_head parsed_head;
    edi_definemeas parsed_definemeas;
    edi_mtsect parsed_mtsect;
    parsed_head.parse_head(file);
    parsed_definemeas.parse_definemeas(file);
    parsed_definemeas.parse_measurements(file);
    parsed_mtsect.parse_mtsect(file);
    auto parsed_blocks = read_edi_number_blocks();
    if (parsed_blocks.empty() || parsed_blocks.front().first.id != "FREQ")
      throw std::runtime_error("edi_file::read: first numeric block is not FREQ");
    const auto frequencies = parsed_blocks.front().second.size();
    if (frequencies != parsed_mtsect.NFREQ)
      throw std::runtime_error("edi_file::read: FREQ count does not match NFREQ");

    std::string line, marker;
    while (std::getline(file, line)) {
      std::istringstream input(line);
      if (!(input >> marker))
        continue;
      if (marker == ">END")
        break;
      if (marker.starts_with(">=") && marker != ">=SPECTRASECT")
        throw std::runtime_error("edi_file::read: additional EDI sections are not supported: " + marker);
    }
    if (file.bad() || (file.fail() && !file.eof()))
      throw std::runtime_error("edi_file::read: stream read error");

    head = std::move(parsed_head);
    definemeas = std::move(parsed_definemeas);
    mtsect = std::move(parsed_mtsect);
    blocks = std::move(parsed_blocks);
    return frequencies;
  }

  /// @brief Get the number of frequencies, the vector size of numeric blocks.
  size_t size() const {
    return blocks.empty() ? 0 : blocks.front().second.size();
  }

  /// @brief Rewind the open file and replace blocks with the first MTSECT's numeric blocks.
  /// @details Skip preceding content and MTSECT metadata/comments. Stop before the
  /// next '>=' or '>END', or at EOF. Previously parsed blocks survive a failed parse.
  /// @return Number of numeric blocks read.
  /// @throws std::runtime_error on a missing MTSECT, malformed blocks or stream errors.
  std::size_t parse_edi_number_blocks() {
    blocks = read_edi_number_blocks();
    return blocks.size();
  }

  /// @brief Build one response per frequency with complete impedance, in file order.
  /// @details Preserve EDI field units and ZROT/TROT angles without rotating data.
  /// Convert variances to standard deviations. Missing impedance skips a frequency;
  /// absent variance blocks produce zero errors. Missing tipper and explicit missing
  /// values in existing variance blocks become NaN. Absent rotation blocks mean zero degrees.
  /// Match COH blocks to Ex/Hy and Ey/Hx measurement IDs; missing coherence is NaN.
  /// Coherence above 1 is clamped to 1 to correct numerical overshoot.
  /// @throws std::runtime_error on invalid frequencies, negative variances, ambiguous
  /// components, unsupported rotation references or inconsistent block lengths.
  std::vector<MTResponse> getResponses() const {
    if (blocks.empty())
      return {};
    if (blocks.front().first.id != "FREQ")
      throw std::runtime_error("edi_file::getResponses: first numeric block is not FREQ");

    const auto count = size();
    const auto missing = std::numeric_limits<double>::quiet_NaN();
    const auto is_missing = [&](const double value) {
      return !std::isfinite(value) || value == head.empty || std::abs(value) >= treat_as_out_of_range;
    };
    const auto get_values = [&](const std::string &id, const std::string &rotation = "", const double absent = std::numeric_limits<double>::quiet_NaN()) {
      const std::vector<double> *values = nullptr;
      for (const auto &block : blocks) {
        if (block.first.id != id)
          continue;
        if (values)
          throw std::runtime_error("edi_file::getResponses: ambiguous block: " + id);
        if (block.second.size() != count)
          throw std::runtime_error("edi_file::getResponses: " + id + " count does not match FREQ");
        if (!block.first.rot.empty() && block.first.rot != rotation)
          throw std::runtime_error("edi_file::getResponses: unsupported rotation reference in " + id + ": " + block.first.rot);
        if (!block.first.rot.empty() &&
            std::none_of(blocks.begin(), blocks.end(), [&](const auto &candidate) { return candidate.first.id == rotation; }))
          throw std::runtime_error("edi_file::getResponses: missing rotation block: " + rotation);
        values = &block.second;
      }
      return values ? *values : std::vector<double>(count, absent);
    };
    const auto get_complex = [&](const std::string &real_id, const std::string &imag_id, const std::string &rotation) {
      const auto real = get_values(real_id, rotation);
      const auto imag = get_values(imag_id, rotation);
      std::vector<std::complex<double>> values;
      values.reserve(count);
      for (size_t i = 0; i < count; ++i)
        values.emplace_back(is_missing(real[i]) || is_missing(imag[i]) ? std::complex<double>(missing, missing)
                                                                    : std::complex<double>(real[i], imag[i]));
      return values;
    };
    const auto get_errors = [&](const std::string &id, const std::string &rotation) {
      auto values = get_values(id, rotation, 0.0);
      for (auto &value : values) {
        if (is_missing(value))
          value = missing;
        else if (value < 0)
          throw std::runtime_error("edi_file::getResponses: negative variance in " + id);
        else
          value = std::sqrt(value);
      }
      return values;
    };

    const auto freq = get_values("FREQ");
    for (const auto value : freq)
      if (is_missing(value) || value <= 0)
        throw std::runtime_error("edi_file::getResponses: invalid frequency");
    const auto zxx = get_complex("ZXXR", "ZXXI", "ZROT");
    const auto zxy = get_complex("ZXYR", "ZXYI", "ZROT");
    const auto zyx = get_complex("ZYXR", "ZYXI", "ZROT");
    const auto zyy = get_complex("ZYYR", "ZYYI", "ZROT");
    const auto errxx = get_errors("ZXX.VAR", "ZROT");
    const auto errxy = get_errors("ZXY.VAR", "ZROT");
    const auto erryx = get_errors("ZYX.VAR", "ZROT");
    const auto erryy = get_errors("ZYY.VAR", "ZROT");
    const auto tx = get_complex("TXR.EXP", "TXI.EXP", "TROT");
    const auto ty = get_complex("TYR.EXP", "TYI.EXP", "TROT");
    const auto errtx = get_errors("TXVAR.EXP", "TROT");
    const auto errty = get_errors("TYVAR.EXP", "TROT");
    const auto get_coherence = [&](const std::string &electric, const std::string &magnetic) {
      const auto find_measurement = [&](const std::string &type) {
        return std::find_if(mtsect.MEAS.begin(), mtsect.MEAS.end(), [&](const auto &measurement) {
          return measurement.get_chtype() == type;
        });
      };
      const auto e = find_measurement(electric);
      const auto h = find_measurement(magnetic);
      std::vector<double> values(count, missing);
      if (e == mtsect.MEAS.end() || h == mtsect.MEAS.end())
        return values;
      bool found = false;
      for (const auto &block : blocks) {
        if (block.first.id != "COH")
          continue;
        edi_measid first, second;
        first.set_string_id(block.first.MEAS1);
        second.set_string_id(block.first.MEAS2);
        if (!((first.ID == e->ID && second.ID == h->ID) || (first.ID == h->ID && second.ID == e->ID)))
          continue;
        if (found)
          throw std::runtime_error("edi_file::getResponses: ambiguous coherence for " + electric + "/" + magnetic);
        if (block.second.size() != count)
          throw std::runtime_error("edi_file::getResponses: COH count does not match FREQ");
        values = block.second;
        for (auto &value : values) {
          if (is_missing(value))
            value = missing;
          else if (value < 0)
            throw std::runtime_error("edi_file::getResponses: negative coherence");
          else
            value = std::min(value, 1.0);
        }
        found = true;
      }
      return values;
    };
    const auto cexhy = get_coherence("EX", "HY");
    const auto ceyhx = get_coherence("EY", "HX");
    auto zrot = get_values("ZROT", "", 0);
    auto trot = get_values("TROT", "", 0);
    for (auto *angles : {&zrot, &trot})
      for (auto &value : *angles)
        if (is_missing(value))
          value = missing;

    std::vector<MTResponse> responses;
    responses.reserve(count);
    for (size_t i = 0; i < count; ++i) {
      if (!std::isfinite(zxx[i].real()) || !std::isfinite(zxy[i].real()) ||
          !std::isfinite(zyx[i].real()) || !std::isfinite(zyy[i].real()))
        continue;
      MTResponse_struct response;
      response.Z << zxx[i], zxy[i], zyx[i], zyy[i];
      response.Z_err << errxx[i], errxy[i], erryx[i], erryy[i];
      response.T << tx[i], ty[i];
      response.T_err << errtx[i], errty[i];
      response.C << cexhy[i], ceyhx[i];
      response.f = freq[i];
      responses.emplace_back(response);
      responses.back().add_Z_rotation(zrot[i]);
      responses.back().add_T_rotation(trot[i]);
    }
    return responses;
  }

private:
  std::vector<std::pair<edi_block_id, std::vector<double>>>
  read_edi_number_blocks() {
    if (!file.is_open())
      throw std::runtime_error("edi_file::parse_edi_number_blocks: file is not open");
    file.clear();
    file.seekg(0, std::ios::beg);
    if (!file)
      throw std::runtime_error("edi_file::parse_edi_number_blocks: cannot rewind file");

    std::string line, record;
    bool found_mtsect = false;
    while (std::getline(file, line)) {
      std::istringstream header(line);
      if (header >> record && record == ">=MTSECT") {
        found_mtsect = true;
        break;
      }
    }
    if (file.bad() || (file.fail() && !file.eof()))
      throw std::runtime_error("edi_file::parse_edi_number_blocks: stream read error");
    if (!found_mtsect)
      throw std::runtime_error("edi_file::parse_edi_number_blocks: missing >=MTSECT");

    decltype(blocks) parsed_blocks;
    std::vector<edi_block_id> existing_block_ids;
    while (file && !file.eof()) {
      const auto position = file.tellg();
      if (position == std::streampos(-1))
        throw std::runtime_error("edi_file::parse_edi_number_blocks: cannot determine stream position");
      if (!std::getline(file, line))
        break;
      std::istringstream header(line);
      if (!(header >> record) || record.front() != '>' || record.compare(0, 2, ">!") == 0)
        continue;
      file.clear();
      file.seekg(position);
      if (!file)
        throw std::runtime_error("edi_file::parse_edi_number_blocks: cannot rewind to block");
      if (record.compare(0, 2, ">=") == 0 || record == ">END")
        break;
      auto block = parse_edi_number_block(existing_block_ids, file);
      existing_block_ids.push_back(block.first);
      parsed_blocks.push_back(std::move(block));
    }
    if (file.bad() || (file.fail() && !file.eof()))
      throw std::runtime_error("edi_file::parse_edi_number_blocks: stream read error");
    return parsed_blocks;
  }

public:
  edi_head head;
  edi_info info;
  edi_definemeas definemeas;
  edi_mtsect mtsect;
  edi_measid measid;
  std::vector<std::pair<edi_block_id, std::vector<double>>> blocks;
  std::filesystem::path file_path;
  std::ifstream file;
};
#endif // EDI_HPP
