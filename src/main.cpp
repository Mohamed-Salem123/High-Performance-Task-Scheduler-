/**
 * @file main.cpp
 * @brief Entry point for the task scheduler application.
 */

#include "cli/CLI.hpp"
#include "core/Logger.hpp"

using namespace scheduler;

int main(int argc, char *argv[]) {
  try {
    // Parse command-line arguments
    auto options = CLI::parseArgs(argc, argv);

    if (options.showHelp) {
      CLI::printHelp();
      return 0;
    }

    return CLI::run(options);

  } catch (const std::exception &e) {
    LOG_CRITICAL("Fatal error: {}", e.what());
    return 1;
  } catch (...) {
    LOG_CRITICAL("Unknown fatal error");
    return 1;
  }
}
