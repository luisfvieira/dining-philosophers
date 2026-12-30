#include "simulation.hpp"

#include <algorithm>
#include <iostream>
#include <random>
#include <sstream>

namespace dining {

namespace {

constexpr std::array<const char*, kPhilosopherCount> kPhilosopherNames = {
    "Socrates",
    "Plato",
    "Aristotle",
    "Diogenes",
    "Heraclitus",
    "Marcus Aurelius",
    "Seneca",
    "Epictetus",
    "Thomas Aquinas",
};

constexpr std::size_t kMaxRecentEvents = 6;

std::string fork_label(std::size_t fork_index) {
  return "F" + std::to_string(fork_index + 1);
}

}  // namespace

DiningSimulation::DiningSimulation(bool plain_stdout_logs)
    : plain_stdout_logs_(plain_stdout_logs) {
  const auto now = std::chrono::steady_clock::now();
  started_at_ = now;

  for (std::size_t i = 0; i < kPhilosopherCount; ++i) {
    const std::size_t left = i;
    const std::size_t right = (i + 1) % kPhilosopherCount;
    const std::size_t first = std::min(left, right);
    const std::size_t second = std::max(left, right);

    philosophers_[i] = PhilosopherRuntime{
        .id = i,
        .name = kPhilosopherNames[i],
        .left_fork = left,
        .right_fork = right,
        .first_fork = first,
        .second_fork = second,
        .reversed_order = (first != left),
        .state = PhilosopherState::Thinking,
        .holds_first = false,
        .holds_second = false,
        .meals_eaten = 0,
        .target_duration_ms = 0,
        .state_started_at = now,
    };

    forks_[i] = ForkSnapshot{
        .id = i,
        .owner_id = -1,
        .owner_eating = false,
    };
  }
}

DiningSimulation::~DiningSimulation() {
  request_stop();
  wait();
}

void DiningSimulation::start() {
  if (started_) {
    return;
  }
  started_ = true;
  started_at_ = std::chrono::steady_clock::now();

  if (plain_stdout_logs_) {
    std::cout << "Dining Philosophers C++20 with Resource Hierarchy\n"
              << std::flush;
  }

  for (std::size_t i = 0; i < kPhilosopherCount; ++i) {
    threads_[i] = std::thread(&DiningSimulation::philosopher_loop, this, i);
  }
}

void DiningSimulation::request_stop() {
  stop_flag_.store(true, std::memory_order_relaxed);
  stop_cv_.notify_all();
}

void DiningSimulation::wait() {
  for (auto& t : threads_) {
    if (t.joinable()) {
      t.join();
    }
  }
}

bool DiningSimulation::is_stopping() const {
  return stop_flag_.load(std::memory_order_relaxed);
}

int DiningSimulation::random_range(int min_val, int max_val) {
  thread_local std::mt19937 rng(std::random_device{}());
  return std::uniform_int_distribution<int>(min_val, max_val)(rng);
}

bool DiningSimulation::sleep_interruptible(int duration_ms) {
  std::unique_lock<std::mutex> lk(stop_mutex_);
  return !stop_cv_.wait_for(
      lk, std::chrono::milliseconds(duration_ms),
      [this] { return stop_flag_.load(std::memory_order_relaxed); });
}

void DiningSimulation::record_event_locked(const std::string& message) {
  recent_events_.push_back(message);
  while (recent_events_.size() > kMaxRecentEvents) {
    recent_events_.pop_front();
  }
}

void DiningSimulation::philosopher_loop(std::size_t id) {
  const std::string name = philosophers_[id].name;
  const std::size_t first = philosophers_[id].first_fork;
  const std::size_t second = philosophers_[id].second_fork;

  while (!is_stopping()) {
    // 1. Thinking
    const int think_ms = random_range(2000, 6500);
    {
      std::lock_guard<std::mutex> lk(state_mutex_);
      auto& p = philosophers_[id];
      p.state = PhilosopherState::Thinking;
      p.holds_first = false;
      p.holds_second = false;
      p.target_duration_ms = think_ms;
      p.state_started_at = std::chrono::steady_clock::now();

      if (plain_stdout_logs_) {
        std::cout << name << " thinks " << think_ms << "ms\n" << std::flush;
      }
    }

    if (!sleep_interruptible(think_ms)) {
      break;
    }

    // 2. Hungry — wants first (lower-numbered) fork
    {
      std::lock_guard<std::mutex> lk(state_mutex_);
      auto& p = philosophers_[id];
      p.state = PhilosopherState::Hungry;
      p.target_duration_ms = 0;
      p.state_started_at = std::chrono::steady_clock::now();
      record_event_locked(name + " is hungry (wants " + fork_label(first) +
                          " then " + fork_label(second) + ")");
      if (plain_stdout_logs_) {
        std::cout << "\t\t" << name << " is hungry\n" << std::flush;
      }
    }

    // Acquire lower-numbered fork first (Resource Hierarchy)
    std::unique_lock<std::mutex> first_lock(fork_mutexes_[first]);
    if (is_stopping()) {
      break;
    }

    const int reach_ms = random_range(1000, 2600);
    {
      std::lock_guard<std::mutex> lk(state_mutex_);
      auto& p = philosophers_[id];
      p.state = PhilosopherState::HoldingFirstFork;
      p.holds_first = true;
      p.target_duration_ms = reach_ms;
      p.state_started_at = std::chrono::steady_clock::now();
      forks_[first].owner_id = static_cast<int>(id);
      forks_[first].owner_eating = false;
      record_event_locked(name + " picked up " + fork_label(first) +
                          ", waiting for " + fork_label(second));
    }

    if (!sleep_interruptible(reach_ms)) {
      std::lock_guard<std::mutex> lk(state_mutex_);
      philosophers_[id].holds_first = false;
      forks_[first].owner_id = -1;
      forks_[first].owner_eating = false;
      break;
    }

    // Acquire higher-numbered fork second
    std::unique_lock<std::mutex> second_lock(fork_mutexes_[second]);
    if (is_stopping()) {
      std::lock_guard<std::mutex> lk(state_mutex_);
      philosophers_[id].holds_first = false;
      forks_[first].owner_id = -1;
      forks_[first].owner_eating = false;
      break;
    }

    // 3. Eating — holds both forks
    const int eat_ms = random_range(2000, 5500);
    {
      std::lock_guard<std::mutex> lk(state_mutex_);
      auto& p = philosophers_[id];
      p.state = PhilosopherState::Eating;
      p.holds_second = true;
      p.target_duration_ms = eat_ms;
      p.state_started_at = std::chrono::steady_clock::now();
      forks_[first].owner_id = static_cast<int>(id);
      forks_[first].owner_eating = true;
      forks_[second].owner_id = static_cast<int>(id);
      forks_[second].owner_eating = true;
      record_event_locked(name + " eats with " + fork_label(first) + " & " +
                          fork_label(second) + " (" + std::to_string(eat_ms) +
                          "ms)");
      if (plain_stdout_logs_) {
        std::cout << "\t\t\t\t" << name << " eats " << eat_ms << "ms\n"
                  << std::flush;
      }
    }

    const bool finished_meal = sleep_interruptible(eat_ms);

    // 4. Release forks & record completed meal
    {
      std::lock_guard<std::mutex> lk(state_mutex_);
      auto& p = philosophers_[id];
      p.holds_first = false;
      p.holds_second = false;
      if (finished_meal) {
        ++p.meals_eaten;
        ++total_meals_;
        record_event_locked(name + " put down " + fork_label(first) + " & " +
                            fork_label(second));
      }
      forks_[first].owner_id = -1;
      forks_[first].owner_eating = false;
      forks_[second].owner_id = -1;
      forks_[second].owner_eating = false;
    }
    // second_lock and first_lock automatically release here
  }
}

SimulationSnapshot DiningSimulation::snapshot() const {
  std::lock_guard<std::mutex> lk(state_mutex_);
  const auto now = std::chrono::steady_clock::now();

  SimulationSnapshot snap;
  snap.forks = forks_;
  snap.total_meals = total_meals_;
  snap.recent_events.assign(recent_events_.begin(), recent_events_.end());
  snap.elapsed_seconds = static_cast<int>(
      std::chrono::duration_cast<std::chrono::seconds>(now - started_at_)
          .count());

  for (std::size_t i = 0; i < kPhilosopherCount; ++i) {
    const auto& src = philosophers_[i];
    const int elapsed = static_cast<int>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            now - src.state_started_at)
            .count());

    snap.philosophers[i] = PhilosopherSnapshot{
        .id = src.id,
        .name = src.name,
        .left_fork = src.left_fork,
        .right_fork = src.right_fork,
        .first_fork = src.first_fork,
        .second_fork = src.second_fork,
        .reversed_order = src.reversed_order,
        .state = src.state,
        .holds_first = src.holds_first,
        .holds_second = src.holds_second,
        .meals_eaten = src.meals_eaten,
        .target_duration_ms = src.target_duration_ms,
        .elapsed_ms = std::max(0, elapsed),
    };

    if (src.state == PhilosopherState::Eating) {
      ++snap.active_eaters;
    } else if (src.state == PhilosopherState::Hungry ||
               src.state == PhilosopherState::HoldingFirstFork) {
      ++snap.hungry_or_waiting;
    }
  }

  return snap;
}

}  // namespace dining
