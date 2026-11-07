#ifndef FGS_CALIBRATION_DB_H
#define FGS_CALIBRATION_DB_H

#include <filesystem>

/// @brief Resolve the user's home directory from the platform's environment.
/// @throws std::runtime_error if the home directory is unavailable or invalid.
std::filesystem::path fgs_home_directory();

/// @brief Write one database per FGS sensor with both chopper states.
/// @throws std::runtime_error if an output file already exists or data generation fails.
void write_fgs_calibration_databases(const std::filesystem::path &directory);

#endif // FGS_CALIBRATION_DB_H
