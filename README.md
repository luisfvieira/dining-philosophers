# Dining Philosophers C++

In computer science, the dining philosophers problem is a classic concurrency problem used to illustrate synchronization issues and deadlock-avoidance techniques.

This C++20 implementation is based on the [Wikipedia](https://en.wikipedia.org/wiki/Dining_philosophers_problem) example, extended to **9 named philosophers** using the **resource hierarchy** strategy (each philosopher always locks the lower-numbered mutex first to prevent circular wait and deadlock), complete with a live **terminal UI** showing the circular table, philosopher states, and fork ownership in real time.

## Terminal UI

![Dining Philosophers Terminal UI](assets/tui-demo.gif)

The interactive TUI is written in pure C++20 with ANSI/UTF-8 escape codes (zero external dependencies) and works locally, over SSH, and inside `docker run -it`:

- **Circular table & 9 philosophers**: `Socrates`, `Plato`, `Aristotle`, `Diogenes`, `Heraclitus`, `Marcus Aurelius`, `Seneca`, `Epictetus`, and `Thomas Aquinas` sit around an oval dining table with forks `F1`–`F9` placed between neighboring seats.
- **Real-time states**:
  - `○ THINK` (cyan): thinking, with countdown timer and progress bar.
  - `◎ HUNGRY` (magenta): hungry and waiting for the first fork.
  - `◆ WAIT Fx` (yellow): holding the first fork while waiting for the second.
  - `● EATING` (green): holding both forks and eating, with countdown timer and progress bar.
- **Visual fork ownership**: free forks (`○F1`–`○F9`) rest along the table rim. When picked up, they light up (`◆` while waiting, `●` while eating) and slide toward their owner with a dotted connector line.
- **Resource hierarchy explained on screen**: each card displays its lock order (`F1→F2`, …, `F8→F9`) and completed meal count (`#N`). `Thomas Aquinas` is marked with `F1→F9★` to highlight the reversed lock order that breaks circular wait and prevents deadlock.
- **Responsive layout**: terminals `>= 96×32` display the full circular table; smaller terminals automatically switch to a compact table view.

### CLI Modes & Controls

| Option / Key | Behavior |
| --- | --- |
| *(default on TTY)* | Launches the interactive circular-table TUI |
| `--tui` | Forces the interactive TUI |
| `--plain` | Prints plain text logs line by line (automatically used when `stdout` is not a TTY, e.g. pipes or `journald`) |
| `-h`, `--help` | Shows usage information |
| `q`, `Esc`, `Ctrl+C` | Stops all threads cleanly and restores the terminal |

## Project Structure

```text
├── assets/
│   └── tui-demo.gif         # Terminal UI preview
├── src/
│   ├── CMakeLists.txt       # CMake build configuration (C++20)
│   ├── philosophers.cpp     # CLI entry point and signal handling
│   ├── simulation.hpp/.cpp  # Thread-safe simulation engine & fork mutexes
│   └── tui.hpp/.cpp         # Circular-table ANSI/UTF-8 terminal renderer
└── Dockerfile               # Multi-stage Alpine Linux build
```

## Requirements

- A C++20-compatible compiler (e.g., `g++` 10+ or `clang++` 10+)
- [CMake](https://cmake.org/) 3.10+ (optional, recommended for building)
- [Docker](https://www.docker.com/) (optional, for containerized builds and execution)

## Getting Started

Clone the repository:

```bash
git clone git@github.com:luisfvieira/DiningPhilosphersCpp.git
cd DiningPhilosphersCpp
```

## Building and Running Locally

### Option 1: CMake (Recommended)

Configure and build the project:

```bash
cmake -S src -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Run the executable:

```bash
./build/philosophers
```

For a debug build, replace `Release` with `Debug`. To clean build artifacts, remove the `build/` directory (`rm -rf build`).

### Option 2: Direct compilation with `g++`

```bash
g++ -std=c++20 -O2 -Wall -Wextra -pthread src/philosophers.cpp src/simulation.cpp src/tui.cpp -o philosophers
./philosophers
```

## Building and Running with Docker

The [Dockerfile](Dockerfile) uses a multi-stage Alpine Linux build: the first stage compiles the binary with CMake, and the final stage ships only the compiled binary and `libstdc++`.

Build the image:

```bash
docker build -t dining-philosophers:1.0.0 .
```

Run the container interactively:

```bash
docker run -it --rm dining-philosophers:1.0.0
```

## Logging Docker Output to `journald`

You can forward container logs to `systemd-journald` directly with `--log-driver=journald`, or configure it as Docker's default log driver:

1. *(Optional)* To make `journald` the default log driver, set `"log-driver"` in `/etc/docker/daemon.json` (create the file if it does not exist):
   ```json
   {
     "log-driver": "journald"
   }
   ```
   Then restart the Docker daemon:
   ```bash
   sudo systemctl restart docker.service
   ```
2. Run the container in detached mode with the `journald` log driver:
   ```bash
   docker run -d --log-driver=journald --name=dining-philosophers-1 dining-philosophers:1.0.0
   ```
3. Follow the logs with `journalctl`:
   ```bash
   journalctl -b CONTAINER_NAME=dining-philosophers-1 -f --all
   ```
4. Stop and remove the container when done:
   ```bash
   docker stop dining-philosophers-1 && docker rm dining-philosophers-1
   ```

For more details, see the [Docker journald logging driver documentation](https://docs.docker.com/engine/logging/drivers/journald/).


