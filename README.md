# Dining Philosophers C++

In computer science, the dining philosophers problem is a classic concurrency problem used to illustrate synchronization issues and deadlock-avoidance techniques.

This C++20 implementation is based on the [Wikipedia](https://en.wikipedia.org/wiki/Dining_philosophers_problem) example, extended to **9 named philosophers** using the **resource hierarchy** strategy (each philosopher always locks the lower-numbered mutex first to prevent circular wait and deadlock).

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
g++ -std=c++20 -O2 -Wall -Wextra -pthread src/philosophers.cpp -o philosophers
./philosophers
```

### Stopping the simulation

Press `Ctrl+C` (`SIGINT`) or send `SIGTERM`. Each philosopher thread finishes its current action and exits cleanly.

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


