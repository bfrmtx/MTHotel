#include "survey_tree.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <sstream>

namespace {
void require(bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}

void test_unicode_names() {
  const auto temporary = std::filesystem::temp_directory_path() /
                         ("mthotel-survey-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  require(std::filesystem::create_directory(temporary), "could not create survey test directory");
  struct cleanup_directory {
    std::filesystem::path path;
    ~cleanup_directory() {
      std::error_code error;
      std::filesystem::remove_all(path, error);
      if (error)
        std::cerr << "Could not remove survey test directory: " << error.message() << '\n';
    }
  } cleanup{temporary};

  const auto survey_path = temporary / std::filesystem::path(u8"Survey_\u0131_\u6d4b_\U0001f332");
  const std::string station_name = "Sar\xC4\xB1\xC3\xA7" "am";
  const auto station_path = survey_path / "stations" / std::filesystem::path(u8"Sar\u0131\u00e7am");
  auto pool = std::make_shared<BS::thread_pool<BS::tp::none>>(2);
  auto survey = std::make_shared<survey_tree_d>(survey_path, pool, 3, false, true);
  auto station = survey->add_child(station_name);
  require(station->get_nodetype() == NodeType::station && station->get_name() == station_name &&
              station->get_base_path() == station_path && std::filesystem::is_directory(station_path),
          "UTF-8 station name did not create the native Unicode directory");
  require(survey->add_child(station_name) == station, "UTF-8 station lookup created a duplicate");
  auto run = station->add_child(7);
  require(run->get_run_data()->get_run_number() == 7, "Unicode parent paths changed run numbering");
  std::filesystem::create_directory(station_path / std::filesystem::path(u8"ignore_\u6d4b"));
  require(station->getNextRunId(0, true) == 8, "run scanning failed with Unicode directory names");
  survey->add_child("ASCII")->add_child(1);

  const auto survey_text = mstr::path_to_utf8(survey_path);
  auto loaded = std::make_shared<survey_tree_d>(survey_text, pool);
  loaded->scan(true, true);
  auto loaded_station = loaded->get_child(station_name);
  require(loaded->get_name() == mstr::path_to_utf8(survey_path.filename()) &&
              loaded->get_children().size() == 2 && loaded_station &&
              loaded_station->get_base_path() == station_path && loaded_station->get_child(7),
          "scanning did not preserve UTF-8 survey/station identity");
  require(loaded->get_runs_data(station_name).size() == 1, "UTF-8 station selection failed");
  auto selected = loaded->select_only({station_config(station_name)});
  require(selected->get_children().size() == 1 && selected->get_child(station_name),
          "selecting a Unicode station changed its identity");

  const auto copy_path = temporary / std::filesystem::path(u8"Copy_\u6d4b");
  auto copied = std::make_shared<survey_tree_d>(loaded, mstr::path_to_utf8(copy_path));
  copied->copy_create_structure(loaded);
  require(std::filesystem::is_directory(copy_path / "stations" / station_path.filename() / "run_007") &&
              copied->get_child(station_name)->get_child(7),
          "copying survey structure changed Unicode names");
  auto from_chars = std::make_shared<survey_tree_d>(survey_text.c_str(), pool);
  require(from_chars->get_base_path() == survey_path, "UTF-8 character path constructor lost Unicode");

  std::ostringstream listing;
  {
    struct restore_output {
      std::streambuf *previous;
      ~restore_output() { std::cout.rdbuf(previous); }
    } restore{std::cout.rdbuf(listing.rdbuf())};
    loaded->ls();
  }
  require(listing.str().find(station_name) != std::string::npos &&
              listing.str().find(survey_text) != std::string::npos,
          "survey listing did not emit UTF-8 names and paths");
  try {
    loaded->add_child(station_name + "_missing");
    throw std::runtime_error("missing Unicode station was accepted");
  } catch (const std::runtime_error &error) {
    require(std::string(error.what()).find("Directory does not exist (read-only mode): " +
                                          mstr::path_to_utf8(station_path) + "_missing") != std::string::npos,
            "Unicode station error lost its path");
  }
}
} // namespace

// std::recursive_mutex survey_d::survey_mutex; // Ensure the global mutex is initialized

std::vector<std::string> stations_to_create = {"Station_1", "Station_2", "Station_3", "Station_4", "Station_5", "Station_6", "Station_7", "Station_8", "Station_9", "Station_10"};

// vector size_t 1... 70
std::vector<size_t> station_runs = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70};

void create_inside_thread(std::shared_ptr<survey_tree_d> &tree, const std::string &station_name, std::vector<size_t> &runs) {
  try {
    auto station = tree->add_child(station_name);
    if (station) {
      std::cout << "Station added: " << station->get_name() << std::endl;
      // Add runs to the station
      for (const auto &run_no : runs) {
        station->add_child(run_no);
        std::cout << "Run " << run_no << " added to station: " << station->get_name() << std::endl;
      }
    } else {
      std::cerr << "Failed to add station: " << station_name << std::endl;
    }
  } catch (const std::exception &e) {
    std::cerr << "Error while adding station " << station_name << ": " << e.what() << std::endl;
  }
}

int main(int argc, char **argv) {
  if (argc > 1 && std::string(argv[1]) == "--unicode") {
    try {
      test_unicode_names();
      std::cout << "Unicode survey tests passed\n";
      return EXIT_SUCCESS;
    } catch (const std::exception &error) {
      std::cerr << error.what() << '\n';
      return EXIT_FAILURE;
    }
  }
  // std::filesystem::path survey_path = "/home/bfr/tmp/Eastern_Mining/";

  bool small_test = false;
  // get the command line argument which is true or false for small test
  if (argc > 1) {
    std::string arg1 = argv[1];
    if (arg1 == "small_test") {
      std::cout << "Running small test" << std::endl;
      small_test = true;
    } else {
      std::cout << "Running full test" << std::endl;
    }
  }

  auto logger = std::make_shared<xlogger>();
  std::filesystem::path survey_path = "/tmp/Eastern_Mining/";

  auto pool = std::make_shared<BS::thread_pool<BS::tp::none>>(8);
  std::shared_ptr<survey_tree_d> survey;
  try {
    survey = std::make_shared<survey_tree_d>(survey_path.string(), pool, 3, false); // Create the empty or not empty survey tree at the specified path
  } catch (const std::runtime_error &e) {
    std::cerr << "Runtime error while creating survey tree at " << survey_path << ": " << e.what() << std::endl;
    return 1;
  } catch (const std::exception &e) {
    std::cerr << "Error while creating survey tree at " << survey_path << ": " << e.what() << std::endl;
    return 1;
  }
  survey->scan(true); // Scan the directory to populate the tree
  if (small_test) {
    stations_to_create = {"small test"};
    station_runs = {2};
    for (const auto &station_name : stations_to_create) {
      auto station = survey->add_child(station_name);
      if (station) {
        std::cout << "Station added: " << station->get_name() << std::endl;
        // Add runs to the station
        for (const auto &run_no : station_runs) {
          station->add_child(run_no);
          std::cout << "Run " << run_no << " added to station: " << station->get_name() << std::endl;
        }
      } else {
        std::cerr << "Failed to add station: " << station_name << std::endl;
      }
    }

  } else {
    for (const auto &station_name : stations_to_create) {
      pool->detach_task([&survey, &station_name]() {
        create_inside_thread(survey, station_name, station_runs);
      });
    }
    pool->wait();
  }
  survey->ls();   // List all children in the survey tree
  survey.reset(); // Clear the survey tree to release resources
  return EXIT_SUCCESS;
  // ***********************************************************************
  // std::cout << "test 2" << std::endl;
  // survey_path = "/home/bfr/tmp/Eastern_Mining/";
  // survey = std::make_shared<survey_tree_d>(survey_path.string(), pool, 3, false); // Create the empty or not empty survey tree at the specified path
  // survey->scan();                                                                 // Scan the directory to populate the tree
  // survey->ls();                                                                   // List all children in the survey tree

  // try {
  //   tree.set_root(survey_path);
  //   std::cout << "Survey tree initialized with root: " << tree.root() << std::endl;
  //   // Example of getting all stations
  //   auto stations = tree.get_stations();
  //   std::cout << "Number of stations: " << stations.size() << std::endl;
  //   for (const auto &station : stations) {
  //     std::cout << "Station: " << station->name() << ", Path: " << station->path() << std::endl;
  //     // Example of getting runs for each station
  //     auto runs = station->get_runs_data();
  //     std::cout << "Number of runs in station " << station->name() << ": " << runs.size() << std::endl;
  //     for (const auto &run : runs) {
  //       std::cout << "  Run: " << run->path() << std::endl;
  //       //  run->show_filenames(); // Show channel filenames in the run
  //     }

  //     // // Example of adding a station
  //     // tree.add_child("Sarıçam");
  //     // auto station = tree.get_station("Sarıçam");
  //     // if (station) {
  //     //   std::cout << "Station added: " << station->name() << std::endl;
  //     //   // Add runs to the station
  //     //   station->add_child(1);
  //     //   station->add_child(2);
  //     //   std::cout << "Runs added to station: " << station->name() << std::endl;
  //     // } else {
  //     //   std::cerr << "Failed to add station." << std::endl;
  //   }
  // } catch (const std::exception &e) {
  //   std::cerr << "Error: " << e.what() << std::endl;
  // }
  // // Example of clearing the survey tree
  // try {
  //   tree.clear(); // IMPORTANT! otherwise YOU GET MIXED UP with older / newer instances!!!
  //   std::cout << "Survey tree cleared." << std::endl;
  // } catch (const std::exception &e) {
  //   std::cerr << "Error while clearing survey tree: " << e.what() << std::endl;
  // }

  // // *************************************** ***************************************
  // // Create a survey tree with multiple stations and runs, we using thread-pool to handle

  // std::filesystem::path temp_path = std::filesystem::temp_directory_path();
  // std::cout << "System temporary directory: " << temp_path << std::endl;
  // // survey_tree_d is implemented as a singleton, so you cannot create a new instance directly.
  // // The only way to access the instance is via survey_tree_d::instance().
  // std::filesystem::path test_create(temp_path / "survey_test");
  // try {
  //   tree.create_root(test_create);
  // } catch (const std::exception &e) {
  //   std::cerr << "Error while creating survey root: " << e.what() << std::endl;
  //   return 1;
  // }

  // // Create a survey tree with multiple stations and runs, we using thread-pool to handle the creation of runs in parallel
  // // and check the thread-safety of the survey_tree_d class
  // /*for (const auto &station_name : stations_to_create) {
  //   try {
  //     tree.add_child(station_name);
  //     auto station = tree.get_station(station_name);
  //     if (station) {
  //       std::cout << "Station added: " << station->name() << std::endl;
  //       // Add runs to the station
  //       for (const auto &run_no : station_runs) {
  //         station->add_child(run_no);
  //         std::cout << "Run " << run_no << " added to station: " << station->name() << std::endl;
  //       }
  //     } else {
  //       std::cerr << "Failed to add station: " << station_name << std::endl;
  //     }
  //   } catch (const std::exception &e) {
  //     std::cerr << "Error while adding station " << station_name << ": " << e.what() << std::endl;
  //   }
  // }
  // */
  // for (const auto &station_name : stations_to_create) {
  //   pool->detach_task([&tree, station_name]() {
  //     std::vector<size_t> runs = station_runs; // Copy runs for each station
  //     try {
  //       create_inside_thread(tree, station_name, runs);
  //     } catch (const std::exception &e) {
  //       std::cerr << "Error while adding station " << station_name << ": " << e.what() << std::endl;
  //     } catch (...) {
  //       std::cerr << "Unknown error while adding station " << station_name << std::endl;
  //     }
  //   });
  // }
  // pool->wait();
  // return 0;
}