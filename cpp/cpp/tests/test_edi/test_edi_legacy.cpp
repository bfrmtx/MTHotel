#include "edi.hpp"
#include "mt_response.hpp"
#include "mt_station.hpp"

#include <chrono>
#include <cstdlib>
#include <iostream>

namespace {

void require(const bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}

void require_close(const double actual, const double expected, const char *message) {
  require(std::isfinite(actual) && std::abs(actual - expected) <= 1e-12 * std::max(1.0, std::abs(expected)), message);
}

template <typename Function>
void require_rejected(Function function, const std::string &message) {
  try {
    function();
  } catch (const std::runtime_error &error) {
    require(std::string(error.what()).find(message) != std::string::npos, "unexpected parser error");
    return;
  }
  throw std::runtime_error("invalid EDI input was accepted");
}

class fixture_file {
public:
  fixture_file() {
    dir = std::filesystem::temp_directory_path() /
          ("mthotel_test_edi_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    require(std::filesystem::create_directory(dir), "could not create fixture directory");
    path = dir / "fixture.edi";
  }

  ~fixture_file() {
    std::error_code error;
    std::filesystem::remove(path, error);
    if (error)
      std::cerr << "Could not remove EDI fixture: " << error.message() << '\n';
    std::filesystem::remove(dir, error);
    if (error)
      std::cerr << "Could not remove EDI fixture directory: " << error.message() << '\n';
  }

  void write(const std::string &text) const {
    std::ofstream out(path);
    out << text;
    out.close();
    require(static_cast<bool>(out), "could not write fixture");
  }

  std::filesystem::path dir, path;
};

void test_headers() {
  edi_block_id id;
  require(id.parse(" \t>COH MEAS2 = 1003.0001 ROT=ZROT MEAS1=1000.0001 // 3\r") == 3, "wrong header count");
  require(id.id == "COH" && id.rot == "ZROT" && id.MEAS1 == "1000.0001" && id.MEAS2 == "1003.0001",
          "header attributes were not preserved");
  edi_block_id other = id;
  require(id == other, "identical headers did not compare equal");
  other.MEAS1 = "1001.0001";
  require(!(id == other), "different MEAS1 values compare equal");
  other = id;
  other.MEAS2 = "1002.0001";
  require(!(id == other), "different MEAS2 values compare equal");
  other = id;
  other.rot = "TROT";
  require(!(id == other), "different rotations compare equal");
  require(!(edi_block_id{} == edi_block_id{}), "empty headers compare equal");
  require(id.parse(">FREQ NFREQ=2 ORDER=INC //2") == 2 && id.rot.empty() && id.MEAS1.empty() && id.MEAS2.empty(),
          "header reuse retained stale attributes");
  for (const auto *name : {"ZXX.VAR", "TXR.EXP", "TYI.EXP", "TYVAR.EXP", "ZROT"})
    require(id.parse(std::string(">") + name + " //0") == 0 && id.id == name, "valid identifier rejected");
  for (const auto *line : {">=MTSECT //1", ">END", ">!comment //1", "> //1", ">FREQ", ">FREQ //",
                           ">FREQ //-1", ">FREQ //2junk", ">FREQ //2 extra", ">FREQ //99999999999999999999999999",
                           ">FREQ ROT= //1", ">FREQ ROT=ZROT ROT=TROT //1", ">FREQ BAD //1"})
    require_rejected([&] { id.parse(line); }, "edi_block_id::parse");
}

void test_number_blocks() {
  std::istringstream input(">ZXYR ROT=ZROT //5\r\n 1e-3 -2E+2 +3.5\r\n\r\n 4 1e32\r\n  >TYI.EXP ROT=TROT //1\n-.25\n>END");
  auto first = parse_edi_number_block({}, input);
  require(first.first.id == "ZXYR" && first.first.rot == "ZROT", "wrong first block header");
  require(first.second == std::vector<double>({0.001, -200, 3.5, 4, 1e32}), "wrong numeric values");
  require(input.peek() == '>', "next block marker was consumed");
  auto second = parse_edi_number_block({first.first}, input);
  require(second.first.id == "TYI.EXP" && second.second == std::vector<double>({-0.25}), "wrong second block");
  std::string marker;
  std::getline(input, marker);
  require(marker == ">END", "final marker was consumed");

  for (const auto *text : {">FREQ //2\n1 2", ">FREQ //2\n1 2\n", ">FREQ //2\n1 2>END"}) {
    std::istringstream stream(text);
    require(parse_edi_number_block({}, stream).second == std::vector<double>({1, 2}), "EOF/inline marker lost values");
  }
  std::istringstream empty(">FREQ //0");
  require(parse_edi_number_block({}, empty).second.empty(), "zero-length block was rejected");
  std::istringstream duplicate(">ZXYR ROT=ZROT //0");
  require_rejected([&] { parse_edi_number_block({first.first}, duplicate); }, "duplicate block");
  for (const auto *text : {">FREQ //2\n1\n>END", ">FREQ //1\n1 2\n>END"})
    require_rejected([&] {
      std::istringstream stream(text);
      parse_edi_number_block({}, stream);
    },
                     "declares");
  for (const auto *text : {">FREQ //1\nabc\n", ">FREQ //1\n1junk\n", ">FREQ //1\n1.2.3\n", ">FREQ //1\n1e999\n"})
    require_rejected([&] {
      std::istringstream stream(text);
      parse_edi_number_block({}, stream);
    },
                     "invalid number");
}

void test_head() {
  fixture_file fixture;
  fixture.write(">HEAD\n"
                "  ACQBY=Metronix\n"
                "  ACQDATE=08/20/09 13:22:00\n"
                "  ELEV=1088.31\n"
                "  EMPTY=1E+32\n"
                "  MAXSECT=12\n"
                "\n"
                ">INFO\n");

  std::ifstream input(fixture.path);
  edi_head head;
  head.parse_head(input);
  require(head.ACQBY == "Metronix", "HEAD string value was not parsed");
  require(head.ACQDATE == "08/20/09 13:22:00", "HEAD value with spaces was not preserved");
  require(head.ELEV == 1088.31 && head.empty == 1E+32 && head.MAXSECT == 12, "HEAD numeric values were not parsed");

  std::string next;
  std::getline(input, next);
  require(next == ">INFO", "HEAD parser consumed the following section marker");
}

void test_metadata_sections() {
  fixture_file fixture;
  fixture.write(">HEAD_EXTRA\nACQBY=wrong\n>HEAD\n ACQBY = Metronix\n"
                ">INFO\n>=DEFINEMEAS_EXTRA\n MAXCHAN=1\n>=DEFINEMEAS\n"
                " MAXCHAN = 7\n MAXMEAS=42\n MAXRUN=3\n REFELEV=1088.31\n"
                " REFLAT=39:01:34.308\n REFLONG=29:07:26.232\n REFLOC=location\n REFTYPE=CART\n"
                ">EMEAS ID=1000.0001 CHTYPE=EX\n"
                ">=MTSECT_EXTRA\n NFREQ=99\n>=MTSECT\n"
                " SECTID = 1\n NFREQ = 47\n EX = 1000.0001\n HY=1003.0001\n"
                ">FREQ //1\n1\n");
  std::ifstream input(fixture.path);
  edi_head head;
  edi_definemeas definition;
  edi_mtsect mtsect;
  std::string next;

  input.seekg(0, std::ios::end);
  input.peek();
  definition.parse_definemeas(input);
  require(definition.MAXCHAN == 7 && definition.MAXMEAS == 42 && definition.MAXRUN == 3 &&
              definition.REFELEV == 1088.31 && definition.REFLAT == "39:01:34.308" &&
              definition.REFLONG == "29:07:26.232" && definition.REFLOC == "location" &&
              definition.REFTYPE == "CART",
          "DEFINEMEAS metadata was not parsed");
  std::getline(input, next);
  require(next.starts_with(">EMEAS") && definition.MEAS.empty(), "DEFINEMEAS consumed a measurement marker");

  input.seekg(0, std::ios::end);
  input.peek();
  mtsect.parse_mtsect(input);
  require(mtsect.SECTID == "1" && mtsect.NFREQ == 47 && mtsect.MEAS.size() == 2 &&
              mtsect.MEAS[0].get_chtype() == "EX" && mtsect.MEAS[0].get_string_id() == "1000.0001" &&
              mtsect.MEAS[1].get_chtype() == "HY" && mtsect.MEAS[1].get_string_id() == "1003.0001",
          "MTSECT metadata was not parsed");
  std::getline(input, next);
  require(next == ">FREQ //1", "MTSECT consumed the first numeric block marker");
  mtsect.parse_mtsect(input);
  require(mtsect.MEAS.size() == 2, "repeated MTSECT parsing appended measurements");

  input.seekg(0, std::ios::end);
  input.peek();
  head.parse_head(input);
  require(head.ACQBY == "Metronix", "HEAD search did not rewind or matched the wrong marker");

  input.close();
  fixture.write(">=MTSECT\nNFREQ=2");
  input.open(fixture.path);
  mtsect.parse_mtsect(input);
  require(mtsect.NFREQ == 2 && mtsect.MEAS.empty(), "MTSECT did not handle EOF");
  require_rejected([&] { head.parse_head(input); }, "block not found");
  require_rejected([&] { definition.parse_definemeas(input); }, "block not found");
  input.close();
  fixture.write(">=DEFINEMEAS\nMAXCHAN=4\n>END");
  input.open(fixture.path);
  require_rejected([&] { mtsect.parse_mtsect(input); }, "block not found");
  definition.parse_definemeas(input);
  std::getline(input, next);
  require(definition.MAXCHAN == 4 && next == ">END", "final marker without newline was not preserved");
  input.close();
  require_rejected([&] { head.parse_head(input); }, "cannot rewind");
  require_rejected([&] { definition.parse_definemeas(input); }, "cannot rewind");
  require_rejected([&] { mtsect.parse_mtsect(input); }, "cannot rewind");
}

void test_sections() {
  fixture_file fixture;
  for (const auto &ending : {std::string(">END"), std::string(">=SPECTRASECT")}) {
    fixture.write(">HEAD\n>FREQ //1\n99\n>=MTSECT\nNFREQ=2\n\n>! comment\n"
                  ">FREQ //2\n1 2\n>! between blocks\n>ZROT //2\n0 0\n" +
                  ending + "\n>FREQ //1\n123\n");
    edi_file edi(fixture.path);
    edi.file.seekg(0, std::ios::end);
    edi.file.peek();
    require(edi.parse_edi_number_blocks() == 2, "did not rewind/stop at section boundary");
    require(edi.blocks.front().second == std::vector<double>({1, 2}), "read numbers outside MTSECT");
    std::string next;
    std::getline(edi.file, next);
    require(next == ending, "section terminator was consumed");
    require(edi.parse_edi_number_blocks() == 2 && edi.blocks.size() == 2, "repeated parsing appended blocks");
  }
  for (const auto *ending : {"", "\n"}) {
    fixture.write(std::string(">=MTSECT\n>FREQ //2\n1 2") + ending);
    edi_file edi(fixture.path);
    require(edi.parse_edi_number_blocks() == 1, "EOF did not terminate MTSECT");
  }
  fixture.write(">=MTSECT");
  edi_file empty(fixture.path);
  require(empty.parse_edi_number_blocks() == 0, "empty MTSECT was rejected");
  empty.file.close();
  fixture.write(">=MTSECT\n>FREQ //1\n1\n>FREQ //1\n2\n>END");
  edi_file duplicate(fixture.path);
  duplicate.blocks.push_back({edi_block_id{}, {42}});
  require_rejected([&] { duplicate.parse_edi_number_blocks(); }, "duplicate block");
  require(duplicate.blocks.size() == 1 && duplicate.blocks.front().second == std::vector<double>({42}),
          "failed parsing replaced previous results");
  duplicate.file.close();
  fixture.write(">=SPECTRASECT\n>FREQ //1\n1\n>END");
  edi_file missing_section(fixture.path);
  require_rejected([&] { missing_section.parse_edi_number_blocks(); }, "missing >=MTSECT");
  require_rejected([] {
    edi_file unopened;
    unopened.parse_edi_number_blocks();
  },
                   "not open");
  require_rejected([&] { edi_file missing_file(fixture.dir / "missing.edi"); }, "cannot open");
}

void test_read() {
  fixture_file fixture;
  const std::string prefix =
      ">HEAD\nACQBY=original\n>=DEFINEMEAS\nMAXCHAN=7\n"
      ">EMEAS ID = 1000.0001 CHTYPE=EX X= -3\n"
      " ACQCHAN=\"channel with spaces\" X2=3 Y2=2\n"
      ">HMEAS ID=1001.0001 CHTYPE=HY Y=4\n"
      ">=MTSECT\nSECTID=survey.run\nNFREQ=2\nEX=1000.0001\nHY=1001.0001\n";
  fixture.write(prefix + ">FREQ //2\n1 2\n>ZXYR //2\n3 4\n>END\n");
  edi_file edi(fixture.path);
  edi.file.seekg(0, std::ios::end);
  edi.file.peek();
  require(edi.read() == 2, "read returned the wrong frequency count");
  require(edi.head.ACQBY == "original" && edi.definemeas.MAXCHAN == 7 &&
              edi.mtsect.SECTID == "survey.run" && edi.mtsect.NFREQ == 2 && edi.mtsect.MEAS.size() == 2,
          "read did not populate metadata");
  require(edi.definemeas.MEAS.size() == 2 &&
              edi.definemeas.MEAS[0].get_string_id() == "1000.0001" &&
              edi.definemeas.MEAS[0].get_chtype() == "EX" &&
              edi.definemeas.MEAS[0].X == -3 && edi.definemeas.MEAS[0].X2 == 3 &&
              edi.definemeas.MEAS[0].Y2 == 2 && edi.definemeas.MEAS[1].Y == 4,
          "read did not populate measurement definitions");
  require(edi.blocks.size() == 2 && edi.blocks[0].second == std::vector<double>({1, 2}) &&
              edi.blocks[1].second == std::vector<double>({3, 4}),
          "read did not populate numeric blocks");
  require(edi.read() == 2 && edi.definemeas.MEAS.size() == 2 && edi.blocks.size() == 2,
          "repeated read did not replace previous data");

  edi.file.close();
  auto changed_prefix = prefix;
  changed_prefix.replace(changed_prefix.find("original"), std::string("original").size(), "changed");
  fixture.write(changed_prefix + ">FREQ //1\n1\n>END\n");
  edi.file.open(fixture.path);
  require_rejected([&] { edi.read(); }, "FREQ count does not match NFREQ");
  require(edi.head.ACQBY == "original" && edi.definemeas.MEAS.size() == 2 &&
              edi.mtsect.NFREQ == 2 && edi.blocks.size() == 2 && edi.blocks[0].second.size() == 2,
          "failed read replaced previous data");
  edi.file.close();
  fixture.write(prefix + ">ZXYR //2\n1 2\n>END\n");
  edi.file.open(fixture.path);
  require_rejected([&] { edi.read(); }, "first numeric block is not FREQ");
  edi.file.close();
  const std::string spectral_section =
      ">=SPECTRASECT\nSECTID=\"spectral section\"\nNCHAN=2 NFREQ=2\n// 2\n1000.0001\n1001.0001\n"
      ">SPECTRA FREQ=4 BW=1 AVGT=2.5 AVGF=3 ROTSPEC=-024 //4\n11 2 3 22\n"
      ">SPECTRA FREQ=2 BW=.5 ROTSPEC=\"\" // 4\n33 -5 7 44\n";
  for (const auto &text : {prefix + ">FREQ //2\n1 2\n" + spectral_section + ">END",
                           prefix.substr(0, prefix.find(">=MTSECT")) + spectral_section +
                               prefix.substr(prefix.find(">=MTSECT")) + ">FREQ //2\n1 2\n>END"}) {
    fixture.write(text);
    edi.file.open(fixture.path);
    require(edi.read() == 2 && edi.blocks.size() == 1 && edi.blocks[0].second == std::vector<double>({1, 2}) &&
                edi.spectrasect.spectra.size() == 2 && edi.size() == 2,
            "combined MTSECT/SPECTRASECT read failed");
    const auto &spectral = edi.spectrasect;
    require(spectral.SECTID == "spectral section" && spectral.NCHAN == 2 && spectral.NFREQ == 2 &&
                spectral.MEAS[0].CHTYPE == "HY" && spectral.MEAS[1].CHTYPE == "EX",
            "spectral metadata or channel ordering was lost");
    const auto &first = spectral.spectra[0];
    require(first.f == 4 && first.bw == 1 && first.avgt == 2.5 && first.avgf == 3 && first.rotspec == -24 &&
                first.S(0, 0) == std::complex<double>(22, 0) && first.S(0, 1) == std::complex<double>(3, -2) &&
                first.S(1, 0) == std::complex<double>(3, 2) && first.S(1, 1) == std::complex<double>(11, 0),
            "SEG packing, conjugation or spectral parameters were read incorrectly");
    const auto &second = spectral.spectra[1];
    require(second.f == 2 && second.bw == .5 && second.avgt == 1 && second.avgf == 1 && !second.rotspec &&
                second.S(0, 1) == std::complex<double>(7, 5),
            "repeated spectra lost their values or inherited previous optional parameters");
    require(edi.read() == 2 && edi.spectrasect.spectra.size() == 2, "repeated read appended spectra");
    edi.file.close();
  }
  for (const auto &suffix : {std::string(">=SPECTRASECT"),
                             std::string(">=SPECTRASECT\n>SPECTRA FREQ=1 //999\ninvalid values\n>END\n")}) {
    fixture.write(prefix + ">FREQ //2\n1 2\n" + suffix);
    edi.file.open(fixture.path);
    require_rejected([&] { edi.read(); }, "measurement ID count");
    require(edi.spectrasect.spectra.size() == 2 && edi.spectrasect.spectra[0].f == 4 &&
                edi.blocks[0].second == std::vector<double>({1, 2}) && edi.head.ACQBY == "original",
            "failed spectral read replaced previous data");
    edi.file.close();
  }
  for (const auto *section : {">=MTSECT", ">=SPECTRASECT", ">=SPECTRASECT_EXTRA"}) {
    fixture.write(prefix + ">FREQ //2\n1 2\n>=SPECTRASECT\n>SPECTRA //0\n" + section + "\n");
    edi.file.open(fixture.path);
    require_rejected([&] { edi.read(); }, "additional EDI sections");
    edi.file.close();
  }
  fixture.write(prefix.substr(0, prefix.find(">=MTSECT")) + spectral_section + ">END");
  edi.file.open(fixture.path);
  require(edi.read() == 2 && edi.size() == 2 && edi.blocks.empty() && edi.mtsect.NFREQ == 0 &&
              edi.spectrasect.spectra.size() == 2 && edi.getResponses().empty(),
          "spectra-only read failed or retained stale MTSECT data");
  edi.file.close();
  fixture.write(prefix + ">FREQ //2\n1 2\n>END");
  edi.file.open(fixture.path);
  require(edi.read() == 2 && edi.spectrasect.spectra.empty() && edi.spectrasect.MEAS.empty(),
          "MTSECT-only read retained stale spectra");
  edi.file.close();
  fixture.write(">HEAD\n>=DEFINEMEAS\n>END");
  edi.file.open(fixture.path);
  require_rejected([&] { edi.read(); }, "missing >=MTSECT or >=SPECTRASECT");
  edi.file.close();
  fixture.write(">HEAD\n>=DEFINEMEAS\n>EMEAS ID=1000.0001 X=1\n>=MTSECT\n");
  edi.file.open(fixture.path);
  require_rejected([&] { edi.read(); }, "invalid measurement");
  edi.file.close();
  fixture.write(">HEAD\n>=DEFINEMEAS\n>=MTSECT\nNFREQ=1\nHX=invalid\n>FREQ //1\n1\n>END\n");
  edi.file.open(fixture.path);
  require_rejected([&] { edi.read(); }, "invalid measurement ID");
  edi.file.close();
  fixture.write(">HEAD\n>=DEFINEMEAS\n>! comment\nREFLAT=1:2:3\n"
                "  >HMEAS ID=1.001 CHTYPE=HX\n>=MTSECT\nNFREQ=1\n>FREQ //1\n1\n");
  edi.file.open(fixture.path);
  require(edi.read() == 1 && edi.definemeas.REFLAT == "1:2:3" && edi.definemeas.MEAS.size() == 1,
          "comments or indented markers interrupted DEFINEMEAS metadata");
  edi.file.close();
  require_rejected([&] { edi.read(); }, "file is not open");
}

void test_spectral_channels() {
  fixture_file fixture;
  const std::array<std::string, 8> expected = {"HX", "HY", "HZ", "EX", "EY", "RHx", "RHy", "RHz"};
  const std::array<std::size_t, 8> source_order = {4, 6, 0, 7, 3, 2, 5, 1};
  for (const auto *remote_prefix : {"", "R", "RR"}) {
    std::ostringstream text;
    text << ">HEAD\n>=DEFINEMEAS\n>! measurement definitions\n";
    for (std::size_t i = 0; i < expected.size(); ++i) {
      auto type = expected[i];
      if (i >= 5)
        type = std::string(remote_prefix) + "H" + static_cast<char>('X' + i - 5);
      text << (i == 3 || i == 4 ? ">EMEAS" : ">HMEAS")
           << " ID=" << 1000 + i << ".001 CHTYPE=" << type << '\n';
    }
    text << ">=SPECTRASECT NCHAN=8 NFREQ=1 SECTID=\"permuted channels\"\n//8\n";
    for (const auto i : source_order)
      text << 1000 + i << ".001 ";
    text << "\n>SPECTRA FREQ=10 BW=2 AVGT=2.5 //64\n";
    for (std::size_t row = 0; row < source_order.size(); ++row) {
      for (std::size_t col = 0; col < source_order.size(); ++col) {
        const auto i = source_order[row], j = source_order[col];
        if (row == col)
          text << 100 + i;
        else if (row < col)
          text << static_cast<int>(j) - static_cast<int>(i);
        else
          text << 10 * (std::min(i, j) + 1) + std::max(i, j) + 1;
        text << ' ';
      }
      text << '\n';
    }
    text << "  >END";
    fixture.write(text.str());
    edi_file edi(fixture.path);
    require(edi.read() == 1 && edi.spectrasect.NCHAN == 8, "eight-channel spectral section failed");
    for (std::size_t row = 0; row < expected.size(); ++row) {
      require(edi.definemeas.MEAS[row].CHTYPE == expected[row] &&
                  edi.spectrasect.MEAS[row].CHTYPE == expected[row] &&
                  edi.spectrasect.MEAS[row].ID.first == 1000 + row,
              "implicit or explicit remote channel normalization or ID permutation failed");
      for (std::size_t col = 0; col < expected.size(); ++col) {
        const auto real = row == col ? 100 + row : 10 * (std::min(row, col) + 1) + std::max(row, col) + 1;
        const std::complex<double> value(static_cast<double>(real), static_cast<int>(col) - static_cast<int>(row));
        require(edi.spectrasect.spectra[0].S(static_cast<ei>(row), static_cast<ei>(col)) == value,
                "matrix permutation changed a cross-spectrum sign or channel identity");
      }
    }
    std::string next;
    std::getline(edi.file, next);
    require(edi_detail::trim(next) == ">END", "spectral parser consumed the following section");
    require(edi.read() == 1 && edi.definemeas.MEAS.size() == 8 && edi.spectrasect.spectra.size() == 1,
            "repeated spectral parsing appended data");
  }
}

void test_spectral_validation() {
  fixture_file fixture;
  const std::string definition =
      ">HEAD\nEMPTY=9999\n>=DEFINEMEAS\n"
      ">HMEAS ID=1.001 CHTYPE=HX\n>HMEAS ID=2.001 CHTYPE=HY\n";
  const std::string section = ">=SPECTRASECT\nNCHAN=2 NFREQ=1\n//2\n1.001 2.001\n";
  const std::string block = ">SPECTRA FREQ=10 BW=2 //4\n1 2 3 4\n";
  fixture.write(definition + section + block + ">END");
  edi_file edi(fixture.path);
  require(edi.read() == 1, "valid spectral fixture failed");

  const std::vector<std::pair<std::string, std::string>> invalid_sections = {
      {"", "measurement ID count"},
      {"NCHAN=0 NFREQ=1\n//0\n", "must be positive"},
      {"NCHAN=2 NFREQ=1\n//3\n1.001 2.001\n", "count does not match NCHAN"},
      {"NCHAN=2 NFREQ=1\n//2\n1.001\n", "number of measurement IDs"},
      {"NCHAN=2 NFREQ=1\n//2\n1.001 2.001 3.001\n", "unknown measurement ID"},
      {"NCHAN=2 NFREQ=1\n//2\n1.001 3.001\n", "unknown measurement ID"},
      {"NCHAN=2 NFREQ=1\n//2\n1.001 1.001\n", "duplicate measurement ID"},
      {"NCHAN=2 NFREQ=2\n//2\n1.001 2.001\n", "spectra count does not match NFREQ"}};
  for (const auto &[metadata, error] : invalid_sections) {
    edi.file.close();
    fixture.write(definition + ">=SPECTRASECT\n" + metadata + block + ">END");
    edi.file.open(fixture.path);
    require_rejected([&] { edi.read(); }, error);
    require(edi.spectrasect.spectra.size() == 1 && edi.spectrasect.spectra[0].f == 10 &&
                edi.spectrasect.spectra[0].S(0, 1) == std::complex<double>(3, 2),
            "failed spectral parsing replaced previous results");
  }
  const std::vector<std::pair<std::string, std::string>> invalid_blocks = {
      {">SPECTRA FREQ=10 BW=2 //3\n1 2 3\n", "matrix count"},
      {">SPECTRA FREQ=10 BW=2 //4\n1 2 3\n", "declares"},
      {">SPECTRA FREQ=10 BW=2 //4\n1 invalid 3 4\n", "invalid number"},
      {">SPECTRA BW=2 //4\n1 2 3 4\n", "FREQ and BW are required"},
      {">SPECTRA FREQ=10 //4\n1 2 3 4\n", "FREQ and BW are required"},
      {">SPECTRA FREQ=0 BW=2 //4\n1 2 3 4\n", "invalid FREQ"},
      {">SPECTRA FREQ=10 BW=-1 //4\n1 2 3 4\n", "invalid BW"},
      {">SPECTRA FREQ=10 BW=2 AVGT=0 //4\n1 2 3 4\n", "invalid AVGT"},
      {">SPECTRA FREQ=10 BW=2 AVGF=bad //4\n1 2 3 4\n", "invalid AVGF"},
      {">SPECTRA FREQ=10 BW=2 ROTSPEC=bad //4\n1 2 3 4\n", "invalid ROTSPEC"},
      {">SPECTRA FREQ=10 BW=2 ROTSPEC=9999 //4\n1 2 3 4\n", "invalid ROTSPEC"},
      {">SPECTRA FREQ=10 BW=2 NCHAN=3 //4\n1 2 3 4\n", "block NCHAN"},
      {">SPECTRA FREQ=10 BW=2 SEGNUM=1 //4\n1 2 3 4\n", "partial spectra"},
      {">SPECTRA FREQ=10 FREQ=20 BW=2 //4\n1 2 3 4\n", "repeated attribute"},
      {">FREQ //1\n10\n", "expected >SPECTRA"},
      {block + block, "duplicate frequency"}};
  for (const auto &[data, error] : invalid_blocks) {
    edi.file.close();
    fixture.write(definition + section + data + ">END");
    edi.file.open(fixture.path);
    require_rejected([&] { edi.read(); }, error);
  }
  for (const auto &data : {std::string("9999 2 3 4"), std::string("1 1e32 3 4"),
                           std::string("1 2 -1e32 4"), std::string("1 2 3 9999")}) {
    edi.file.close();
    fixture.write(definition + section + ">SPECTRA FREQ=10 BW=2 //4\n" + data);
    edi.file.open(fixture.path);
    require(edi.read() == 1 && edi.spectrasect.spectra[0].S.rows() == 2, "missing spectral values were rejected");
    const auto &s = edi.spectrasect.spectra[0].S;
    if (data.starts_with("9999"))
      require(std::isnan(s(0, 0).real()) && s(0, 0).imag() == 0, "missing auto-power was not marked");
    else if (data.ends_with("9999"))
      require(std::isnan(s(1, 1).real()) && s(1, 1).imag() == 0, "missing auto-power was not marked");
    else
      require(std::isnan(s(0, 1).real()) && std::isnan(s(0, 1).imag()) &&
                  std::isnan(s(1, 0).real()) && std::isnan(s(1, 0).imag()),
              "missing cross-power was not propagated to its conjugate");
  }
  edi.file.close();
  fixture.write(definition + section + ">SPECTRA FREQ=10 BW=2 //0");
  edi.file.open(fixture.path);
  require(edi.read() == 1 && edi.spectrasect.spectra[0].S.real().array().isNaN().all(),
          "empty spectral data set was not preserved as missing");
  edi.file.close();
  fixture.write(definition + ">HMEAS ID=3.001 CHTYPE=HX\n>HMEAS ID=4.001 CHTYPE=RRHx\n" + section + block);
  edi.file.open(fixture.path);
  require_rejected([&] { edi.read(); }, "ambiguous remote channel");
  edi.file.close();
  fixture.write(definition + ">HMEAS ID=1.001 CHTYPE=HZ\n" + section + block);
  edi.file.open(fixture.path);
  require_rejected([&] { edi.read(); }, "duplicate measurement ID");
}

void test_responses() {
  edi_file edi;
  require(edi.getResponses().empty(), "unread EDI produced responses");
  const auto add_block = [&](const std::string &name, std::vector<double> values, const std::string &rotation = "") {
    edi_block_id id;
    id.parse(">" + name + (rotation.empty() ? "" : " ROT=" + rotation) + " //" + std::to_string(values.size()));
    edi.blocks.emplace_back(std::move(id), std::move(values));
  };
  add_block("FREQ", {8, 2, 0.5});
  add_block("ZROT", {15, 30, 45});
  add_block("TROT", {90, 180, 270});
  for (const auto *name : {"ZYYR", "ZYXR", "ZXYR", "ZXXR"})
    add_block(name, {1, 2, 3}, "ZROT");
  for (const auto *name : {"ZYYI", "ZYXI", "ZXYI", "ZXXI"})
    add_block(name, {-4, -5, -6}, "ZROT");
  add_block("ZXY.VAR", {4, 9, 16}, "ZROT");

  auto responses = edi.getResponses();
  require(responses.size() == 3 && responses[0].f == 8 && responses[2].f == 0.5,
          "response extraction reordered frequencies");
  require(responses[1].Z(0, 1) == std::complex<double>(2, -5) &&
              responses[1].zrot == 30 && responses[1].trot == 180 && responses[1].Z_err(0, 1) == 3,
          "response values, rotations or standard deviations are incorrect");
  for (const auto &response : responses)
    require(std::isnan(response.T(0).real()) && std::isnan(response.T(0).imag()) &&
                std::isnan(response.T(1).real()) && response.T_err(0) == 0.0 &&
                response.T_err(1) == 0.0 && response.Z_err(0, 0) == 0.0 &&
                response.Z_err(1, 0) == 0.0 && response.Z_err(1, 1) == 0.0,
            "absent variance blocks did not produce zero errors or changed missing tipper");

  add_block("TXR.EXP", {7, 8, 9}, "TROT");
  add_block("TXI.EXP", {-1, -2, -3}, "TROT");
  add_block("TXVAR.EXP", {1, 4, 9}, "TROT");
  responses = edi.getResponses();
  require(responses[1].T(0) == std::complex<double>(8, -2) && responses[1].T_err(0) == 2 &&
              std::isnan(responses[1].T(1).real()) && responses[1].T_err(1) == 0.0,
          "partial tipper was lost or fabricated");

  const auto values_for = [&](const std::string &name) -> std::vector<double> & {
    const auto block = std::find_if(edi.blocks.begin(), edi.blocks.end(), [&](const auto &entry) { return entry.first.id == name; });
    require(block != edi.blocks.end(), "test response block was not found");
    return block->second;
  };
  edi.head.empty = 9999;
  values_for("ZXXR")[1] = edi.head.empty;
  values_for("ZYYI")[2] = -treat_as_out_of_range;
  responses = edi.getResponses();
  require(responses.size() == 1 && responses[0].f == 8 &&
              responses[0].zrot == 15 && responses[0].trot == 90 &&
              responses[0].T(0) == std::complex<double>(7, -1),
          "missing impedance did not skip its frequency or misaligned other data");
  values_for("ZXXR")[0] = std::numeric_limits<double>::quiet_NaN();
  require(edi.getResponses().empty(), "entirely missing impedance produced responses");
  values_for("ZXXR") = {1, 2, 3};
  values_for("ZYYI") = {-4, -5, -6};
  values_for("TXI.EXP")[0] = edi.head.empty;
  values_for("ZXY.VAR")[0] = edi.head.empty;
  responses = edi.getResponses();
  require(responses.size() == 3 && std::isnan(responses[0].T(0).real()) &&
              std::isnan(responses[0].T(0).imag()) && std::isnan(responses[0].Z_err(0, 1)),
          "missing optional data removed a frequency or became a numeric value");

  values_for("ZXY.VAR")[0] = -1;
  require_rejected([&] { edi.getResponses(); }, "negative variance");
  values_for("ZXY.VAR")[0] = 4;
  values_for("ZXXI").pop_back();
  require_rejected([&] { edi.getResponses(); }, "count does not match FREQ");
  values_for("ZXXI").push_back(-6);
  for (const auto value : {0.0, -1.0, edi.head.empty, treat_as_out_of_range,
                           std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity()}) {
    values_for("FREQ")[0] = value;
    require_rejected([&] { edi.getResponses(); }, "invalid frequency");
  }
  values_for("FREQ")[0] = 8;
  add_block("ZXXR", {1, 2, 3});
  require_rejected([&] { edi.getResponses(); }, "ambiguous block");
  edi.blocks.pop_back();
  edi.blocks[3].first.rot = "OTHER";
  require_rejected([&] { edi.getResponses(); }, "unsupported rotation reference");
  edi.blocks[3].first.rot = "ZROT";
  edi.blocks.erase(edi.blocks.begin() + 1);
  require_rejected([&] { edi.getResponses(); }, "missing rotation block");
  for (auto &block : edi.blocks)
    block.first.rot.clear();
  std::erase_if(edi.blocks, [](const auto &block) { return block.first.id == "TROT"; });
  responses = edi.getResponses();
  require(responses.size() == 3 && responses[1].zrot == 0 && responses[1].trot == 0,
          "absent rotations were not zero degrees");
  for (const auto *definition : {"HY=1003.0001", "EX=1000.0001", "HX=1002.0001", "EY=1001.0001"}) {
    edi_measid measurement;
    require(measurement.parse_mtsect(definition), "test coherence measurement was invalid");
    edi.mtsect.MEAS.push_back(measurement);
  }
  add_block("COH", {0.8, 1.002, edi.head.empty});
  edi.blocks.back().first.MEAS1 = "1003.0001";
  edi.blocks.back().first.MEAS2 = "1000.0001";
  add_block("COH", {0.7, 0.6, 0.5});
  edi.blocks.back().first.MEAS1 = "1001.0001";
  edi.blocks.back().first.MEAS2 = "1002.0001";
  responses = edi.getResponses();
  require(responses.size() == 3 && responses[0].C(0) == 0.8 && responses[1].C(0) == 1.0 &&
              std::isnan(responses[2].C(0)) && responses[2].C(1) == 0.5,
          "coherence measurement pairs, missing values or upper bound were not handled");
  values_for("COH")[0] = -0.1;
  require_rejected([&] { edi.getResponses(); }, "negative coherence");
  values_for("COH")[0] = 0.8;
  values_for("COH").pop_back();
  require_rejected([&] { edi.getResponses(); }, "COH count does not match FREQ");
  values_for("COH").push_back(edi.head.empty);
  edi.blocks.push_back(edi.blocks.back());
  require_rejected([&] { edi.getResponses(); }, "ambiguous coherence");
  edi.blocks.pop_back();
  edi.blocks.pop_back();
  responses = edi.getResponses();
  require(responses[0].C(0) == 0.8 && std::isnan(responses[0].C(1)),
          "missing coherence was fabricated or removed another measurement pair");
  std::erase_if(edi.blocks, [](const auto &block) { return block.first.id == "ZXXI"; });
  require(edi.getResponses().empty(), "missing imaginary impedance block produced responses");
}

void test_plot_data() {
  MTResponse_struct source;
  source.Z << std::complex<double>(3, 1), std::complex<double>(3, 4),
      std::complex<double>(-1, -4), std::complex<double>(1, 1);
  source.Z_err << std::sqrt(0.1), 0.5, std::sqrt(0.17), std::sqrt(0.02);
  source.T << std::complex<double>(0.3, 0.4), std::complex<double>(-0.6, 0.8);
  source.T_err << 0.05, 0.1;
  source.C << 0.9, 0.8;
  source.f = 2;
  MTResponse response(source);
  const auto missing = std::numeric_limits<double>::quiet_NaN();
  struct expected_point {
    MTCurve curve;
    double value, error;
  };
  const expected_point cases[] = {
      {MTCurve::rhoa_xx, 1.0, 0.2},
      {MTCurve::rhoa_xy, 2.5, 0.5},
      {MTCurve::rhoa_yx, 1.7, 0.34},
      {MTCurve::rhoa_yy, 0.2, 0.04},
      {MTCurve::phi_xx, 18.43494882292201, 5.729577951308232},
      {MTCurve::phi_xy, 53.13010235415598, 5.729577951308232},
      {MTCurve::phi_yx, 75.96375653207352, 5.729577951308232},
      {MTCurve::phi_yy, 45.0, 5.729577951308232},
      {MTCurve::tx_ampl, 0.5, 0.05},
      {MTCurve::tx_phase, 53.13010235415598, 5.729577951308232},
      {MTCurve::ty_ampl, 1.0, 0.1},
      {MTCurve::ty_phase, 126.86989764584402, 5.729577951308232},
      {MTCurve::coherence_exhy, 0.9, 0.0},
      {MTCurve::coherence_eyhx, 0.8, 0.0},
      {MTCurve::skew, 0.5, missing},
      {MTCurve::skew_strike, 22.5, missing},
      {MTCurve::anisotropy, std::sqrt(25.0 / 17.0), missing}};
  for (const auto &expected : cases) {
    const auto point = response.plot_point(expected.curve);
    require(point.f == 2, "plot point changed its frequency");
    require_close(point.value, expected.value, "plot curve value is incorrect");
    if (std::isnan(expected.error))
      require(std::isnan(point.error), "diagnostic curve fabricated an error estimate");
    else
      require_close(point.error, expected.error, "plot error propagation is incorrect");
  }
  require(response.rotate(0).C.isApprox(source.C), "identity rotation lost coherence");
  require(std::isnan(response.rotate(M_PI / 2).C(0)), "rotation fabricated rotated coherence");

  MTStation station;
  const auto empty = station.plot_data(MTCurve::rhoa_xy);
  require(empty.f.empty() && empty.value.empty() && empty.error.empty(), "empty station produced plotting data");
  station.addResponse(response);
  response.setFrequency(0.5);
  station.addResponse(response);
  const auto [f, rhoa, drhoa] = station.plot_data(MTCurve::rhoa_xy);
  require(f == std::vector<double>({2, 0.5}) && rhoa.size() == 2 && drhoa.size() == 2,
          "plot vectors were reordered or misaligned");
  require_close(rhoa[0], 2.5, "first station resistivity is incorrect");
  require_close(rhoa[1], 10.0, "station resistivity ignored frequency");
  require_close(drhoa[1], 2.0, "station error ignored frequency");
  station.getResponse(1)->T(0) = {missing, missing};
  response.setFrequency(8);
  station.addResponse(response);
  const auto tipper = station.plot_data(MTCurve::tx_ampl);
  require(tipper.f == std::vector<double>({2, 8}) && tipper.value == std::vector<double>({0.5, 0.5}) &&
              tipper.error == std::vector<double>({0.05, 0.05}),
          "missing tipper did not omit exactly its aligned frequency/value/error tuple");
  for (const auto curve : {MTCurve::ty_ampl, MTCurve::rhoa_xy}) {
    const auto independent = station.plot_data(curve);
    require(independent.f == std::vector<double>({2, 0.5, 8}) &&
                independent.value.size() == 3 && independent.error.size() == 3,
            "missing data in one curve removed a frequency from another curve");
  }
  for (const auto curve : {MTCurve::skew, MTCurve::skew_strike, MTCurve::anisotropy}) {
    const auto diagnostic = station.plot_data(curve);
    require(diagnostic.f.size() == 3 && diagnostic.error == std::vector<double>({0, 0, 0}),
            "unavailable diagnostic errors were not replaced with zero");
  }
  station.getResponse(0)->T(0) = {missing, missing};
  station.getResponse(2)->T(0) = {missing, missing};
  const auto absent = station.plot_data(MTCurve::tx_ampl);
  require(absent.f.empty() && absent.value.empty() && absent.error.empty(),
          "entirely missing curve produced plotting tuples");

  response.Z_err(0, 1) = 0;
  require(response.plot_point(MTCurve::rhoa_xy).error == 0 &&
              response.plot_point(MTCurve::phi_xy).error == 0,
          "zero input variance did not produce zero plotting error");
  response.Z_err(0, 1) = missing;
  const auto missing_error = response.plot_point(MTCurve::rhoa_xy);
  require(std::isfinite(missing_error.value) && std::isnan(missing_error.error),
          "missing uncertainty changed a valid plot value");
  for (const auto error : {missing, std::numeric_limits<double>::infinity(), -0.1}) {
    response.Z_err(0, 1) = error;
    response.T_err(0) = error;
    MTStation invalid_errors;
    invalid_errors.addResponse(response);
    for (const auto curve : {MTCurve::rhoa_xy, MTCurve::phi_xy, MTCurve::tx_ampl, MTCurve::tx_phase}) {
      const auto plot = invalid_errors.plot_data(curve);
      require(plot.f == std::vector<double>({8}) && plot.value.size() == 1 &&
                  std::isfinite(plot.value[0]) && plot.error == std::vector<double>({0}),
              "invalid error removed a valid point or was not replaced with zero");
    }
  }
  response.Z_err(0, 1) = 0.5;
  response.T_err(0) = 0.05;
  response.Z.setZero();
  response.T.setZero();
  const auto zero_rho = response.plot_point(MTCurve::rhoa_xy);
  require(zero_rho.value == 0 && zero_rho.error == 0, "zero impedance produced invalid resistivity");
  for (const auto curve : {MTCurve::phi_xy, MTCurve::tx_phase, MTCurve::skew, MTCurve::skew_strike, MTCurve::anisotropy}) {
    const auto point = response.plot_point(curve);
    require(std::isnan(point.value) && std::isnan(point.error), "undefined plot quantity was not NaN");
  }
  const auto zero_amplitude = response.plot_point(MTCurve::tx_ampl);
  require(zero_amplitude.value == 0 && std::isnan(zero_amplitude.error),
          "zero tipper amplitude fabricated a linearized uncertainty");
  require_rejected([&] { response.plot_point(static_cast<MTCurve>(-1)); }, "unknown curve");
  for (const auto invalid : {0.0, -1.0, missing, std::numeric_limits<double>::infinity()}) {
    response.f = invalid;
    require_rejected([&] { response.plot_point(MTCurve::rhoa_xy); }, "invalid frequency");
  }
  MTStation null_response;
  null_response.addResponse(std::shared_ptr<MTResponse>{});
  require_rejected([&] { null_response.plot_data(MTCurve::rhoa_xy); }, "null response at index 0");
}

void test_print_edi_blocks() {
  MTStation empty;
  std::ostringstream output;
  empty.print_edi_blocks(output);
  require(output.str().empty(), "empty station printed data blocks");

  MTImpedance z;
  z << std::complex<double>(1.2345678901234567, -2), std::complex<double>(3, -4),
      std::complex<double>(5, -6), std::complex<double>(7, -8);
  MTResponse response(z, 8);
  response.set_Z_Error(2, 3, 4, 5);
  response.add_Z_rotation(15);
  require_rejected([&] { response.get_component("ZXX"); }, "unknown EDI component");

  MTStation station;
  for (const auto frequency : {8.0, 4.0, 2.0, 1.0, 0.5, 0.25}) {
    response.setFrequency(frequency);
    station.addResponse(response);
  }
  output << std::fixed << std::setprecision(2);
  const auto flags = output.flags();
  station.print_edi_blocks(output);
  require(output.flags() == flags && output.precision() == 2, "debug printing changed output formatting");

  std::istringstream lines(output.str());
  std::string line, token;
  std::getline(lines, line);
  require(line == ">FREQ //6", "debug output did not begin with the FREQ block");
  for (const auto expected_count : {5, 1}) {
    std::getline(lines, line);
    std::istringstream values(line);
    int count = 0;
    while (values >> token)
      ++count;
    require(count == expected_count, "debug output did not wrap at five values per line");
  }

  std::istringstream numbers(output.str());
  std::vector<edi_block_id> ids;
  for (size_t block = 0; block < 15; ++block) {
    auto parsed = parse_edi_number_block(ids, numbers);
    ids.push_back(parsed.first);
    if (block == 0)
      require(parsed.second == std::vector<double>({8, 4, 2, 1, 0.5, 0.25}), "debug output changed frequency order");
    if (parsed.first.id == "ZXXR")
      require(parsed.second.front() == z(0, 0).real(), "debug output lost impedance precision");
    if (parsed.first.id == "ZYXR")
      require(parsed.second.front() == 5, "debug output used the wrong yx tensor coordinate");
    if (parsed.first.id == "ZYYI")
      require(parsed.second.front() == -8, "debug output used the wrong yy tensor coordinate");
    if (parsed.first.id == "ZXY.VAR")
      require(parsed.second.front() == 9, "debug output emitted standard deviations instead of variances");
  }
  std::getline(numbers, line);
  require(line == ">TXR.EXP ROT=TROT //6", "missing tipper block was not labelled");
  std::getline(numbers, line);
  std::istringstream missing_values(line);
  int missing_count = 0;
  while (missing_values >> token) {
    require(token == "nan", "absent tipper was not printed as nan");
    ++missing_count;
  }
  require(missing_count == 5, "missing tipper values lost frequency alignment");

  MTStation null_response;
  null_response.addResponse(std::shared_ptr<MTResponse>{});
  std::ostringstream rejected;
  require_rejected([&] { null_response.print_edi_blocks(rejected); }, "null response at index 0");
  require(rejected.str().empty(), "null response produced partial debug output");
  std::ostringstream failed;
  failed.setstate(std::ios::badbit);
  require_rejected([&] { station.print_edi_blocks(failed); }, "output failed");
}

void require_spectral_block(std::istream &input, const MTSpectra &spectrum) {
  std::string line, token;
  require(static_cast<bool>(std::getline(input >> std::ws, line)), "missing printed spectral block");
  edi_block_id header;
  require(header.parse(line) == static_cast<size_t>(spectrum.S.size()) && header.id == "SPECTRA",
          "printed spectral block has the wrong identity or matrix count");
  const auto option = [&](const std::string &key) {
    return std::find_if(header.options.begin(), header.options.end(), [&](const auto &entry) { return entry.first == key; });
  };
  for (const auto &[key, expected] : std::vector<std::pair<std::string, double>>{
           {"FREQ", spectrum.f}, {"BW", spectrum.bw}, {"AVGT", spectrum.avgt}, {"AVGF", spectrum.avgf}}) {
    const auto value = option(key);
    require(value != header.options.end() && edi_detail::parse_number(value->second, key) == expected,
            "printed spectral parameters lost precision or changed values");
  }
  const auto rotation = option("ROTSPEC");
  require(spectrum.rotspec.has_value() == (rotation != header.options.end()), "printed optional rotation was lost or fabricated");
  if (spectrum.rotspec)
    require(edi_detail::parse_number(rotation->second, "ROTSPEC") == *spectrum.rotspec, "printed spectral rotation changed");
  for (ei row = 0; row < spectrum.S.rows(); ++row) {
    require(static_cast<bool>(std::getline(input, line)), "missing printed matrix row");
    std::istringstream values(line);
    for (ei col = 0; col < spectrum.S.cols(); ++col) {
      require(static_cast<bool>(values >> token), "printed matrix row is too short");
      const auto actual = std::stod(token);
      const auto expected = row < col ? spectrum.S(row, col).imag() : spectrum.S(row, col).real();
      require(actual == expected || (std::isnan(actual) && std::isnan(expected)),
              "printed matrix changed SEG packing, precision or missing values");
    }
    require(!(values >> token), "printed matrix row is too long");
  }
}

void test_print_spc_blocks() {
  MTStation empty;
  std::ostringstream output;
  empty.print_spc_blocks(output);
  require(output.str().empty(), "empty station printed spectral blocks");

  edi_file edi;
  require(edi.getSpectra().empty(), "EDI without a spectral section produced spectra");
  SPCResponse_struct first;
  first.S.resize(2, 2);
  first.S << std::complex<double>(1.2345678901234567, 0), std::complex<double>(3.4567890123456789, -4.25),
      std::complex<double>(3.4567890123456789, 4.25), std::complex<double>(8, 0);
  first.f = 8;
  first.bw = 2;
  first.avgt = 2.5;
  first.avgf = 3;
  first.rotspec = -24;
  auto second = first;
  second.f = 1;
  second.bw = .25;
  second.avgt = 1;
  second.avgf = 1;
  second.rotspec.reset();
  second.S(0, 0) = {std::numeric_limits<double>::quiet_NaN(), 0};
  edi.spectrasect.spectra = {first, second};
  const auto spectra = edi.getSpectra();
  edi.spectrasect.spectra[0].S.setZero();
  edi.spectrasect.spectra[0].avgt = 99;

  MTStation station;
  station.addSpectra(spectra[0]);
  const auto shared = std::make_shared<MTSpectra>(spectra[1]);
  station.addSpectra(shared);
  station.addSpectra(std::vector<MTSpectra>{spectra[0]});
  require(station.addSpectra(std::vector<std::shared_ptr<MTSpectra>>{shared}) == 4 &&
              station.spectra_size() == 4 && station.size() == 0,
          "single or multiple spectral imports lost data or changed the response count");
  output << std::fixed << std::setprecision(2);
  const auto flags = output.flags();
  station.print_spc_blocks(output);
  require(output.flags() == flags && output.precision() == 2, "spectral printing changed output formatting");
  std::istringstream printed(output.str());
  for (const auto &spectrum : {MTSpectra(first), MTSpectra(second), MTSpectra(first), MTSpectra(second)})
    require_spectral_block(printed, spectrum);
  printed >> std::ws;
  require(printed.eof(), "spectral printer emitted unexpected trailing data");

  MTStation invalid;
  invalid.addSpectra(spectra[0]);
  invalid.addSpectra(std::shared_ptr<MTSpectra>{});
  std::ostringstream rejected;
  require_rejected([&] { invalid.print_spc_blocks(rejected); }, "null spectrum at index 1");
  require(rejected.str().empty(), "null spectrum produced partial debug output");
  for (const auto columns : {0, 3}) {
    MTStation invalid_shape;
    MTSpectra spectrum;
    spectrum.S.resize(2, columns);
    invalid_shape.addSpectra(spectrum);
    require_rejected([&] { invalid_shape.print_spc_blocks(rejected); }, "nonempty and square");
    require(rejected.str().empty(), "invalid matrix shape produced partial debug output");
  }
  std::ostringstream failed;
  failed.setstate(std::ios::badbit);
  require_rejected([&] { station.print_spc_blocks(failed); }, "output failed");
}

void test_sample(const std::filesystem::path &data_dir) {
  edi_file edi(data_dir / std::filesystem::path(u8"Sar\u0131\u00e7am.edi"));
  edi.head.parse_head(edi.file);
  edi.definemeas.parse_definemeas(edi.file);
  edi_mtsect mtsect;
  mtsect.parse_mtsect(edi.file);
  require(edi.head.ACQDATE == "08/20/09 13:22:00" && edi.definemeas.REFELEV == 1088.31 &&
              mtsect.SECTID == "1" && mtsect.NFREQ == 47 && mtsect.MEAS.size() == 5,
          "sample metadata was not parsed");
  require(edi.parse_edi_number_blocks() == 23, "sample block count is not 23");
  for (const auto &block : edi.blocks)
    require(block.second.size() == 47, "sample block does not contain 47 values");
  require(edi.blocks.front().first.id == "FREQ" && edi.blocks.front().second.front() == 1.05820106e-03 &&
              edi.blocks.front().second.back() == 766.0,
          "sample frequencies parsed incorrectly");
  require(edi.blocks[21].first.id == "COH" && edi.blocks[22].first.id == "COH" &&
              edi.blocks[21].first.MEAS1 == "1000.0001" && edi.blocks[22].first.MEAS1 == "1001.0001" &&
              edi.blocks[21].first.MEAS2 == "1003.0001" && edi.blocks[22].first.MEAS2 == "1002.0001",
          "distinct sample coherence blocks were not preserved");

  require(edi.read() == 47 && edi.blocks.size() == 23 && edi.mtsect.MEAS.size() == 5 &&
              edi.definemeas.MEAS.size() == 5 && edi.definemeas.MEAS[0].X == -30 &&
              edi.definemeas.MEAS[0].X2 == 30,
          "full sample read failed");
  const auto responses = edi.getResponses();
  MTStation mt_station;
  require(responses.size() == 47 && mt_station.addResponses(responses) == 47,
          "sample responses did not populate the station");
  for (size_t i = 0; i < responses.size(); ++i) {
    const auto response = mt_station.getResponse(i);
    require(response && response->f == edi.blocks[0].second[i] &&
                response->zrot == edi.blocks[1].second[i] && response->trot == edi.blocks[14].second[i],
            "station frequency or rotation differs from EDI data");
    for (ei row = 0; row < 2; ++row)
      for (ei col = 0; col < 2; ++col) {
        const auto block = static_cast<size_t>(2 + 3 * (2 * row + col));
        require(response->Z(row, col) == std::complex<double>(edi.blocks[block].second[i], edi.blocks[block + 1].second[i]) &&
                    std::abs(response->Z_err(row, col) - std::sqrt(edi.blocks[block + 2].second[i])) < 1e-12,
                "station impedance or standard deviation differs from EDI data");
      }
    for (ei component = 0; component < 2; ++component) {
      const auto block = static_cast<size_t>(15 + 3 * component);
      require(response->T(component) == std::complex<double>(edi.blocks[block].second[i], edi.blocks[block + 1].second[i]) &&
                  std::abs(response->T_err(component) - std::sqrt(edi.blocks[block + 2].second[i])) < 1e-12,
              "station tipper or standard deviation differs from EDI data");
      require_close(response->C(component), std::min(1.0, edi.blocks[21 + static_cast<size_t>(component)].second[i]),
                    "station coherence was not imported or clamped");
    }
  }
  for (const auto curve : {MTCurve::rhoa_xy, MTCurve::phi_yx, MTCurve::tx_ampl, MTCurve::coherence_exhy,
                           MTCurve::skew, MTCurve::skew_strike, MTCurve::anisotropy}) {
    const auto plot = mt_station.plot_data(curve);
    require(plot.f == edi.blocks[0].second && plot.value.size() == 47 && plot.error.size() == 47,
            "sample plotting data did not retain all 47 aligned frequencies");
  }
  const auto coherence_plot = mt_station.plot_data(MTCurve::coherence_exhy);
  require(coherence_plot.value[23] == 1.0 && coherence_plot.error[23] == 0.0,
          "sample numerical coherence overshoot was not corrected for plotting");
  std::ostringstream debug_output;
  mt_station.print_edi_blocks(debug_output);
  std::istringstream printed_blocks(debug_output.str());
  std::vector<edi_block_id> printed_ids;
  for (size_t block = 0; block < 21; ++block) {
    auto parsed = parse_edi_number_block(printed_ids, printed_blocks);
    printed_ids.push_back(parsed.first);
    require(parsed.first == edi.blocks[block].first && parsed.second.size() == 47,
            "sample debug block identity or count differs from EDI");
    for (size_t i = 0; i < parsed.second.size(); ++i) {
      const auto expected = edi.blocks[block].second[i];
      require(std::abs(parsed.second[i] - expected) <= 1e-12 * std::max(1.0, std::abs(expected)),
              "sample debug block value differs from EDI");
    }
  }
  require(printed_blocks.eof(), "debug output contained blocks not stored in MTResponse");
  mt_station.print_edi_blocks();

  edi_file second_sample(data_dir / "53054_20150911_CompleteDay_ns_stack_all.edi");
  require(second_sample.read() == 59 && second_sample.mtsect.NFREQ == 59 &&
              second_sample.definemeas.MEAS.size() == 5 && second_sample.blocks.front().first.id == "FREQ" &&
              second_sample.spectrasect.spectra.size() == 59,
          "sample with SPECTRASECT failed");
  edi_file multiline(data_dir / "brh.edi");
  multiline.definemeas.parse_definemeas(multiline.file);
  multiline.definemeas.parse_measurements(multiline.file);
  multiline.mtsect.parse_mtsect(multiline.file);
  require(multiline.mtsect.SECTID == "L1.S3.R1002" &&
              multiline.definemeas.MEAS.size() == 5 && multiline.definemeas.MEAS[0].X == -46.2 &&
              multiline.definemeas.MEAS[0].X2 == 47,
          "multiline measurement metadata read failed");
  require(multiline.read() == 53 && multiline.mtsect.SECTID == "L1.S3.R1002" &&
              multiline.definemeas.MEAS.size() == 5 && multiline.spectrasect.spectra.size() == 53,
          "multiline sample with SPECTRASECT failed");
  const auto &brh = multiline.spectrasect.spectra.front();
  require(brh.S.rows() == 5 && brh.S.cols() == 5 && brh.f == 7.656775754E+02 &&
              brh.avgt == 23 && brh.avgf == 198 && brh.bw == 6.302535746E+01 && !brh.rotspec &&
              brh.S(0, 0) == std::complex<double>(1.997481358E-09, 0) &&
              brh.S(0, 1) == std::complex<double>(-5.473378605E-10, 1.268932063E-10) &&
              brh.S(0, 3) == std::complex<double>(-1.041405616E-07, -9.791544068E-08),
          "brh spectral values differ from SEG packing");
  edi_file phoenix(data_dir / "KXT008A.edi");
  require(phoenix.read() == 88 && phoenix.size() == 88 && phoenix.blocks.empty() &&
              phoenix.spectrasect.NCHAN == 7 && phoenix.spectrasect.spectra.size() == 88 &&
              phoenix.definemeas.REFLAT == "-31:10:31.8" && phoenix.definemeas.REFELEV == 1933 &&
              phoenix.definemeas.MEAS[5].CHTYPE == "RHx" && phoenix.definemeas.MEAS[6].CHTYPE == "RHy" &&
              phoenix.spectrasect.MEAS[0].ID == std::make_pair(uint64_t{81}, uint64_t{8}) &&
              phoenix.spectrasect.MEAS[5].CHTYPE == "RHx" && phoenix.spectrasect.MEAS[6].CHTYPE == "RHy",
          "Phoenix spectra-only metadata or remote channels were read incorrectly");
  const auto &kxt = phoenix.spectrasect.spectra.front();
  require(kxt.S.rows() == 7 && kxt.S.cols() == 7 && kxt.f == 320 && kxt.bw == 80 &&
              kxt.avgt == 29655 && kxt.rotspec == -24 &&
              kxt.S(0, 0) == std::complex<double>(8.526E-08, 0) &&
              kxt.S(0, 1) == std::complex<double>(7.683E-09, 3.358E-09) &&
              kxt.S(1, 0) == std::conj(kxt.S(0, 1)) &&
              kxt.S(0, 5) == std::complex<double>(6.015E-08, 2.044E-09),
          "Phoenix spectral values or optional rotation differ from the file");
}

/// @brief Write same-named debug block files to TMP, TEMP or the system temp directory.
/// @details Missing source files are skipped. Outputs are kept for manual inspection.
void test_edi_io(const std::filesystem::path &data_dir) {
  const char *temp = std::getenv("TMP");
  if (!temp || !*temp)
    temp = std::getenv("TEMP");
  const auto temp_dir = temp && *temp ? std::filesystem::path(temp) : std::filesystem::temp_directory_path();
  require(std::filesystem::is_directory(temp_dir), "EDI output temp directory does not exist");

  for (const auto &name : {std::filesystem::path(u8"Sar\u0131\u00e7am.edi"), std::filesystem::path("brh.edi")}) {
    const auto source_path = data_dir / name;
    if (!std::filesystem::exists(source_path)) {
      std::cout << "Skipping missing EDI input: " << source_path << '\n';
      continue;
    }
    edi_file edi(source_path);
    edi.read();
    MTStation mt_station;
    mt_station.addResponses(edi.getResponses());
    require(mt_station.addSpectra(edi.getSpectra()) == edi.spectrasect.spectra.size(),
            "station did not import all sample spectra");

    const auto output_path = temp_dir / name;
    if (std::filesystem::is_symlink(output_path) ||
        (std::filesystem::exists(output_path) && std::filesystem::equivalent(source_path, output_path)))
      throw std::runtime_error("Unsafe EDI debug output path: " + output_path.string());
    std::ofstream output(output_path);
    if (!output)
      throw std::runtime_error("Cannot open EDI debug output: " + output_path.string());
    mt_station.print_edi_blocks(output);
    mt_station.print_spc_blocks(output);
    output.close();
    if (!output)
      throw std::runtime_error("Cannot finish EDI debug output: " + output_path.string());

    std::ifstream written(output_path);
    const auto frequencies = parse_edi_number_block({}, written);
    require(frequencies.first.id == "FREQ" && frequencies.second.size() == mt_station.size(),
            "written EDI debug frequency block has the wrong shape");
    for (size_t i = 0; i < mt_station.size(); ++i)
      require(frequencies.second[i] == mt_station.getResponse(i)->f, "written EDI debug frequencies changed");
    std::string line;
    while (written >> std::ws && written.peek() != std::char_traits<char>::eof()) {
      const auto position = written.tellg();
      std::getline(written, line);
      if (line.starts_with(">SPECTRA ")) {
        written.seekg(position);
        break;
      }
    }
    for (size_t i = 0; i < mt_station.spectra_size(); ++i)
      require_spectral_block(written, MTSpectra(edi.spectrasect.spectra[i]));
    written >> std::ws;
    require(written.eof(), "debug output contained unexpected spectral blocks");
    std::cout << "Wrote " << mt_station.size() << " responses and " << mt_station.spectra_size()
              << " spectra to " << output_path << '\n';
  }
}

} // namespace

int main() {
  try {
    test_headers();
    test_number_blocks();
    test_head();
    test_metadata_sections();
    test_sections();
    test_read();
    test_spectral_channels();
    test_spectral_validation();
    test_responses();
    test_plot_data();
    test_print_edi_blocks();
    test_print_spc_blocks();
    // EDI_TEST_DATA_DIR is a compile-time string macro injected by CMake pointing to the EDI test fixtures directory. like cpp/data/
    // preferred EDI files are located in this directory like Sarıçam.edi
    test_sample(std::filesystem::path(EDI_TEST_DATA_DIR));
    test_edi_io(std::filesystem::path(EDI_TEST_DATA_DIR));
    std::cout << "EDI parser tests passed\n";
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
