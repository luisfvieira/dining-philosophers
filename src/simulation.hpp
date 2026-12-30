#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace dining {

inline constexpr std::size_t kPhilosopherCount = 9;

enum class PhilosopherState {
  Thinking,
  Hungry,
  HoldingFirstFork,
  Eating,
};

struct PhilosopherSnapshot {
  std::size_t id = 0;
  std::string name;
  std::size_t left_fork = 0;
  std::size_t right_fork = 0;
  std::size_t first_fork = 0;
  std::size_t second_fork = 0;
  bool reversed_order = false;
  PhilosopherState state = PhilosopherState::Thinking;
  bool holds_first = false;
  bool holds_second = false;
  std::uint64_t meals_eaten = 0;
  int target_duration_ms = 0;
  int elapsed_ms = 0;
};

struct ForkSnapshot {
  std::size_t id = 0;      // 0-based index (displayed as F1..F9)
  int owner_id = -1;       // -1 when free, otherwise 0..kPhilosopherCount-1
  bool owner_eating = false;
};

struct SimulationSnapshot {
  std::array<PhilosopherSnapshot, kPhilosopherCount> philosophers{};
  std::array<ForkSnapshot, kPhilosopherCount> forks{};
  std::vector<std::string> recent_events;
  std::uint64_t total_meals = 0;
  int active_eaters = 0;
  int hungry_or_waiting = 0;
  int elapsed_seconds = 0;
};

class DiningSimulation {
 public:
  explicit DiningSimulation(bool plain_stdout_logs = false);
  ~DiningSimulation();

  DiningSimulation(const DiningSimulation&) = delete;
  DiningSimulation& operator=(const DiningSimulation&) = delete;

  void start();
  void request_stop();
  void wait();
  bool is_stopping() const;

  SimulationSnapshot snapshot() const;

 private:
  struct PhilosopherRuntime {
    std::size_t id = 0;
    std::string name;
    std::size_t left_fork = 0;
    std::size_t right_fork = 0;
    std::size_t first_fork = 0;
    std::size_t second_fork = 0;
    bool reversed_order = false;
    PhilosopherState state = PhilosopherState::Thinking;
    bool holds_first = false;
    bool holds_second = false;
    std::uint64_t meals_eaten = 0;
    int target_duration_ms = 0;
    std::chrono::steady_clock::time_point state_started_at{};
  };

  void philosopher_loop(std::size_t id);
  bool sleep_interruptible(int duration_ms);
  void record_event_locked(const std::string& message);

  static int random_range(int min_val, int max_val);

  bool plain_stdout_logs_ = false;
  bool started_ = false;
  std::chrono::steady_clock::time_point started_at_{};

  std::array<std::mutex, kPhilosopherCount> fork_mutexes_{};
  std::array<std::thread, kPhilosopherCount> threads_{};

  mutable std::mutex state_mutex_;
  std::array<PhilosopherRuntime, kPhilosopherCount> philosophers_{};
  std::array<ForkSnapshot, kPhilosopherCount> forks_{};
  std::deque<std::string> recent_events_;
  std::uint64_t total_meals_ = 0;

  std::atomic<bool> stop_flag_{false};
  std::mutex stop_mutex_;
  std::condition_variable stop_cv_;
};

}  // namespace dining
