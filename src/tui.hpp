#pragma once

#include <functional>
#include <string>

#include "simulation.hpp"

namespace dining {

// Renders a single frame of the TUI for a given terminal size.
// Exposed separately so it can also be tested without an interactive TTY.
std::string render_frame(const SimulationSnapshot& snap, int width, int height);

// Runs the interactive full-screen terminal UI loop until the user presses 'q'
// or external_stop_requested() returns true.
void run_tui(DiningSimulation& simulation,
             const std::function<bool()>& external_stop_requested);

}  // namespace dining
