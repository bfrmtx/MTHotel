#include "cal_synthetic.hpp"

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

using calibration_vector = std::vector<std::complex<double>>;
using generator = std::function<calibration_vector(const std::vector<double> &)>;

void require(const bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}

std::vector<generator> make_generators() {
  std::vector<generator> generators = {
      gen_trf_fgs02, gen_trf_fgs03e, gen_trf_fgs04e, gen_trf_fgs05e, gen_trf_shft02e};
  for (const auto chopper : {ChopperStatus::on, ChopperStatus::off}) {
    generators.emplace_back([chopper](const auto &freqs) { return gen_trf_mfs06e(freqs, chopper); });
    generators.emplace_back([chopper](const auto &freqs) { return gen_trf_mfs12e(freqs, chopper); });
    generators.emplace_back([chopper](const auto &freqs) { return gen_trf_mfs07e(freqs, chopper); });
    generators.emplace_back([chopper](const auto &freqs) { return gen_trf_mfs07(freqs, chopper); });
  }
  for (const auto hp : {ADU::HH_HP_off, ADU::HF_HP_1Hz, ADU::HF_HP_500Hz}) {
    for (const auto gain : {ADU::gain_1_1, ADU::gain_1_4}) {
      generators.emplace_back([hp, gain](const auto &freqs) { return gen_trf_adb_08e_hf(freqs, hp, gain); });
      for (const auto gain_2 : {ADU::gain_2_1, ADU::gain_2_4}) {
        generators.emplace_back([hp, gain, gain_2](const auto &freqs) { return gen_trf_adb_07e_hf(freqs, hp, gain, gain_2); });
      }
    }
  }
  for (const auto div : {ADU::div_1, ADU::div_8}) {
    for (const double resistance : {100.0, 3000.0}) {
      generators.emplace_back([div, resistance](const auto &freqs) { return gen_trf_adb_10e_lf(freqs, div, resistance); });
      generators.emplace_back([div, resistance](const auto &freqs) { return gen_trf_adb_11e(freqs, div, resistance); });
      for (const auto rf : {ADU::LF_RF_1, ADU::LF_RF_2, ADU::LF_RF_3, ADU::LF_RF_4}) {
        for (const auto lp : {ADU::LF_LP_off, ADU::LF_LP_4Hz}) {
          generators.emplace_back([div, resistance, rf, lp](const auto &freqs) {
            return gen_trf_adb_07e_lf(freqs, rf, lp, div, resistance, ADU::gain_1_4);
          });
          if (rf == ADU::LF_RF_1 || rf == ADU::LF_RF_2) {
            generators.emplace_back([div, resistance, rf, lp](const auto &freqs) {
              return gen_trf_adb_08e_lf(freqs, rf, lp, div, resistance, ADU::direct_mode_on, ADU::gain_1_4);
            });
          }
        }
      }
    }
  }
  for (const double rate : {128.0, 4096.0, 16384.0, 65536.0}) {
    for (const auto lp : {ADU::LF_LP_off, ADU::LF_LP_4Hz}) {
      for (const auto hp : {ADU::HH_HP_off, ADU::HF_HP_500Hz}) {
        generators.emplace_back([rate, lp, hp](const auto &freqs) {
          return gen_trf_adb_07e_mf(freqs, rate, ADU::LF_RF_1, lp, hp, ADU::div_1, 100.0);
        });
      }
    }
  }
  for (const auto system : {"ADU-07e", "ADU-08e", "ADU-10e"}) {
    for (const auto board : {ADU::LF, ADU::HF}) {
      generators.emplace_back([system, board](const auto &freqs) {
        ADU direct = ADU::direct_mode_on, rf = ADU::LF_RF_1, lp = ADU::LF_LP_4Hz;
        ADU hp = ADU::HF_HP_1Hz, div = ADU::div_1, gain_1 = ADU::gain_1_4, gain_2 = ADU::gain_2_4;
        return gen_system_cal(freqs, system, 100.0, board, direct, rf, lp, hp, div, gain_1, gain_2);
      });
    }
  }
  for (const double rate : {1024.0, 2048.0, 4096.0, 8192.0, 16384.0, 32768.0, 65536.0, 131072.0}) {
    for (const double resistance : {0.0, 100.0}) {
      for (const double capacity : {0.0, 1.1e-9}) {
        generators.emplace_back([rate, resistance, capacity](const auto &freqs) { return gen_trf_ad_7771_lp(freqs, rate, resistance, capacity); });
        generators.emplace_back([rate, resistance, capacity](const auto &freqs) { return gen_gauss_lp(freqs, rate, resistance, capacity); });
      }
    }
  }
  return generators;
}

template <typename Function>
void require_empty_rejected(const Function &function) {
  bool threw = false;
  try {
    function(std::vector<double>{});
  } catch (const std::invalid_argument &error) {
    threw = true;
    require(std::string(error.what()) == "Frequency vector is empty", "incorrect empty-frequency error message");
  }
  require(threw, "empty frequency vector was accepted");
}

void test_generators(const std::vector<generator> &generators, const bool dump) {
  const std::vector<double> original = {100.0, 0.1, 1000.0, 1.0, 10.0, 100.0};
  std::vector<double> freqs = original;
  for (const auto &generate : generators) {
    const auto cal = generate(freqs);
    require(freqs == original, "generator changed input frequencies");
    require(cal.size() == freqs.size(), "incorrect calibration size");
    for (size_t i = 0; i < cal.size(); ++i) {
      require(std::isfinite(cal[i].real()) && std::isfinite(cal[i].imag()), "non-finite calibration value");
      const auto single = generate({freqs[i]});
      require(single.size() == 1 && single.front() == cal[i], "calibration index or singleton mismatch");
      if (dump)
        std::cout << std::hexfloat << cal[i].real() << ' ' << cal[i].imag() << '\n';
    }
    auto reversed = freqs;
    std::reverse(reversed.begin(), reversed.end());
    const auto reverse_cal = generate(reversed);
    require(std::equal(cal.begin(), cal.end(), reverse_cal.rbegin()), "frequency order was not preserved");
    if (!dump)
      require_empty_rejected(generate);
  }
}

void test_find(const bool dump) {
  const std::vector<double> freqs = {0.1, 1.0, 10.0};
  const auto cal = gen_trf_adb_08e_lf(freqs, ADU::LF_RF_1, ADU::LF_LP_off, ADU::div_1, 100.0, ADU::direct_mode_on, ADU::gain_1_1);
  for (const bool amplitude : {true, false}) {
    const auto find = [amplitude, &cal](const auto &frequencies) {
      const double value = amplitude ? std::abs(cal[1]) : std::arg(cal[1]);
      return find_trf_adb_08e_lf(value, amplitude, frequencies, ADU::LF_RF_1, ADU::LF_LP_off, ADU::div_1, 100.0, ADU::direct_mode_on, ADU::gain_1_1);
    };
    const auto found = find(freqs);
    require(found.first == freqs[1] && found.second == cal[1], "exact transfer-function lookup changed");
    if (!dump)
      require_empty_rejected(find);
  }
}

void test_constant_responses() {
  const std::vector<double> freqs = {0.0, 1.0, 1000.0};
  for (const auto &value : gen_trf_fgs02(freqs))
    require(value == std::complex<double>(0.75, 0.0), "incorrect FGS02 response");
  for (const auto generate : {gen_trf_fgs03e, gen_trf_fgs04e}) {
    for (const auto &value : generate(freqs))
      require(value == std::complex<double>(0.1, 0.0), "incorrect FGS03e/FGS04e response");
  }
  for (const auto &value : gen_trf_fgs05e(freqs))
    require(value == std::complex<double>(0.143, 0.0), "incorrect FGS05e response");
}

} // namespace

int main(int argc, char **argv) {
  try {
    const bool dump = argc == 2 && std::string(argv[1]) == "--dump";
    const auto generators = make_generators();
    test_generators(generators, dump);
    test_find(dump);
    test_constant_responses();
    if (!dump)
      std::cout << "Synthetic calibration tests passed (" << generators.size() << " configurations)\n";
    return EXIT_SUCCESS;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return EXIT_FAILURE;
  }
}
