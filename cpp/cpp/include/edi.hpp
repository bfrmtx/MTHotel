#ifndef EDI_HPP
#define EDI_HPP
#include <Eigen/Core>
#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <locale>
#include <map>
#include <optional>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

using key = std::string;
using value = std::variant<std::string, double, int64_t>;
using key_value_map = std::map<key, value>;
enum class option_type { text,
                         date,
                         latitude,
                         longitude,
                         number,
                         integer,
                         identifier };
enum class option_requirement { required,
                                optional,
                                required_for_measured_data };
using head_option_type = option_type;
using head_option_requirement = option_requirement;

struct option_definition {
  std::string description;
  option_type type;
  option_requirement requirement;
  // An empty string default also indicates that the option permits a blank value.
  std::optional<value> default_value = std::nullopt;
  std::optional<int64_t> minimum = std::nullopt;
  std::vector<std::string> allowed_values = {};
  std::optional<double> maximum = std::nullopt;
  bool exclusive_minimum = false;
};
using head_option = option_definition;
using option_schema = std::map<key, option_definition>;

inline const std::map<key, head_option> head_opt{
    {"DATAID", {"Identifier for data set", head_option_type::text, head_option_requirement::required}},
    {"ACQBY", {"Name of acquisition contractor or other party", head_option_type::text, head_option_requirement::required}},
    {"FILEBY", {"Name of file contractor or other party", head_option_type::text, head_option_requirement::required}},
    {"ACQDATE", {"Date of start of data acquisition", head_option_type::date, head_option_requirement::required}},
    {"ENDDATE", {"Date of end of data acquisition", head_option_type::date, head_option_requirement::optional, std::string{}}},
    {"FILEDATE", {"Date EDI file was written", head_option_type::date, head_option_requirement::required}},
    {"COUNTRY", {"Name of country of acquisition", head_option_type::text, head_option_requirement::optional, std::string{}}},
    {"STATE", {"State(s) or province(s) of acquisition", head_option_type::text, head_option_requirement::optional, std::string{}}},
    {"COUNTY", {"County(s) of acquisition", head_option_type::text, head_option_requirement::optional, std::string{}}},
    {"PROSPECT", {"Name of associated prospect(s)", head_option_type::text, head_option_requirement::optional, std::string{}}},
    {"LOC", {"Description of location of acquisition", head_option_type::text, head_option_requirement::optional, std::string{}}},
    {"LAT", {"Average approximate latitude of acquisition", head_option_type::latitude, head_option_requirement::required_for_measured_data, std::string{}}},
    {"LONG", {"Average approximate longitude of acquisition", head_option_type::longitude, head_option_requirement::required_for_measured_data, std::string{}}},
    {"ELEV", {"Average approximate elevation of acquisition", head_option_type::number, head_option_requirement::optional, std::string{}}},
    {"UNITS", {"Units for elevation", head_option_type::text, head_option_requirement::optional, std::string{"M"}, std::nullopt, {"M", "FT"}}},
    {"STDVERS", {"Version of EDI format for this file", head_option_type::text, head_option_requirement::required}},
    {"PROGVERS", {"Version ID for program writing file", head_option_type::text, head_option_requirement::required}},
    {"PROGDATE", {"Last revision of program writing file", head_option_type::text, head_option_requirement::required}},
    {"MAXSECT", {"Maximum data sections in EDI file", head_option_type::integer, head_option_requirement::optional, int64_t{16}, int64_t{1}}},
    {"BINDATA", {"Tag for binary data file", head_option_type::text, head_option_requirement::optional, std::string{}}},
    {"EMPTY", {"Value representing no data", head_option_type::number, head_option_requirement::optional, 1.0e32}},
};

/// SEG sections 9.1-9.3. MAXRUN=0 follows the notes and default, despite the table's >=1 restriction.
inline const option_schema definemeas_opt{
    {"MAXCHAN", {"Maximum number of channels", option_type::integer, option_requirement::optional, int64_t{16}, int64_t{1}}},
    {"MAXRUN", {"Maximum run number", option_type::integer, option_requirement::optional, int64_t{0}, int64_t{0}}},
    {"MAXMEAS", {"Maximum number of measurements", option_type::integer, option_requirement::optional, int64_t{64}, int64_t{1}}},
    {"UNITS", {"Units for sensor offsets", option_type::text, option_requirement::optional, std::string{"M"}, std::nullopt, {"M", "FT"}}},
    {"REFTYPE", {"Type of offsets from reference", option_type::text, option_requirement::optional, std::string{"CART"}}},
    {"REFLOC", {"Location of reference", option_type::text, option_requirement::optional, std::string{}}},
    {"REFLAT", {"Latitude of reference", option_type::latitude, option_requirement::required_for_measured_data, std::string{}}},
    {"REFLONG", {"Longitude of reference", option_type::longitude, option_requirement::required_for_measured_data, std::string{}}},
    {"REFELEV", {"Elevation of reference", option_type::number, option_requirement::required_for_measured_data, std::string{}}},
};

inline const option_schema emeas_opt{
    {"ID", {"Measurement ID", option_type::identifier, option_requirement::required}},
    {"CHTYPE", {"Electric channel type", option_type::text, option_requirement::required, std::nullopt, std::nullopt, {"EX", "EY", "REX", "REY"}}},
    {"X", {"First electrode north offset", option_type::number, option_requirement::required}},
    {"Y", {"First electrode east offset", option_type::number, option_requirement::required}},
    {"Z", {"First electrode up offset", option_type::number, option_requirement::optional, std::string{}}},
    {"X2", {"Second electrode north offset", option_type::number, option_requirement::required}},
    {"Y2", {"Second electrode east offset", option_type::number, option_requirement::required}},
    {"Z2", {"Second electrode up offset", option_type::number, option_requirement::optional, std::string{}}},
    {"ACQCHAN", {"Acquisition channel description", option_type::text, option_requirement::optional, std::string{}}},
    {"FILTER", {"Acquisition filter description", option_type::text, option_requirement::optional, std::string{}}},
    {"GAIN", {"Acquisition gain", option_type::number, option_requirement::optional, std::string{}, int64_t{0}, {}, std::nullopt, true}},
    {"MEASDATE", {"Date of run", option_type::date, option_requirement::optional, std::string{}}},
};

// HMEAS Z follows section 9.3 hint 5 (optional), rather than the table's "Required".
inline const option_schema hmeas_opt{
    {"ID", {"Measurement ID", option_type::identifier, option_requirement::required}},
    {"CHTYPE", {"Magnetic channel type", option_type::text, option_requirement::required, std::nullopt, std::nullopt, {"HX", "HY", "HZ", "RHX", "RHY", "RHZ"}}},
    {"X", {"Sensor north offset", option_type::number, option_requirement::required}},
    {"Y", {"Sensor east offset", option_type::number, option_requirement::required}},
    {"Z", {"Sensor up offset", option_type::number, option_requirement::optional, std::string{}}},
    {"AZM", {"Sensor azimuth", option_type::number, option_requirement::required, std::nullopt, int64_t{-180}, {}, 180.0}},
    {"DIP", {"Sensor dip", option_type::number, option_requirement::optional, 0.0, int64_t{-90}, {}, 90.0}},
    {"ACQCHAN", {"Acquisition channel description", option_type::text, option_requirement::optional, std::string{}}},
    {"FILTER", {"Acquisition filter description", option_type::text, option_requirement::optional, std::string{}}},
    {"SENSOR", {"Sensor description", option_type::text, option_requirement::optional, std::string{}}},
    {"GAIN", {"Acquisition gain", option_type::number, option_requirement::optional, std::string{}, int64_t{0}, {}, std::nullopt, true}},
    {"MEASDATE", {"Date of run", option_type::date, option_requirement::optional, std::string{}}},
};

inline const option_schema mtsect_opt{
    {"SECTID", {"Section identifier", option_type::text, option_requirement::optional, std::string{}}},
    {"NFREQ", {"Frequency count", option_type::integer, option_requirement::required, std::nullopt, int64_t{1}}},
    {"EX", {"Ex measurement ID", option_type::identifier, option_requirement::optional, std::string{}}},
    {"EY", {"Ey measurement ID", option_type::identifier, option_requirement::optional, std::string{}}},
    {"EZ", {"Ez measurement ID", option_type::identifier, option_requirement::optional, std::string{}}},
    {"HX", {"Hx measurement ID", option_type::identifier, option_requirement::optional, std::string{}}},
    {"HY", {"Hy measurement ID", option_type::identifier, option_requirement::optional, std::string{}}},
    {"HZ", {"Hz measurement ID", option_type::identifier, option_requirement::optional, std::string{}}},
    {"RX", {"Remote Hx measurement ID", option_type::identifier, option_requirement::optional, std::string{}}},
    {"RY", {"Remote Hy measurement ID", option_type::identifier, option_requirement::optional, std::string{}}},
};

inline const option_schema spectrasect_opt{
    {"SECTID", {"Section identifier", option_type::text, option_requirement::optional, std::string{}}},
    {"NCHAN", {"Channel count", option_type::integer, option_requirement::required, std::nullopt, int64_t{1}}},
    {"NFREQ", {"Frequency count", option_type::integer, option_requirement::required, std::nullopt, int64_t{1}}},
    {"MAXBLKS", {"Maximum blocks", option_type::integer, option_requirement::optional, int64_t{16}, int64_t{1}}},
    {"CHKSUM", {"Data checksum", option_type::number, option_requirement::optional, std::string{}}},
};

inline const option_schema numeric_block_opt{
    {"ROT", {"Rotation reference", option_type::text, option_requirement::optional, std::string{}}},
    {"MEAS1", {"First coherence measurement", option_type::identifier, option_requirement::optional, std::string{}}},
    {"MEAS2", {"Second coherence measurement", option_type::identifier, option_requirement::optional, std::string{}}},
    {"SECTID", {"Section identifier", option_type::text, option_requirement::optional, std::string{}}},
    {"NCHAN", {"Channel count", option_type::integer, option_requirement::optional, std::string{}, int64_t{1}}},
    {"FREQ", {"Frequency in Hz", option_type::number, option_requirement::optional, std::nullopt, int64_t{0}, {}, std::nullopt, true}},
    {"BW", {"Bandwidth in Hz", option_type::number, option_requirement::optional, std::nullopt, int64_t{0}, {}, std::nullopt, true}},
    // Weighted averaging can lead to a number of independent samples which is not an integer
    {"AVGT", {"Independent time averages", option_type::number, option_requirement::optional, 1.0, int64_t{0}, {}, std::nullopt, true}},
    {"AVGF", {"Independent frequency averages", option_type::number, option_requirement::optional, 1.0, int64_t{0}, {}, std::nullopt, true}},
    {"ROTSPEC", {"Spectral rotation angle", option_type::number, option_requirement::optional, std::string{}}},
    {"SEGNUM", {"Partial spectral segment", option_type::integer, option_requirement::optional, int64_t{0}, int64_t{0}}},
    {"BAND", {"Frequency band", option_type::text, option_requirement::optional, std::string{}}},
    {"CHKSUM", {"Data checksum", option_type::number, option_requirement::optional, std::string{}}},
};

inline const option_schema coherence_block_opt = [] {
  auto schema = numeric_block_opt;
  for (const auto name : {"MEAS1", "MEAS2"}) {
    auto &option = schema.at(name);
    option.requirement = option_requirement::required;
    option.default_value.reset();
  }
  return schema;
}();

namespace edi_detail {
inline bool space(char c) {
  return std::isspace(static_cast<unsigned char>(c));
}

inline bool letter(char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

inline bool digit(char c) {
  return c >= '0' && c <= '9';
}

inline bool valid_id(const std::string &text) {
  const auto dot = text.find('.');
  const auto channel = text.substr(0, dot);
  const auto fraction = dot == std::string::npos ? std::string{} : text.substr(dot + 1);
  const auto digits = [](const std::string &s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), digit);
  };
  return text.size() <= 16 && digits(channel) && channel.find_first_not_of('0') != std::string::npos &&
         (dot == std::string::npos || digits(fraction));
}

// Decimal IDs are not floating-point values: leading fractional zeros are significant.
inline std::string canonical_id(const std::string &text) {
  if (!valid_id(text))
    throw std::runtime_error("edi: invalid measurement ID: " + text);
  const auto dot = text.find('.');
  const auto channel = text.substr(0, dot);
  const auto fraction = dot == std::string::npos ? std::string{} : text.substr(dot + 1);
  const auto first = channel.find_first_not_of('0');
  const auto last = fraction.find_last_not_of('0');
  return channel.substr(first) + (last == std::string::npos ? std::string{} : "." + fraction.substr(0, last + 1));
}

inline bool option_start(const std::string &text, std::size_t pos) {
  if (pos == text.size() || !letter(text[pos]))
    return false;
  while (pos < text.size() && (letter(text[pos]) || digit(text[pos])))
    ++pos;
  while (pos < text.size() && space(text[pos]))
    ++pos;
  return pos < text.size() && text[pos] == '=';
}

inline bool valid_date(const std::string &text) {
  if (text.size() != 8 || text[2] != '/' || text[5] != '/')
    return false;
  for (const auto i : {0, 1, 3, 4, 6, 7})
    if (!digit(text[i]))
      return false;
  const int month = (text[0] - '0') * 10 + text[1] - '0';
  const int day = (text[3] - '0') * 10 + text[4] - '0';
  const int year = (text[6] - '0') * 10 + text[7] - '0';
  const int days[] = {31, (year % 4 == 0 ? 29 : 28), 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return month >= 1 && month <= 12 && day >= 1 && day <= days[month - 1];
}

inline bool number(const std::string &text, double &result) {
  std::istringstream input(text);
  input.imbue(std::locale::classic());
  return static_cast<bool>(input >> result) && std::isfinite(result) && (input >> std::ws).eof();
}

inline bool coordinate(const std::string &text, int limit) {
  const auto first = text.find(':');
  const auto second = first == std::string::npos ? first : text.find(':', first + 1);
  if (first == std::string::npos || second == std::string::npos || text.find(':', second + 1) != std::string::npos)
    return false;
  const auto degrees = text.substr(0, first);
  const auto minutes = text.substr(first + 1, second - first - 1);
  const auto seconds = text.substr(second + 1);
  const auto unsigned_digits = [](const std::string &s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), digit);
  };
  const auto degree_digits = degrees.substr(!degrees.empty() && (degrees[0] == '+' || degrees[0] == '-') ? 1 : 0);
  const auto dot = seconds.find('.');
  const auto seconds_integer = seconds.substr(0, dot);
  const auto seconds_fraction = dot == std::string::npos ? std::string{} : seconds.substr(dot + 1);
  if (!unsigned_digits(degree_digits) || !unsigned_digits(minutes) ||
      (dot == std::string::npos ? !unsigned_digits(seconds_integer)
                                : (seconds_integer.empty() && seconds_fraction.empty()) ||
                                      (!seconds_integer.empty() && !unsigned_digits(seconds_integer)) ||
                                      (!seconds_fraction.empty() && !unsigned_digits(seconds_fraction))))
    return false;
  double d, m, s;
  return number(degree_digits, d) && number(minutes, m) && number(seconds, s) &&
         d <= limit && m < 60 && s < 60 && (d < limit || (m == 0 && s == 0));
}

inline std::string read_head_text(std::istream &input) {
  input >> std::ws;
  std::string marker(5, '\0');
  if (!input.read(marker.data(), marker.size()) || marker != ">HEAD" ||
      (input.peek() != std::char_traits<char>::eof() && !space(static_cast<char>(input.peek())) && input.peek() != '>'))
    throw std::runtime_error("edi: expected >HEAD as first block");

  std::string text;
  bool quoted = false;
  for (;;) {
    const auto next = input.peek();
    if (next == std::char_traits<char>::eof()) {
      if (input.bad() || !input.eof())
        throw std::runtime_error("edi: error reading HEAD");
      break;
    }
    const char c = static_cast<char>(input.get());
    if (c == '"')
      quoted = !quoted;
    if (c == '>' && !quoted) {
      if (input.peek() != '!') {
        if (input.eof())
          input.clear(input.rdstate() & ~std::ios::eofbit);
        input.putback(c);
        if (!input)
          throw std::runtime_error("edi: cannot preserve next block marker");
        break;
      }
      input.get();
      char comment;
      while (input.get(comment) && comment != '!') {
      }
      if (!input)
        throw std::runtime_error("edi: unterminated comment in HEAD");
      text += ' ';
    } else {
      text += c;
    }
  }
  if (quoted)
    throw std::runtime_error("edi: unterminated quoted HEAD value");
  return text;
}
inline std::string upper(std::string text) {
  std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::toupper(c); });
  return text;
}

inline std::optional<value> convert(const std::string &raw, bool quoted, const option_definition &option) {
  const bool blank = raw.empty() || (quoted && std::all_of(raw.begin(), raw.end(), space));
  if (blank) {
    if (quoted && option.default_value && std::holds_alternative<std::string>(*option.default_value) &&
        std::get<std::string>(*option.default_value).empty())
      return std::string{};
    return std::nullopt;
  }
  if (raw.size() > 16 || !std::all_of(raw.begin(), raw.end(), [](unsigned char c) {
        return c >= 32 && c <= 126 && c != '"' && c != '>';
      }))
    return std::nullopt;
  if (option.type == option_type::text) {
    if ((!quoted && std::any_of(raw.begin(), raw.end(), space)) ||
        (!option.allowed_values.empty() && std::find(option.allowed_values.begin(), option.allowed_values.end(), raw) == option.allowed_values.end()))
      return std::nullopt;
    return raw;
  }
  if (quoted)
    return std::nullopt;
  if (option.type == option_type::date)
    return valid_date(raw) ? std::optional<value>{raw} : std::nullopt;
  if (option.type == option_type::latitude || option.type == option_type::longitude)
    return coordinate(raw, option.type == option_type::latitude ? 90 : 180) ? std::optional<value>{raw} : std::nullopt;
  if (option.type == option_type::identifier)
    return valid_id(raw) ? std::optional<value>{raw} : std::nullopt;
  const auto in_range = [&](auto n) {
    return (!option.minimum || (option.exclusive_minimum ? n > *option.minimum : n >= *option.minimum)) &&
           (!option.maximum || n <= *option.maximum);
  };
  if (option.type == option_type::number) {
    double n = 0;
    return number(raw, n) && in_range(n) ? std::optional<value>{n} : std::nullopt;
  }
  int64_t n = 0;
  const char *first = raw.data();
  const char *last = first + raw.size();
  if (*first == '+')
    ++first;
  const auto conversion = std::from_chars(first, last, n);
  return conversion.ec == std::errc{} && conversion.ptr == last && in_range(n) ? std::optional<value>{n} : std::nullopt;
}

struct option_values {
  key_value_map attributes;
  std::map<key, std::string> numeric_text;
  std::map<key, std::string> problems;

  std::vector<std::string> issues() const {
    std::vector<std::string> result;
    for (const auto &[name, message] : problems)
      result.push_back(message);
    return result;
  }
};

inline option_values parse_options(const std::string &text, const option_schema &schema, const std::string &block) {
  option_values parsed;
  std::size_t pos = 0;
  while (pos < text.size()) {
    while (pos < text.size() && space(text[pos]))
      ++pos;
    if (pos == text.size())
      break;
    if (!option_start(text, pos))
      throw std::runtime_error("edi: malformed " + block + " option");
    const auto begin = pos++;
    while (pos < text.size() && (letter(text[pos]) || digit(text[pos])))
      ++pos;
    const auto name = upper(text.substr(begin, pos - begin));
    while (pos < text.size() && space(text[pos]))
      ++pos;
    ++pos;
    const auto after_equal = pos;
    while (pos < text.size() && space(text[pos]))
      ++pos;

    const bool quoted = pos < text.size() && text[pos] == '"';
    std::string raw;
    if (pos > after_equal && option_start(text, pos)) {
      // The next option starts before this one supplied a value.
    } else if (quoted) {
      const auto end = text.find('"', ++pos);
      if (end == std::string::npos)
        throw std::runtime_error("edi: unterminated " + block + " value for " + name);
      raw = text.substr(pos, end - pos);
      pos = end + 1;
    } else {
      const auto start = pos;
      while (pos < text.size() && !space(text[pos]))
        ++pos;
      raw = text.substr(start, pos - start);
    }
    bool trailing = false;
    while (pos < text.size()) {
      const auto before_space = pos;
      while (pos < text.size() && space(text[pos]))
        ++pos;
      if (pos == text.size() || option_start(text, pos))
        break;
      const auto start = pos;
      while (pos < text.size() && !space(text[pos]))
        ++pos;
      raw += text.substr(before_space, start - before_space) + text.substr(start, pos - start);
      trailing = true;
    }
    const auto definition = schema.find(name);
    if (definition == schema.end()) {
      parsed.problems[name] = "unknown " + block + " option: " + name;
      continue;
    }
    if (parsed.attributes.contains(name))
      throw std::runtime_error("edi: duplicate " + block + " option: " + name);
    if (name == "CHTYPE")
      raw = upper(raw);
    auto result = quoted && trailing ? std::nullopt : convert(raw, quoted, definition->second);
    if (block == "HEAD" && name == "STDVERS" && raw != "1.0")
      result = std::nullopt;
    if (!result) {
      parsed.problems[name] = "invalid " + block + " value for " + name + ": " + raw;
      result = std::string{};
    } else if (std::holds_alternative<double>(*result) || std::holds_alternative<int64_t>(*result)) {
      parsed.numeric_text.emplace(name, raw);
    }
    parsed.attributes.emplace(name, std::move(*result));
  }
  for (const auto &[name, option] : schema)
    if (option.requirement == option_requirement::required && !parsed.attributes.contains(name))
      parsed.problems[name] = "missing required " + block + " option: " + name;
  return parsed;
}

inline const value &get_option(const option_values &fields, const option_schema &schema, const key &name) {
  if (const auto item = fields.attributes.find(name); item != fields.attributes.end())
    return item->second;
  if (const auto definition = schema.find(name); definition != schema.end() && definition->second.default_value)
    return *definition->second.default_value;
  throw std::runtime_error("edi: no value for option: " + name);
}

inline void write_value(std::ostream &out, const value &item, const std::string &numeric_text) {
  if (const auto text = std::get_if<std::string>(&item)) {
    if (text->empty() || std::any_of(text->begin(), text->end(), space))
      out << '"' << *text << '"';
    else
      out << *text;
  } else {
    out << numeric_text;
  }
}

inline void write_options(std::ostream &out, const option_values &fields) {
  for (const auto &[name, item] : fields.attributes) {
    out << "  " << name << '=';
    write_value(out, item, std::holds_alternative<std::string>(item) ? std::string{} : fields.numeric_text.at(name));
    out << '\n';
  }
}

inline void set_option(option_values &fields, const option_schema &schema, const key &name, const value &item) {
  const auto definition = schema.find(name);
  if (definition == schema.end())
    throw std::runtime_error("edi: unknown option: " + name);
  std::string raw;
  const auto text = std::get_if<std::string>(&item);
  if (text) {
    raw = *text;
  } else {
    char buffer[128];
    const auto converted = std::holds_alternative<double>(item)
                               ? std::to_chars(buffer, buffer + sizeof(buffer), std::get<double>(item))
                               : std::to_chars(buffer, buffer + sizeof(buffer), std::get<int64_t>(item));
    if (converted.ec != std::errc{})
      throw std::runtime_error("edi: cannot format option: " + name);
    raw.assign(buffer, converted.ptr);
  }
  const bool quoted = text && (text->empty() || definition->second.type == option_type::text);
  const auto converted = convert(raw, quoted, definition->second);
  if (!converted || converted->index() != item.index())
    throw std::runtime_error("edi: invalid value for option: " + name);
  fields.attributes.insert_or_assign(name, *converted);
  if (!text)
    fields.numeric_text.insert_or_assign(name, raw);
  else
    fields.numeric_text.erase(name);
  fields.problems.erase(name);
}

inline std::string trim(const std::string &text) {
  const auto first = std::find_if_not(text.begin(), text.end(), space);
  const auto last = std::find_if_not(text.rbegin(), text.rend(), space).base();
  return first >= last ? std::string{} : std::string(first, last);
}

// Modern EDI files also use unterminated >! comments and standalone #, ! or // comment lines.
inline std::string uncomment(std::string line, bool keep_counts = false) {
  line = trim(line);
  if (line.starts_with("#") || line.starts_with("!") || (!keep_counts && line.starts_with("//")))
    return {};
  bool quoted = false;
  for (std::size_t i = 0; i < line.size(); ++i) {
    if (line[i] == '"')
      quoted = !quoted;
    if (!quoted && line.compare(i, 2, ">!") == 0) {
      const auto end = line.find('!', i + 2);
      line.replace(i, end == std::string::npos ? line.size() - i : end - i + 1, " ");
    }
  }
  return trim(line);
}

struct definition_line {
  std::streampos position;
  std::string text;
};

inline bool read_definition_line(std::istream &input, definition_line &line, bool keep_counts = false) {
  if (input.bad() || (input.fail() && !input.eof()))
    throw std::runtime_error("edi: error reading measurement definitions");
  if (input.eof())
    return false;
  line.position = input.tellg();
  if (line.position == std::streampos(-1))
    throw std::runtime_error("edi: measurement definitions require a seekable input stream");
  if (!std::getline(input, line.text)) {
    if (input.bad() || !input.eof())
      throw std::runtime_error("edi: error reading measurement definitions");
    return false;
  }
  line.text = uncomment(std::move(line.text), keep_counts);
  return true;
}

inline void unread_definition_line(std::istream &input, const definition_line &line) {
  input.clear();
  input.seekg(line.position);
  if (!input)
    throw std::runtime_error("edi: cannot preserve next measurement block");
}

inline std::string marker(const std::string &line) {
  return line.substr(0, line.find_first_of(" \t\r\n"));
}

struct definition_record {
  std::string text;
  std::vector<std::string> issues;
};

inline definition_record read_definition_record(std::istream &input, const definition_line &header) {
  const auto block = marker(header.text);
  definition_record record{header.text.substr(block.size()), {}};
  definition_line line;
  while (read_definition_line(input, line)) {
    if (line.text.starts_with(">")) {
      unread_definition_line(input, line);
      break;
    }
    if (!line.text.empty()) {
      if (option_start(line.text, 0))
        record.text += "\n" + line.text;
      else
        record.issues.push_back("ignored non-option line in " + block + ": " + line.text);
    }
  }
  return record;
}

template <typename Integer>
inline Integer parse_unsigned(const std::string &text, const std::string &field) {
  Integer result{};
  const auto parsed = std::from_chars(text.data(), text.data() + text.size(), result);
  if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size())
    throw std::runtime_error("edi: invalid " + field + ": " + text);
  return result;
}

inline std::size_t positive_count(const value &item, const std::string &field) {
  const auto count = std::get_if<int64_t>(&item);
  if (!count || *count <= 0 || static_cast<uint64_t>(*count) > std::numeric_limits<std::size_t>::max())
    throw std::runtime_error("edi: invalid " + field);
  return static_cast<std::size_t>(*count);
}

inline double required_number(const value &item, const std::string &field) {
  const auto n = std::get_if<double>(&item);
  if (!n || !std::isfinite(*n))
    throw std::runtime_error("edi: invalid " + field);
  return *n;
}

} // namespace edi_detail

class head {
public:
  /// Read the first HEAD block; invalid values remain empty and are reported in issues().
  void read(std::istream &input) {
    fields = edi_detail::parse_options(edi_detail::read_head_text(input), head_opt, "HEAD");
  }

  const key_value_map &options() const { return fields.attributes; }
  const value &option(const key &name) const { return edi_detail::get_option(fields, head_opt, name); }
  void set(const key &name, const value &item) {
    if (name == "STDVERS" && item != value{std::string{"1.0"}})
      throw std::runtime_error("edi: invalid value for option: STDVERS");
    edi_detail::set_option(fields, head_opt, name, item);
  }
  std::vector<std::string> issues() const { return fields.issues(); }

  friend std::ostream &operator<<(std::ostream &out, const head &header) {
    out << ">HEAD\n";
    edi_detail::write_options(out, header.fields);
    return out;
  }

private:
  edi_detail::option_values fields;
};

/// One EMEAS or HMEAS record. IDs retain their original decimal spelling, never a double.
class meas_id_struct {
public:
  const std::string &id() const { return std::get<std::string>(fields.attributes.at("ID")); }
  const std::string &channel_type() const { return std::get<std::string>(fields.attributes.at("CHTYPE")); }
  const std::string &block_type() const { return block; }
  const key_value_map &options() const { return fields.attributes; }
  const value &option(const key &name) const {
    return edi_detail::get_option(fields, block == ">EMEAS" ? emeas_opt : hmeas_opt, name);
  }
  std::vector<std::string> issues() const {
    auto result = fields.issues();
    result.insert(result.end(), notes.begin(), notes.end());
    return result;
  }

  bool operator==(const meas_id_struct &other) const {
    return edi_detail::canonical_id(id()) == edi_detail::canonical_id(other.id());
  }

  friend std::ostream &operator<<(std::ostream &out, const meas_id_struct &measurement) {
    out << measurement.block << '\n';
    edi_detail::write_options(out, measurement.fields);
    return out;
  }

private:
  friend class definemeas;

  static meas_id_struct parse(const std::string &block, const edi_detail::definition_record &record) {
    meas_id_struct result;
    result.block = block;
    result.fields = edi_detail::parse_options(record.text, block == ">EMEAS" ? emeas_opt : hmeas_opt, block.substr(1));
    result.notes = record.issues;
    // Identity and type cannot be recovered as blank: downstream ID references would become ambiguous.
    for (const auto *name : {"ID", "CHTYPE"})
      if (result.fields.problems.contains(name))
        throw std::runtime_error("edi: " + result.fields.problems.at(name));
    return result;
  }

  std::string block;
  edi_detail::option_values fields;
  std::vector<std::string> notes;
};

/// SEG section 9.1 with nested EMEAS/HMEAS records, in file order.
/// R-prefixed channel types are an application convention, not a SEG channel type.
/// A second occurrence becomes remote; an additional occurrence is ambiguous and rejected.
/// options() contains explicit fields; option() also resolves omitted SEG defaults.
/// Reference-location requirements for measured versus model data need file-level validation.
class definemeas {
public:
  /// Scan forward to DEFINEMEAS; leave the first following non-measurement block unread.
  /// Input must be seekable; open file streams in binary mode for portable seek positions.
  /// Records can span lines; >! comments may end at EOL.
  /// Missing/invalid non-identity fields are diagnosed, without inventing sensor coordinates.
  void read(std::istream &input) {
    edi_detail::definition_line line;
    bool found = false;
    while (edi_detail::read_definition_line(input, line)) {
      if (edi_detail::marker(line.text) == ">=DEFINEMEAS") {
        found = true;
        break;
      }
    }
    if (!found)
      throw std::runtime_error("edi: >=DEFINEMEAS block not found");
    definemeas parsed;
    const auto record = edi_detail::read_definition_record(input, line);
    parsed.fields = edi_detail::parse_options(record.text, definemeas_opt, "DEFINEMEAS");
    parsed.notes = record.issues;
    while (edi_detail::read_definition_line(input, line)) {
      if (line.text.empty())
        continue;
      const auto block = edi_detail::marker(line.text);
      if (block != ">EMEAS" && block != ">HMEAS") {
        edi_detail::unread_definition_line(input, line);
        break;
      }
      auto measurement = meas_id_struct::parse(block, edi_detail::read_definition_record(input, line));
      for (const auto &previous : parsed.sensors)
        if (previous == measurement)
          throw std::runtime_error("edi: duplicate measurement ID: " + measurement.id());
      const auto has_type = [&](const std::string &type) {
        return std::any_of(parsed.sensors.begin(), parsed.sensors.end(),
                           [&](const auto &previous) { return previous.channel_type() == type; });
      };
      auto type = measurement.channel_type();
      if (!type.starts_with("R") && has_type(type))
        type = "R" + type;
      if (has_type(type))
        throw std::runtime_error("edi: ambiguous remote channel: " + type);
      measurement.fields.attributes.at("CHTYPE") = type;
      parsed.sensors.push_back(std::move(measurement));
    }
    *this = std::move(parsed);
  }

  const key_value_map &options() const { return fields.attributes; }
  /// Resolve omitted options from SEG defaults; explicitly invalid values remain empty.
  const value &option(const key &name) const { return edi_detail::get_option(fields, definemeas_opt, name); }
  void set(const key &name, const value &item) { edi_detail::set_option(fields, definemeas_opt, name, item); }
  const std::vector<meas_id_struct> &measurements() const { return sensors; }

  /// Resolve a SPECTRASECT ID list in its declared matrix-axis order, without sorting.
  std::vector<std::size_t> measurement_indices(const std::vector<std::string> &ids) const {
    std::vector<std::size_t> result;
    for (const auto &id : ids) {
      const auto canonical = edi_detail::canonical_id(id);
      const auto found = std::find_if(sensors.begin(), sensors.end(), [&](const auto &measurement) {
        return edi_detail::canonical_id(measurement.id()) == canonical;
      });
      if (found == sensors.end())
        throw std::runtime_error("edi: unknown measurement ID: " + id);
      const auto index = static_cast<std::size_t>(found - sensors.begin());
      if (std::find(result.begin(), result.end(), index) != result.end())
        throw std::runtime_error("edi: repeated measurement ID in section: " + id);
      result.push_back(index);
    }
    return result;
  }

  const meas_id_struct &measurement(const std::string &id) const {
    return sensors.at(measurement_indices({id}).front());
  }

  std::vector<std::string> issues() const {
    auto result = fields.issues();
    result.insert(result.end(), notes.begin(), notes.end());
    for (const auto &sensor : sensors)
      for (const auto &issue : sensor.issues())
        result.push_back(sensor.id() + ": " + issue);
    return result;
  }

  friend std::ostream &operator<<(std::ostream &out, const definemeas &definition) {
    out << ">=DEFINEMEAS\n";
    edi_detail::write_options(out, definition.fields);
    for (const auto &sensor : definition.sensors)
      out << sensor;
    return out;
  }

private:
  edi_detail::option_values fields;
  std::vector<meas_id_struct> sensors;
  std::vector<std::string> notes;
};

/// A numeric block with typed parameters and an Eigen sample vector. COH requires two distinct measurement IDs.
class numeric_record {
public:
  static numeric_record read(std::istream &input) {
    edi_detail::definition_line line;
    bool found = false;
    while (edi_detail::read_definition_line(input, line, true)) {
      if (!line.text.empty()) {
        found = true;
        break;
      }
    }
    if (!found)
      throw std::runtime_error("edi: cannot read numeric block header");
    numeric_record parsed;
    const auto count = parsed.parse_header(line.text);
    std::vector<double> samples;
    while (edi_detail::read_definition_line(input, line, true)) {
      if (line.text.starts_with(">")) {
        edi_detail::unread_definition_line(input, line);
        break;
      }
      std::istringstream values(line.text);
      std::string token;
      while (values >> token) {
        double n;
        if (!edi_detail::number(token, n))
          throw std::runtime_error("edi: invalid number in " + parsed.name + ": " + token);
        samples.push_back(n);
      }
    }
    if (samples.size() != count)
      throw std::runtime_error("edi: " + parsed.name + " declares " + std::to_string(count) +
                               " values, read " + std::to_string(samples.size()));
    if (count > static_cast<std::size_t>(std::numeric_limits<Eigen::Index>::max()))
      throw std::runtime_error("edi: numeric block is too large");
    parsed.data.resize(static_cast<Eigen::Index>(count));
    for (std::size_t i = 0; i < count; ++i)
      parsed.data[static_cast<Eigen::Index>(i)] = samples[i];
    return parsed;
  }

  const std::string &kind() const { return name; }
  const Eigen::VectorXd &samples() const { return data; }
  const key_value_map &options() const { return fields.attributes; }
  const value &option(const key &key) const {
    return edi_detail::get_option(fields, name == "COH" ? coherence_block_opt : numeric_block_opt, key);
  }
  std::vector<std::string> issues() const { return fields.issues(); }

private:
  friend class spectral_data;
  std::size_t parse_header(const std::string &line) {
    const auto separator = line.find("//");
    if (separator == std::string::npos)
      throw std::runtime_error("edi: missing numeric block count: " + line);
    std::istringstream header(line.substr(0, separator));
    char marker;
    if (!(header >> marker >> name) || marker != '>' ||
        !std::isupper(static_cast<unsigned char>(name.front())) ||
        !std::all_of(name.begin(), name.end(), [](unsigned char c) {
          return std::isupper(c) || std::isdigit(c) || c == '.' || c == '_';
        }))
      throw std::runtime_error("edi: invalid numeric block identifier: " + line);
    std::string attributes;
    std::getline(header, attributes);
    const auto &schema = name == "COH" ? coherence_block_opt : numeric_block_opt;
    fields = edi_detail::parse_options(attributes, schema, name);
    for (const auto &[key, issue] : fields.problems)
      if (schema.contains(key))
        throw std::runtime_error("edi: " + issue);
    if (name == "COH" &&
        edi_detail::canonical_id(std::get<std::string>(option("MEAS1"))) ==
            edi_detail::canonical_id(std::get<std::string>(option("MEAS2"))))
      throw std::runtime_error("edi: COH requires two distinct measurement IDs");
    std::istringstream count_line(line.substr(separator + 2));
    std::string count_text, extra;
    count_line >> count_text;
    const auto count = edi_detail::parse_unsigned<std::size_t>(count_text, "numeric block count");
    if (count_line >> extra)
      throw std::runtime_error("edi: unexpected text after numeric block count");
    return count;
  }

  std::string name;
  Eigen::VectorXd data;
  edi_detail::option_values fields;
};

/// MT section metadata and columns. Repeated COH records are kept separately by measurement pair.
class mt_data {
public:
  void read(std::istream &input) {
    edi_detail::definition_line line;
    if (!edi_detail::read_definition_line(input, line) || edi_detail::marker(line.text) != ">=MTSECT")
      throw std::runtime_error("edi: expected >=MTSECT");
    const auto record = edi_detail::read_definition_record(input, line);
    mt_data parsed;
    parsed.fields = edi_detail::parse_options(record.text, mtsect_opt, "MTSECT");
    const auto count = edi_detail::positive_count(parsed.option("NFREQ"), "MTSECT NFREQ");
    if (count > static_cast<std::size_t>(std::numeric_limits<Eigen::Index>::max()))
      throw std::runtime_error("edi: MTSECT frequency count is too large");
    for (const auto &[name, issue] : parsed.fields.problems)
      if (mtsect_opt.contains(name) && mtsect_opt.at(name).type == option_type::identifier)
        throw std::runtime_error("edi: " + issue);
    parsed.notes = record.issues;
    while (edi_detail::read_definition_line(input, line, true)) {
      if (line.text.empty())
        continue;
      edi_detail::unread_definition_line(input, line);
      if (line.text.starts_with(">=") || edi_detail::marker(line.text) == ">END")
        break;
      auto column = numeric_record::read(input);
      if (parsed.columns.empty() && column.kind() != "FREQ")
        throw std::runtime_error("edi: MTSECT first numeric block is not FREQ");
      if (column.samples().size() != static_cast<Eigen::Index>(count))
        throw std::runtime_error("edi: " + column.kind() + " count does not match NFREQ");
      if (column.kind() == "COH") {
        const auto first = edi_detail::canonical_id(std::get<std::string>(column.option("MEAS1")));
        const auto second = edi_detail::canonical_id(std::get<std::string>(column.option("MEAS2")));
        for (const auto &previous : parsed.coherence) {
          const auto a = edi_detail::canonical_id(std::get<std::string>(previous.option("MEAS1")));
          const auto b = edi_detail::canonical_id(std::get<std::string>(previous.option("MEAS2")));
          if ((a == first && b == second) || (a == second && b == first))
            throw std::runtime_error("edi: duplicate coherence measurement pair");
        }
        parsed.coherence.push_back(std::move(column));
      } else {
        const auto name = column.kind();
        if (!parsed.columns.emplace(name, std::move(column)).second)
          throw std::runtime_error("edi: duplicate numeric column: " + name);
      }
    }
    if (!parsed.columns.contains("FREQ"))
      throw std::runtime_error("edi: MTSECT missing FREQ");
    *this = std::move(parsed);
  }

  const key_value_map &options() const { return fields.attributes; }
  const value &option(const key &name) const { return edi_detail::get_option(fields, mtsect_opt, name); }
  const std::map<std::string, numeric_record> &components() const { return columns; }
  const std::vector<numeric_record> &coherences() const { return coherence; }
  const Eigen::VectorXd &frequencies() const { return columns.at("FREQ").samples(); }
  std::vector<std::string> issues() const {
    auto result = fields.issues();
    result.insert(result.end(), notes.begin(), notes.end());
    for (const auto &[name, column] : columns)
      for (const auto &issue : column.issues())
        result.push_back(issue);
    for (const auto &column : coherence)
      for (const auto &issue : column.issues())
        result.push_back(issue);
    return result;
  }

private:
  edi_detail::option_values fields;
  std::vector<std::string> notes;
  std::map<std::string, numeric_record> columns;
  std::vector<numeric_record> coherence;
};

class spectral_frame {
public:
  const Eigen::MatrixXcd &matrix() const { return data; }
  const value &option(const key &name) const { return edi_detail::get_option(fields, numeric_block_opt, name); }
  std::vector<std::string> issues() const { return fields.issues(); }

private:
  friend class spectral_data;
  edi_detail::option_values fields;
  Eigen::MatrixXcd data;
};

/// Spectral frames and measurement IDs in exactly the order declared by SPECTRASECT.
/// Unpacking is a data-format operation; MTStation ordering and conversions belong to the adapter.
class spectral_data {
public:
  void read(std::istream &input, const definemeas &definition, double empty) {
    edi_detail::definition_line line;
    if (!edi_detail::read_definition_line(input, line, true) || edi_detail::marker(line.text) != ">=SPECTRASECT")
      throw std::runtime_error("edi: expected >=SPECTRASECT");
    std::string section = line.text.substr(std::string(">=SPECTRASECT").size()) + '\n';
    while (edi_detail::read_definition_line(input, line, true)) {
      if (line.text.starts_with(">")) {
        edi_detail::unread_definition_line(input, line);
        break;
      }
      section += line.text + '\n';
    }
    const auto separator = section.find("//");
    if (separator == std::string::npos)
      throw std::runtime_error("edi: missing spectral measurement ID count");
    spectral_data parsed;
    parsed.fields = edi_detail::parse_options(section.substr(0, separator), spectrasect_opt, "SPECTRASECT");
    const auto nchan = edi_detail::positive_count(parsed.option("NCHAN"), "SPECTRASECT NCHAN");
    const auto nfreq = edi_detail::positive_count(parsed.option("NFREQ"), "SPECTRASECT NFREQ");
    edi_detail::positive_count(parsed.option("MAXBLKS"), "SPECTRASECT MAXBLKS");
    if (nchan > static_cast<std::size_t>(std::numeric_limits<Eigen::Index>::max()) / nchan)
      throw std::runtime_error("edi: spectral matrix dimensions are too large");
    std::istringstream identifiers(section.substr(separator + 2));
    std::string token;
    identifiers >> token;
    if (edi_detail::parse_unsigned<std::size_t>(token, "spectral measurement ID count") != nchan)
      throw std::runtime_error("edi: measurement ID count does not match NCHAN");
    std::vector<std::string> ids;
    while (identifiers >> token)
      ids.push_back(token);
    if (ids.size() != nchan)
      throw std::runtime_error("edi: number of measurement IDs does not match NCHAN");
    for (const auto i : definition.measurement_indices(ids))
      parsed.sensors.push_back(definition.measurements()[i]);

    const auto missing = std::numeric_limits<double>::quiet_NaN();
    while (edi_detail::read_definition_line(input, line, true)) {
      if (line.text.empty())
        continue;
      edi_detail::unread_definition_line(input, line);
      if (line.text.starts_with(">=") || line.text == ">END")
        break;
      auto block = numeric_record::read(input);
      const auto &values = block.samples();
      if (block.kind() != "SPECTRA")
        throw std::runtime_error("edi: expected >SPECTRA, got " + block.kind());
      if (values.size() != 0 && values.size() != static_cast<Eigen::Index>(nchan * nchan))
        throw std::runtime_error("edi: spectral matrix count does not match NCHAN x NCHAN");
      const auto frequency = edi_detail::required_number(block.option("FREQ"), "SPECTRA FREQ");
      for (const auto *name : {"FREQ", "BW", "AVGT", "AVGF"})
        if (edi_detail::required_number(block.option(name), name) <= 0)
          throw std::runtime_error("edi: invalid spectral frequency, bandwidth or averaging count");
      const auto &channels = block.option("NCHAN");
      if (std::holds_alternative<int64_t>(channels) && edi_detail::positive_count(channels, "SPECTRA NCHAN") != nchan)
        throw std::runtime_error("edi: block NCHAN does not match section NCHAN");
      if (std::get<int64_t>(block.option("SEGNUM")) != 0)
        throw std::runtime_error("edi: partial spectra (SEGNUM) are not supported");
      if (std::any_of(parsed.estimates.begin(), parsed.estimates.end(), [&](const auto &previous) {
            return edi_detail::required_number(previous.option("FREQ"), "SPECTRA FREQ") == frequency;
          }))
        throw std::runtime_error("edi: duplicate spectral frequency");
      spectral_frame frame;
      frame.data.resize(static_cast<Eigen::Index>(nchan), static_cast<Eigen::Index>(nchan));
      for (std::size_t row = 0; row < nchan; ++row) {
        for (std::size_t col = row; col < nchan; ++col) {
          std::complex<double> item(missing, row == col ? 0.0 : missing);
          if (values.size() != 0) {
            const auto real = values[static_cast<Eigen::Index>(col * nchan + row)];
            const auto imag = row == col ? 0.0 : values[static_cast<Eigen::Index>(row * nchan + col)];
            if (real != empty && imag != empty)
              item = {real, imag};
          }
          frame.data(static_cast<Eigen::Index>(row), static_cast<Eigen::Index>(col)) = item;
          if (row != col)
            frame.data(static_cast<Eigen::Index>(col), static_cast<Eigen::Index>(row)) = std::conj(item);
        }
      }
      frame.fields = std::move(block.fields);
      parsed.estimates.push_back(std::move(frame));
    }
    if (parsed.estimates.size() != nfreq)
      throw std::runtime_error("edi: spectra count does not match NFREQ");
    *this = std::move(parsed);
  }

  const key_value_map &options() const { return fields.attributes; }
  const value &option(const key &name) const { return edi_detail::get_option(fields, spectrasect_opt, name); }
  const std::vector<meas_id_struct> &measurements() const { return sensors; }
  const std::vector<spectral_frame> &frames() const { return estimates; }
  std::vector<std::string> issues() const {
    auto result = fields.issues();
    result.insert(result.end(), notes.begin(), notes.end());
    for (const auto &frame : estimates)
      for (const auto &issue : frame.issues())
        result.push_back(issue);
    return result;
  }

private:
  edi_detail::option_values fields;
  std::vector<meas_id_struct> sensors;
  std::vector<std::string> notes;
  std::vector<spectral_frame> estimates;
};

/// Read EDI text with binary file I/O to keep LF/CRLF seek positions stable on Windows.
class edi_file {
public:
  edi_file() = default;
  explicit edi_file(const std::filesystem::path &path) : file_path(path), file(path, std::ios::binary) {
    if (!file.is_open())
      throw std::runtime_error("edi_file: cannot open " + path.string());
  }

  bool open_file(const std::filesystem::path &path) {
    file.close();
    file.clear();
    // open the file in binary mode to keep LF/CRLF seek positions stable on Windows
    file.open(path, std::ios::binary);
    if (!file.is_open())
      throw std::runtime_error("edi_file: cannot open " + path.string());
    file_path = path;
    return true;
  }
  void close_file() { file.close(); }

  /// Read at most one MTSECT and one SPECTRASECT, in either order.
  /// A failed read preserves previously parsed data. Spectra are not converted to impedance.
  std::size_t read() {
    if (!file.is_open())
      throw std::runtime_error("edi_file::read: file is not open");
    file.clear();
    file.seekg(0);
    if (!file)
      throw std::runtime_error("edi_file::read: cannot rewind file");
    ::head parsed_head;
    ::definemeas parsed_definition;
    std::optional<mt_data> parsed_mt;
    std::optional<spectral_data> parsed_spectral;
    parsed_head.read(file);
    parsed_definition.read(file);
    const auto empty = edi_detail::required_number(parsed_head.option("EMPTY"), "HEAD EMPTY");
    edi_detail::definition_line line;
    while (edi_detail::read_definition_line(file, line, true)) {
      if (line.text.empty())
        continue;
      const auto marker = edi_detail::marker(line.text);
      if (marker == ">END")
        break;
      edi_detail::unread_definition_line(file, line);
      if (marker == ">=MTSECT" && !parsed_mt) {
        parsed_mt.emplace();
        parsed_mt->read(file);
        for (const auto &[name, item] : parsed_mt->options()) {
          if (mtsect_opt.contains(name) && mtsect_opt.at(name).type == option_type::identifier) {
            const auto &id = std::get<std::string>(item);
            if (!id.empty())
              parsed_definition.measurement(id);
          }
        }
        for (const auto &coherence : parsed_mt->coherences()) {
          parsed_definition.measurement(std::get<std::string>(coherence.option("MEAS1")));
          parsed_definition.measurement(std::get<std::string>(coherence.option("MEAS2")));
        }
      } else if (marker == ">=SPECTRASECT" && !parsed_spectral) {
        parsed_spectral.emplace();
        parsed_spectral->read(file, parsed_definition, empty);
      } else {
        throw std::runtime_error("edi_file::read: additional EDI sections are not supported: " + marker);
      }
    }
    if (!parsed_mt && !parsed_spectral)
      throw std::runtime_error("edi_file::read: missing >=MTSECT or >=SPECTRASECT");
    const auto count = parsed_mt ? static_cast<std::size_t>(parsed_mt->frequencies().size()) : parsed_spectral->frames().size();
    header_data = std::move(parsed_head);
    definition_data = std::move(parsed_definition);
    impedance_data = std::move(parsed_mt);
    spectra_data = std::move(parsed_spectral);
    return count;
  }

  std::size_t size() const {
    if (impedance_data)
      return static_cast<std::size_t>(impedance_data->frequencies().size());
    return spectra_data ? spectra_data->frames().size() : 0;
  }

  const ::head &header() const { return header_data; }
  const ::definemeas &definition() const { return definition_data; }
  const std::optional<mt_data> &mt() const { return impedance_data; }
  const std::optional<spectral_data> &spectral() const { return spectra_data; }

  std::vector<std::string> issues() const {
    auto result = header_data.issues();
    for (const auto &issue : definition_data.issues())
      result.push_back(issue);
    if (impedance_data)
      for (const auto &issue : impedance_data->issues())
        result.push_back(issue);
    if (spectra_data)
      for (const auto &issue : spectra_data->issues())
        result.push_back(issue);
    return result;
  }

private:
  ::head header_data;
  ::definemeas definition_data;
  std::optional<mt_data> impedance_data;
  std::optional<spectral_data> spectra_data;
  std::filesystem::path file_path;
  std::ifstream file;
};

#endif // EDI_HPP