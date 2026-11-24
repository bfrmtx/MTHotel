#include <cmath>
#include <iostream>
#include <string>
#include <vector>

std::vector<double> logspace_per_decade(double start_val, double end_val, int n_per_decade) {
  double start_exp = std::log10(start_val);
  double end_exp = std::log10(end_val);

  // Total decades spanned (e.g., 0.1 to 1000 is 4 decades)
  double decades = end_exp - start_exp;

  // Total intervals + 1 to include both endpoints
  int total_points = static_cast<int>(std::round(decades * n_per_decade)) + 1;
  double step = 1.0 / n_per_decade;

  std::vector<double> result(total_points);
  for (int i = 0; i < total_points; ++i) {
    result[i] = std::pow(10.0, start_exp + i * step);
  }

  // Snap exact endpoints to avoid minor floating-point drift (e.g., 99.99999999999999)
  if (!result.empty()) {
    result.front() = start_val;
    result.back() = end_val;
  }

  return result;
}

int main(int argc, char *argv[]) {
  std::cout << "provide min, max, N (f per decade), like 10 1000 8\n";
  if (argc != 4) {
    std::cerr << "Usage: " << argv[0] << " min max N_per_decade\n";
    return 1;
  }
  double min_val = std::stod(argv[1]);
  double max_val = std::stod(argv[2]);
  int n_per_decade = std::stoi(argv[3]);
  if (n_per_decade < 1) {
    std::cerr << "N per decade must be positive >= 1\n";
    return 1;
  }
  if (min_val <= 0 || max_val <= 0) {
    std::cerr << "min and max must be positive\n";
    return 1;
  }
  if (min_val >= max_val) {
    std::cerr << "min must be less than max\n";
    return 1;
  }
  auto list_f = logspace_per_decade(min_val, max_val, n_per_decade);

  for (double val : list_f) {
    std::cout << val << "\n";
  }
  return 0;
}
