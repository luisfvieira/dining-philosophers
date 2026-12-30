#include <unistd.h>

#include <atomic>
#include <chrono>
#include <csignal>
#include <iostream>
#include <string>
#include <thread>

#include "simulation.hpp"
#include "tui.hpp"

namespace {

std::atomic_flag g_stop_signal{};

void handle_signal(int) {
  g_stop_signal.test_and_set(std::memory_order_relaxed);
}

void print_usage(const char* argv0) {
  std::cout
      << "Usage: " << argv0 << " [OPTIONS]\n\n"
      << "Dining Philosophers C++20 simulation with Resource Hierarchy.\n\n"
      << "Options:\n"
      << "  --tui     Force interactive circular-table terminal UI\n"
      << "  --plain   Run in plain text log mode (default when stdout is not a TTY)\n"
      << "  -h, --help  Show this help message\n";
}

}  // namespace

int main(int argc, char* argv[]) {
  enum class Mode { Auto, Tui, Plain };
  Mode mode = Mode::Auto;

  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--plain") {
      mode = Mode::Plain;
    } else if (arg == "--tui") {
      mode = Mode::Tui;
    } else if (arg == "-h" || arg == "--help") {
      print_usage(argv[0]);
      return 0;
    } else {
      std::cerr << "Unknown option: " << arg << "\n";
      print_usage(argv[0]);
      return 1;
    }
  }

  std::signal(SIGINT, handle_signal);
  std::signal(SIGTERM, handle_signal);

  const bool use_tui =
      (mode == Mode::Tui) ||
      (mode == Mode::Auto && isatty(STDOUT_FILENO) == 1);

  dining::DiningSimulation simulation(/*plain_stdout_logs=*/!use_tui);
  simulation.start();

  if (use_tui) {
    dining::run_tui(simulation, [] {
      return g_stop_signal.test(std::memory_order_relaxed);
    });
  } else {
    while (!g_stop_signal.test(std::memory_order_relaxed)) {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
  }

  simulation.request_stop();
  simulation.wait();
  return 0;
}
