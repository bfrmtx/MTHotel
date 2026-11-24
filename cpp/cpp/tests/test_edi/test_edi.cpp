#include "edi.hpp"
#include "edi_mt_adapter.hpp"
#include "mt_station.hpp"

#include <chrono>
#include <cstdlib>
#include <iostream>

namespace {

void require(bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}

template <typename Block>
void require_issue(const Block &header, const std::string &message) {
  const auto issues = header.issues();
  require(std::any_of(issues.begin(), issues.end(),
                      [&](const auto &issue) { return issue.find(message) != std::string::npos; }),
          "expected EDI issue was not reported");
}

template <typename Function>
void require_rejected(Function function, const std::string &message) {
  try {
    function();
  } catch (const std::runtime_error &error) {
    require(std::string(error.what()).find(message) != std::string::npos, "unexpected EDI parser error");
    return;
  }
  throw std::runtime_error("invalid EDI input was accepted");
}

class temporary_edi_file {
public:
  temporary_edi_file() {
    directory = std::filesystem::temp_directory_path() /
                ("mthotel_test_edi2_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    require(std::filesystem::create_directory(directory), "could not create EDI test directory");
    path = directory / "metadata.edi";
  }

  ~temporary_edi_file() {
    std::error_code error;
    std::filesystem::remove(path, error);
    if (error)
      std::cerr << "Could not remove EDI test file: " << error.message() << '\n';
    std::filesystem::remove(directory, error);
    if (error)
      std::cerr << "Could not remove EDI test directory: " << error.message() << '\n';
  }

  std::filesystem::path directory, path;
};

void test_schema() {
  const std::vector<std::string> names{
      "DATAID", "ACQBY", "FILEBY", "ACQDATE", "ENDDATE", "FILEDATE", "COUNTRY",
      "STATE", "COUNTY", "PROSPECT", "LOC", "LAT", "LONG", "ELEV", "UNITS",
      "STDVERS", "PROGVERS", "PROGDATE", "MAXSECT", "BINDATA", "EMPTY"};
  require(head_opt.size() == names.size(), "wrong number of HEAD option definitions");
  for (const auto &name : names)
    require(head_opt.contains(name), "missing HEAD option definition");
  for (const auto *name : {"DATAID", "ACQBY", "FILEBY", "ACQDATE", "FILEDATE", "STDVERS", "PROGVERS", "PROGDATE"}) {
    const auto &option = head_opt.at(name);
    require(option.requirement == head_option_requirement::required && !option.default_value,
            "required HEAD option has a default or is not required");
  }
  require(head_opt.at("ACQDATE").type == head_option_type::date &&
              head_opt.at("PROGDATE").type == head_option_type::text,
          "HEAD date or text type is incorrect");
  for (const auto *name : {"LAT", "LONG"})
    require(head_opt.at(name).requirement == head_option_requirement::required_for_measured_data &&
                std::get<std::string>(head_opt.at(name).default_value.value()).empty(),
            "conditional position requirement or blank default is incorrect");
  const auto &elev = head_opt.at("ELEV");
  require(elev.type == head_option_type::number && std::get<std::string>(elev.default_value.value()).empty(),
          "optional elevation must allow a blank rather than defaulting to zero");
  const auto &units = head_opt.at("UNITS");
  require(std::get<std::string>(units.default_value.value()) == "M" &&
              units.allowed_values == std::vector<std::string>({"M", "FT"}),
          "elevation units default or allowed values are incorrect");
  const auto &maxsect = head_opt.at("MAXSECT");
  require(maxsect.type == head_option_type::integer && std::get<int64_t>(maxsect.default_value.value()) == 16 &&
              maxsect.minimum == 1,
          "maximum section count definition is incorrect");
  require(head_opt.at("EMPTY").type == head_option_type::number &&
              std::get<double>(head_opt.at("EMPTY").default_value.value()) == 1.0e32,
          "empty-value definition is incorrect");
}

void test_sample() {
  const auto path = std::filesystem::path(EDI_TEST_DATA_DIR) / std::filesystem::path(u8"Sar\u0131\u00e7am.edi");
  std::ifstream input(path);
  require(static_cast<bool>(input), "could not open Saricam EDI");
  head header;
  header.read(input);
  const auto &options = header.options();
  require(options.size() == 17 && !options.contains("REFLOC"), "unknown sample option was not ignored");
  require(std::get<std::string>(options.at("DATAID")) == "GEO" &&
              std::get<std::string>(options.at("LAT")) == "39:01:34.308" &&
              std::get<double>(options.at("ELEV")) == 1088.31 &&
              std::get<double>(options.at("EMPTY")) == 1e32 &&
              std::get<int64_t>(options.at("MAXSECT")) == 12,
          "sample HEAD values were not parsed");
  for (const auto *name : {"ACQDATE", "ENDDATE", "FILEDATE"}) {
    require(std::get<std::string>(options.at(name)).empty(), "invalid sample date was not left empty");
    require_issue(header, std::string("invalid HEAD value for ") + name);
  }
  require_issue(header, "unknown HEAD option: REFLOC");
  require(input.peek() == '>', "next section marker was consumed");
  std::string next;
  std::getline(input, next);
  require(next == ">INFO", "wrong next section");

  std::ostringstream printed;
  printed << header;
  require(printed.str().starts_with(">HEAD\n") &&
              printed.str().find("  EMPTY=1E+32\n") != std::string::npos,
          "HEAD output lost the marker or numeric representation");
  std::istringstream roundtrip(printed.str() + ">INFO\n");
  head reread;
  reread.read(roundtrip);
  require(reread.options() == options && roundtrip.peek() == '>', "HEAD stream roundtrip changed values");

  temporary_edi_file fixture;
  {
    std::ofstream output(fixture.path);
    output << header;
    output.close();
    require(static_cast<bool>(output), "could not write HEAD file");
  }
  std::ifstream output(fixture.path);
  require(static_cast<bool>(output), "could not reopen HEAD file");
  std::ostringstream file_text;
  file_text << output.rdbuf();
  require(!output.bad() && file_text.str() == printed.str(), "file and stream output differ");
  output.close();

  std::cout << header;
  for (const auto &issue : header.issues())
    std::cerr << "HEAD: " << issue << '\n';
}

void test_options() {
  std::istringstream input(
      ">HEAD DATAID=\"BGR 2002\" ACQBY=bfr >! comment ! FILEBY=bfr\n"
      "ACQDATE=10/31/02 FILEDATE=07/02/03 STDVERS=1.0 PROGVERS=1.0 PROGDATE=16/5/03\n"
      "LAT=+90:00:00 LONG=-122:20:.5 ELEV=1234567890123456 MAXSECT=16 EMPTY=1.0E32\n"
      ">INFO\n");
  head header;
  header.read(input);
  require(header.issues().empty(), "valid HEAD options were rejected");
  require(std::get<std::string>(header.options().at("DATAID")) == "BGR 2002",
          "quotes were not removed from the string value");
  require(std::get<std::string>(header.options().at("PROGDATE")) == "16/5/03",
          "PROGDATE was incorrectly treated as a date");
  std::ostringstream output;
  output << header;
  require(output.str().find("DATAID=\"BGR 2002\"") != std::string::npos &&
              output.str().find("ELEV=1234567890123456") != std::string::npos,
          "quoted string or original numeric spelling was not written");
  std::istringstream roundtrip(output.str());
  head reread;
  reread.read(roundtrip);
  require(reread.issues().empty() && reread.options() == header.options(), "valid HEAD did not roundtrip");

  std::istringstream invalid(
      ">HEAD DATAID=\"value\"junk ACQDATE=02/30/20 FILEDATE=auto "
      "LAT=91:00:00 LONG=1:60:00 UNITS=KM MAXSECT=0 EMPTY=1junk COUNTRY= STATE=X >INFO\n");
  header.read(invalid);
  for (const auto *name : {"DATAID", "ACQDATE", "FILEDATE", "LAT", "LONG", "UNITS", "MAXSECT", "EMPTY", "COUNTRY"}) {
    require(std::get<std::string>(header.options().at(name)).empty(), "invalid value was not left empty");
    require_issue(header, std::string("invalid HEAD value for ") + name);
  }
  require(std::get<std::string>(header.options().at("STATE")) == "X", "missing value consumed the next option");
  require_issue(header, "missing required HEAD option: ACQBY");

  const auto previous = header.options();
  for (const auto *text : {">INFO\n", ">HEAD DATAID=one DATAID=two\n", ">HEAD DATAID=\"unclosed\n"}) {
    std::istringstream malformed(text);
    bool rejected = false;
    try {
      header.read(malformed);
    } catch (const std::runtime_error &) {
      rejected = true;
    }
    require(rejected && header.options() == previous, "malformed HEAD was accepted or replaced existing data");
  }
  std::ostringstream failed;
  failed.setstate(std::ios::badbit);
  require(!(failed << header), "HEAD output hid a stream failure");
  std::istringstream final_marker(">HEAD DATAID=GEO >");
  header.read(final_marker);
  require(final_marker.peek() == '>', "final block marker was consumed");
}

void test_definition_samples() {
  const std::vector<std::filesystem::path> names{
      "brh.edi", "KXT008A.edi", std::filesystem::path(u8"Sar\u0131\u00e7am.edi")};
  for (const auto &name : names) {
    std::ifstream input(std::filesystem::path(EDI_TEST_DATA_DIR) / name, std::ios::binary);
    require(static_cast<bool>(input), "could not open EDI sample");
    head header;
    header.read(input);
    definemeas definition;
    definition.read(input);
    const bool phoenix = name == "KXT008A.edi";
    require(definition.measurements().size() == (phoenix ? 7 : 5), "wrong sample measurement count");
    require(std::get<std::string>(definition.option("UNITS")) == "M", "explicit or default sensor units were lost");
    require(std::get<int64_t>(definition.option("MAXRUN")) == 999, "sample MAXRUN was not parsed");
    std::string next;
    std::getline(input, next);
    require(edi_detail::trim(next) == (phoenix ? ">=SPECTRASECT" : ">=MTSECT"), "definition parser consumed the following section");

    if (name == "brh.edi") {
      require(std::get<std::string>(header.options().at("DATAID")) == "BGR 2002" &&
                  std::get<std::string>(definition.option("REFLOC")) == "BRH Bramhof",
              "quoted sample strings were not unquoted");
      const auto &ex = definition.measurement("1031.002");
      require(std::get<double>(ex.option("X")) == -46.2 && std::get<double>(ex.option("X2")) == 47 &&
                  std::get<std::string>(ex.option("ACQCHAN")) == "ADU06/EFP06 /0/",
              "multiline EMEAS coordinates or metadata were lost");
      require(definition.issues().empty(), "valid brh definitions were rejected");
    } else if (phoenix) {
      const std::vector<std::string> ids{"081.008", "082.008", "083.008", "084.008", "085.008", "086.008", "087.008"};
      const std::vector<std::string> types{"HX", "HY", "HZ", "EX", "EY", "RHX", "RHY"};
      for (std::size_t i = 0; i < ids.size(); ++i)
        require(definition.measurements()[i].id() == ids[i] && definition.measurements()[i].channel_type() == types[i],
                "Phoenix IDs, record order or remote labels were changed");
      require(definition.measurement("84.0080").id() == "084.008", "equivalent decimal ID did not resolve");

      std::string section, line;
      std::size_t count = 0;
      while (std::getline(input, line)) {
        const auto separator = line.find("//");
        if (separator != std::string::npos) {
          std::istringstream number(line.substr(separator + 2));
          require(static_cast<bool>(number >> count), "cannot read sample spectral ID count");
          break;
        }
        section += line + '\n';
      }
      const option_schema schema{
          {"SECTID", {"Section identifier", option_type::text, option_requirement::optional, std::string{}}},
          {"NCHAN", {"Channel count", option_type::integer, option_requirement::required}},
          {"NFREQ", {"Frequency count", option_type::integer, option_requirement::required}},
          {"MAXBLKS", {"Maximum blocks", option_type::integer, option_requirement::optional, int64_t{16}}}};
      const auto options = edi_detail::parse_options(section, schema, "SPECTRASECT");
      require(options.problems.empty() &&
                  std::get<std::string>(options.attributes.at("SECTID")) == "KXT008-08A",
              "quoted spectral section ID was not stored without quotes");
      require(count == 7, "unexpected spectral ID list length");
      std::vector<std::string> axes(count);
      for (auto &id : axes)
        require(static_cast<bool>(input >> id), "cannot read sample spectral ID");
      require(definition.measurement_indices(axes) == std::vector<std::size_t>({0, 1, 2, 3, 4, 5, 6}),
              "actual SPECTRASECT IDs did not map to the measurement records");
      std::reverse(axes.begin(), axes.end());
      require(definition.measurement_indices(axes) == std::vector<std::size_t>({6, 5, 4, 3, 2, 1, 0}),
              "ID lookup sorted the requested matrix axes");
      require(definition.issues().empty(), "valid Phoenix definitions were rejected");
    } else {
      require(std::get<double>(definition.option("REFELEV")) == 1088.31 &&
                  definition.measurement("1000.0001").channel_type() == "EX",
              "Saricam reference position or measurement IDs were lost");
      require_issue(definition, "missing required HMEAS option: AZM");
      require_issue(definition, "unknown HMEAS option: X2");
    }

    std::ostringstream printed;
    printed << header << '\n' << definition;
    std::istringstream roundtrip(printed.str() + "\n>=MTSECT\n");
    head reread_head;
    reread_head.read(roundtrip);
    definemeas reread;
    reread.read(roundtrip);
    require(reread_head.options() == header.options() && reread.options() == definition.options() &&
                reread.measurements().size() == definition.measurements().size(),
            "sample header or definition metadata did not roundtrip");
    for (std::size_t i = 0; i < reread.measurements().size(); ++i)
      require(reread.measurements()[i].options() == definition.measurements()[i].options() &&
                  reread.measurements()[i].id() == definition.measurements()[i].id(),
              "sample measurement values or original ID spelling did not roundtrip");
    temporary_edi_file fixture;
    {
      std::ofstream output(fixture.path);
      output << header << '\n' << definition;
      output.close();
      require(static_cast<bool>(output), "could not write sample metadata file");
    }
    std::ifstream saved(fixture.path, std::ios::binary);
    require(static_cast<bool>(saved), "could not reopen sample metadata file");
    head saved_head;
    saved_head.read(saved);
    definemeas saved_definition;
    saved_definition.read(saved);
    require(saved_head.options() == header.options() && saved_definition.options() == definition.options() &&
                saved_definition.measurements().size() == definition.measurements().size(),
            "file metadata output differs from in-memory metadata");
    for (std::size_t i = 0; i < saved_definition.measurements().size(); ++i)
      require(saved_definition.measurements()[i].options() == definition.measurements()[i].options(),
              "file measurement output differs from in-memory measurements");
    std::cout << "\n" << name << '\n' << printed.str();
    for (const auto &issue : definition.issues())
      std::cerr << name << ": " << issue << '\n';
  }
}

void test_file_line_endings() {
  const auto path = std::filesystem::path(EDI_TEST_DATA_DIR) / std::filesystem::path(u8"Sar\u0131\u00e7am.edi");
  const auto check = [](edi_file &source) {
    require(source.read() == 47 && source.definition().measurements().size() == 5,
            "line endings changed the sample frequency or measurement count");
    const auto &ex = source.definition().measurement("1000.0001");
    const auto &ey = source.definition().measurement("1001.0001");
    require(std::get<double>(ex.option("X")) == -30 && std::get<double>(ex.option("X2")) == 30 &&
                std::get<double>(ey.option("Y")) == -30 && std::get<double>(ey.option("Y2")) == 30,
            "signed scientific-notation electrode offsets were not parsed");
  };
  for (const auto *newline : {"\n", "\r\n"}) {
    temporary_edi_file fixture;
    std::ifstream input(path, std::ios::binary);
    require(static_cast<bool>(input), "could not open Saricam EDI");
    std::ofstream output(fixture.path, std::ios::binary);
    std::string line;
    while (std::getline(input, line)) {
      if (!line.empty() && line.back() == '\r')
        line.pop_back();
      output << line << newline;
    }
    require(input.eof() && !input.bad(), "could not read line-ending fixture source");
    output.close();
    require(static_cast<bool>(output), "could not write line-ending fixture");

    edi_file constructed(fixture.path);
    check(constructed);
    check(constructed);
    constructed.close_file();
    constructed.open_file(fixture.path);
    check(constructed);

    edi_file opened;
    opened.open_file(fixture.path);
    check(opened);
  }
}

void test_definition_editing_and_ids() {
  std::istringstream input(
      ">=DEFINEMEAS\n"
      "# external line comment\n"
      ">! comment without closing exclamation\n"
      "REFLAT=bad REFLONG=7:35:3.363 REFELEV=0\n"
      "free text comment\n"
      ">HMEAS ID=084.008 CHTYPE=Hx X=0 Y=0 AZM=0\n"
      ">! comment between records !\n"
      ">HMEAS ID=085.008 CHTYPE=HX X=1 Y=2 AZM=90\n"
      ">HMEAS ID=084.0008 CHTYPE=HY X=3 Y=4 AZM=0\n"
      ">HMEAS ID=086.008 CHTYPE=RHY X=5 Y=6 AZM=90\n"
      ">EMEAS ID=7 CHTYPE=EX X=-1 Y=0 X2=1 Y2=0 GAIN=1.5\n"
      ">EMEAS ID=8 CHTYPE=EX X=-2 Y=0 X2=2 Y2=0\n"
      ">=SPECTRASECT\n");
  definemeas definition;
  definition.read(input);
  require(definition.measurement("85.008").channel_type() == "RHX" &&
              definition.measurement("86.008").channel_type() == "RHY" &&
              definition.measurement("8").channel_type() == "REX",
          "duplicate or explicitly remote channels were not normalized exactly once");
  require(definition.measurement_indices({"84.0008", "00084.0080", "7.0"}) == std::vector<std::size_t>({2, 0, 4}),
          "decimal IDs lost fractional zeros, channel zeros or integer identity");
  require(std::get<double>(definition.measurement("7").option("GAIN")) == 1.5, "non-integer gain was lost");
  require(std::get<double>(definition.measurement("84.008").option("DIP")) == 0 &&
              std::get<int64_t>(definition.option("MAXCHAN")) == 16 &&
              std::get<int64_t>(definition.option("MAXRUN")) == 0,
          "omitted measurement or definition defaults were not resolved");
  require(std::get<std::string>(definition.option("REFLAT")).empty(), "invalid reference latitude was not left empty");
  require_issue(definition, "invalid DEFINEMEAS value for REFLAT");
  require_issue(definition, "ignored non-option line");
  definition.set("REFLAT", std::string{"52:25:27.085"});
  definition.set("REFLONG", std::string{"7:35:3.363"});
  definition.set("REFELEV", 1088.31);
  definition.set("UNITS", std::string{"FT"});
  require(std::get<std::string>(definition.option("REFLAT")) == "52:25:27.085" &&
              std::get<double>(definition.option("REFELEV")) == 1088.31 &&
              std::get<std::string>(definition.option("UNITS")) == "FT",
          "definition setters did not update typed fields");
  const auto issues = definition.issues();
  require(std::none_of(issues.begin(), issues.end(), [](const auto &issue) { return issue.find("REFLAT") != std::string::npos; }),
          "repairing a field left a stale diagnostic");
  const auto previous = definition.options();
  require_rejected([&] { definition.set("UNITS", std::string{"KM"}); }, "invalid value");
  require_rejected([&] { definition.set("REFLAT", std::string{"91:00:00"}); }, "invalid value");
  require_rejected([&] { definition.set("REFELEV", std::numeric_limits<double>::quiet_NaN()); }, "invalid value");
  require_rejected([&] { definition.set("UNKNOWN", 1.0); }, "unknown option");
  require(definition.options() == previous, "failed setters changed definition metadata");
  require_rejected([&] { definition.measurement("999"); }, "unknown measurement ID");
  require_rejected([&] { definition.measurement_indices({"084.008", "84.0080"}); }, "repeated measurement ID");
  require_rejected([&] { definition.measurement("84e-3"); }, "invalid measurement ID");

  std::ostringstream printed;
  printed << definition;
  require(printed.str().find("REFELEV=1088.31") != std::string::npos, "edited elevation was not formatted accurately");
  std::istringstream roundtrip(printed.str());
  definemeas reread;
  reread.read(roundtrip);
  require(reread.options() == definition.options() &&
              reread.measurement("85.008").channel_type() == "RHX" &&
              reread.measurement("86.008").channel_type() == "RHY",
          "edited metadata or remote labels did not roundtrip");

  for (const auto *text : {
           ">=MTSECT\n",
           ">=DEFINEMEAS\n>HMEAS CHTYPE=HX\n",
           ">=DEFINEMEAS\n>HMEAS ID=0.1 CHTYPE=HX\n",
           ">=DEFINEMEAS\n>HMEAS ID=1 CHTYPE=EX\n",
           ">=DEFINEMEAS\n>HMEAS ID=1 ID=2 CHTYPE=HX\n",
           ">=DEFINEMEAS\n>HMEAS ID=1 CHTYPE=HX\n>HMEAS ID=001.000 CHTYPE=HY\n",
           ">=DEFINEMEAS\n>HMEAS ID=1 CHTYPE=HX\n>HMEAS ID=2 CHTYPE=HX\n>HMEAS ID=3 CHTYPE=HX\n"}) {
    std::istringstream malformed(text);
    require_rejected([&] { definition.read(malformed); }, "edi:");
    require(definition.options() == previous && definition.measurements().size() == 6,
            "failed read replaced existing definitions");
  }
  std::ostringstream failed;
  failed.setstate(std::ios::badbit);
  require(!(failed << definition), "definition output hid a stream failure");
  std::istringstream failed_input;
  failed_input.setstate(std::ios::badbit);
  require_rejected([&] { definition.read(failed_input); }, "error reading measurement definitions");
}

void test_invalid_measurement_fields() {
  std::istringstream input(
      ">=DEFINEMEAS MAXCHAN=0\n"
      ">HMEAS ID=1 CHTYPE=HZ X=bad Y=0 AZM=181 DIP=-91 GAIN=0 MEASDATE=02/30/20\n");
  definemeas definition;
  definition.read(input);
  require(std::get<std::string>(definition.option("MAXCHAN")).empty(), "invalid channel limit became a default");
  const auto &sensor = definition.measurement("1");
  for (const auto *name : {"X", "AZM", "DIP", "GAIN", "MEASDATE"}) {
    require(std::get<std::string>(sensor.option(name)).empty(), "invalid measurement value was not left empty");
    require_issue(sensor, std::string("invalid HMEAS value for ") + name);
  }
  definition.set("REFLAT", std::string{});
  require(std::get<std::string>(definition.option("REFLAT")).empty(), "optional reference field could not be cleared");
}

void test_coherence_measurement_requirements() {
  const std::vector<std::pair<std::string, std::string>> invalid{
      {"MEAS2=081.008", "missing required COH option: MEAS1"},
      {"MEAS1=084.008", "missing required COH option: MEAS2"},
      {"", "missing required COH option: MEAS1"},
      {"MEAS1=\"\" MEAS2=081.008", "invalid COH value for MEAS1"},
      {"MEAS1=084.008 MEAS2=invalid", "invalid COH value for MEAS2"},
      {"MEAS1=084.008 MEAS2=84.0080", "COH requires two distinct measurement IDs"},
  };
  for (const auto &[attributes, message] : invalid) {
    std::istringstream input(">COH " + attributes + " //1\n0.8\n");
    require_rejected([&] { numeric_record::read(input); }, message);
  }
  std::istringstream input(">COH MEAS1=084.008 MEAS2=081.008 //1\n0.8\n");
  const auto coherence = numeric_record::read(input);
  require(std::get<std::string>(coherence.option("MEAS1")) == "084.008" &&
              std::get<std::string>(coherence.option("MEAS2")) == "081.008" &&
              coherence.samples()[0] == 0.8,
          "valid coherence measurements were not preserved");
}

void test_station_adapter_samples() {
  const std::vector<std::filesystem::path> names{
      "brh.edi", "KXT008A.edi", std::filesystem::path(u8"Sar\u0131\u00e7am.edi")};
  for (const auto &name : names) {
    edi_file source(std::filesystem::path(EDI_TEST_DATA_DIR) / name);
    const auto expected = name == "brh.edi" ? 53U : (name == "KXT008A.edi" ? 88U : 47U);
    require(source.read() == expected, "new parser returned the wrong sample frequency count");
    const edi_mt_adapter adapted(source);
    auto responses = adapted.getResponses();
    auto spectra = adapted.getSpectra();
    require(responses.size() == (name == "KXT008A.edi" ? 0U : expected), "wrong adapted response count");
    require(spectra.size() == (name == names.back() ? 0U : expected), "wrong adapted spectral count");
    MTStation station;
    station.addResponses(responses);
    station.addSpectra(spectra);
    require(station.size() == responses.size() && station.spectra_size() == spectra.size(),
            "new parser adapter data did not populate MTStation");
    if (source.mt()) {
      const auto &mt = *source.mt();
      for (std::size_t i = 0; i < responses.size(); ++i)
        require(responses[i].f == mt.frequencies()[static_cast<Eigen::Index>(i)], "adapter reordered response frequencies");
      require(responses[0].Z(0, 1).real() == mt.components().at("ZXYR").samples()[0] &&
                  responses[0].Z_err(0, 1) == std::sqrt(mt.components().at("ZXY.VAR").samples()[0]),
              "response field units or variance conversion changed");
      if (name == names.back()) {
        require(responses[0].C[0] == mt.coherences()[0].samples()[0], "coherence ID matching failed");
        require(std::isnan(responses[0].T[0].real()) || responses[0].T[0].real() == mt.components().at("TXR.EXP").samples()[0],
                "tipper values changed");
      }
      responses[0].Z.setZero();
      require(adapted.getResponses()[0].Z.norm() > 0, "returned response data aliases parser storage");
    }
    if (source.spectral()) {
      const auto &data = *source.spectral();
      const auto &frame = data.frames()[0];
      require(spectra[0].f == std::get<double>(frame.option("FREQ")) &&
                  spectra[0].avgt == std::get<double>(frame.option("AVGT")) &&
                  spectra[0].avgf == std::get<double>(frame.option("AVGF")) &&
                  spectra[0].bw == std::get<double>(frame.option("BW")),
              "spectral metadata was lost by the adapter");
      require(spectra[0].S.rows() == static_cast<Eigen::Index>(data.measurements().size()) &&
                  spectra[0].S.isApprox(spectra[0].S.adjoint()), "adapted spectral matrix is not Hermitian");
      if (name == "KXT008A.edi") {
        require(data.measurements()[3].id() == "084.008" && spectra[0].rotspec == -24 &&
                    spectra[0].avgt == 29655 && spectra[0].S(0, 1) == std::complex<double>(7.683e-9, 3.358e-9),
                "Phoenix IDs, spectral sign or averaging metadata changed");
      }
      const auto original = frame.matrix();
      spectra[0].S.setZero();
      require(frame.matrix().isApprox(original) && adapted.getSpectra()[0].S.norm() > 0,
              "returned spectral data aliases parser storage");
    }
    require(source.read() == expected && adapted.getResponses().size() == station.size() &&
                adapted.getSpectra().size() == station.spectra_size(), "repeated read appended data");
  }
}

std::string adapter_fixture_header() {
  return ">HEAD\n"
         "DATAID=fixture ACQBY=author FILEBY=author ACQDATE=01/01/20 FILEDATE=01/01/20\n"
         "STDVERS=1.0 PROGVERS=1.0 PROGDATE=revision EMPTY=9999\n"
         ">INFO\n"
         ">=DEFINEMEAS\n"
         "REFLAT=52:25:27.085 REFLONG=7:35:3.363 REFELEV=0 MAXRUN=999\n"
         ">HMEAS ID=081.008 CHTYPE=HX X=0 Y=0 AZM=0\n"
         ">HMEAS ID=082.008 CHTYPE=HY X=0 Y=0 AZM=90\n"
         ">EMEAS ID=084.008 CHTYPE=EX X=-1 Y=0 X2=1 Y2=0\n"
         ">EMEAS ID=085.008 CHTYPE=EY X=0 Y=-1 X2=0 Y2=1\n";
}

void write_fixture(const temporary_edi_file &fixture, const std::string &text) {
  std::ofstream output(fixture.path);
  output << text;
  output.close();
  require(static_cast<bool>(output), "could not write adapter fixture");
}

void test_adapter_boundary() {
  temporary_edi_file fixture;
  const auto spectral = adapter_fixture_header() +
                        ">=SPECTRASECT SECTID=\"test run\" NCHAN=2 NFREQ=2\n"
                        "//2\n084.008 081.008\n"
                        ">SPECTRA FREQ=2 BW=1 AVGT=1.5 AVGF=2.5 ROTSPEC=-24 //4\n"
                        "4 3\n2 9\n"
                        ">SPECTRA FREQ=1 BW=0.5 //0\n>END\n";
  write_fixture(fixture, spectral);
  edi_file source(fixture.path);
  require(source.read() == 2, "spectral adapter fixture failed to parse");
  const edi_mt_adapter adapted(source);
  const auto &data = *source.spectral();
  require(data.measurements()[0].id() == "084.008" &&
              data.frames()[0].matrix()(0, 1) == std::complex<double>(2, 3),
          "parser did not retain the declared spectral-axis order");
  const auto converted = adapted.getSpectra();
  require(converted[0].S(0, 0) == std::complex<double>(9, 0) &&
              converted[0].S(0, 1) == std::complex<double>(2, -3) &&
              converted[0].S(1, 0) == std::complex<double>(2, 3) &&
              converted[0].S(1, 1) == std::complex<double>(4, 0),
          "adapter did not permute both matrix axes with the correct conjugation");
  require(converted[1].S.real().array().isNaN().all() && !converted[1].rotspec &&
              converted[1].avgt == 1 && converted[1].avgf == 1,
          "empty spectra or omitted metadata defaults were not preserved");
  require(adapted.getResponses().empty(), "adapter calculated impedance from spectra");

  const auto mt = adapter_fixture_header() +
                  ">=MTSECT SECTID=\"test run\" NFREQ=2 EX=084.008 EY=085.008 HX=081.008 HY=082.008\n"
                  ">FREQ //2\n2 1\n>ZROT //2\n15 25\n"
                  ">ZXXR ROT=ZROT //2\n1 1\n>ZXXI ROT=ZROT //2\n2 2\n"
                  ">ZXYR ROT=ZROT //2\n3 9999\n>ZXYI ROT=ZROT //2\n4 4\n"
                  ">ZYXR ROT=ZROT //2\n5 5\n>ZYXI ROT=ZROT //2\n6 6\n"
                  ">ZYYR ROT=ZROT //2\n7 7\n>ZYYI ROT=ZROT //2\n8 8\n"
                  ">ZXX.VAR ROT=ZROT //2\n4 9\n>ZXY.VAR ROT=ZROT //2\n9999 4\n"
                  ">COH MEAS1=82.0080 MEAS2=84.008 //2\n1.00001 0.5\n>END\n";
  write_fixture(fixture, mt);
  source.open_file(fixture.path);
  require(source.read() == 2 && !source.spectral(), "switching to MT data retained stale spectra");
  const auto responses = adapted.getResponses();
  require(responses.size() == 1 && responses[0].f == 2 &&
              responses[0].Z(0, 1) == std::complex<double>(3, 4) && responses[0].zrot == 15,
          "adapter rotated field values or failed to omit missing impedance");
  require(responses[0].Z_err(0, 0) == 2 && std::isnan(responses[0].Z_err(0, 1)) &&
              responses[0].Z_err(1, 0) == 0 &&
              std::isnan(responses[0].T[0].real()) && responses[0].T_err[0] == 0,
          "variance, missing-value or optional-error conversion changed");
  require(responses[0].C[0] == 1 && std::isnan(responses[0].C[1]),
          "coherence ID normalization, overshoot or missing values were not handled");

  auto negative_variance = mt;
  const auto variance = negative_variance.find("\n4 9\n");
  negative_variance.replace(variance, std::string("\n4 9\n").size(), "\n-4 9\n");
  write_fixture(fixture, negative_variance);
  source.open_file(fixture.path);
  source.read();
  require_rejected([&] { adapted.getResponses(); }, "negative variance");

  auto invalid_frequency = mt;
  const auto frequency = invalid_frequency.find(">FREQ //2\n2 1");
  invalid_frequency.replace(frequency, std::string(">FREQ //2\n2 1").size(), ">FREQ //2\n-2 1");
  write_fixture(fixture, invalid_frequency);
  source.open_file(fixture.path);
  source.read();
  require_rejected([&] { adapted.getResponses(); }, "invalid frequency");

  auto missing_rotation = mt;
  const auto rotation = missing_rotation.find(">ZROT //2\n15 25\n");
  missing_rotation.erase(rotation, std::string(">ZROT //2\n15 25\n").size());
  write_fixture(fixture, missing_rotation);
  source.open_file(fixture.path);
  source.read();
  require_rejected([&] { adapted.getResponses(); }, "missing rotation column");

  auto duplicate_id = spectral;
  duplicate_id.replace(duplicate_id.find("084.008 081.008"), std::string("084.008 081.008").size(), "084.008 84.0080");
  write_fixture(fixture, duplicate_id);
  source.open_file(fixture.path);
  require_rejected([&] { source.read(); }, "repeated measurement ID");
  require(source.mt().has_value() && !source.spectral(), "failed parser read replaced prior data");
}
} // namespace

int main() {
  try {
    test_schema();
    test_sample();
    test_options();
    test_file_line_endings();
    test_definition_samples();
    test_definition_editing_and_ids();
    test_invalid_measurement_fields();
    test_coherence_measurement_requirements();
    test_station_adapter_samples();
    test_adapter_boundary();
    std::cout << "EDI tests passed\n";
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
