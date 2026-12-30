#include <atomic>
#include <chrono>
#include <csignal>
#include <iostream>
#include <mutex>
#include <random>
#include <string>
#include <thread>

using namespace std;

namespace {
atomic_flag stop_requested{};

void handle_signal(int) {
  stop_requested.test_and_set(memory_order_relaxed);
}
}  // namespace

int myrand(int min, int max) {
  thread_local mt19937 rnd(random_device{}());
  return uniform_int_distribution<>(min, max)(rnd);
}

void phil(const string& name, mutex& ma, mutex& mb, mutex& mo) {
  while (!stop_requested.test(memory_order_relaxed)) {
    int duration = myrand(2000, 8000);
    {
      // Block { } limits scope of lock
      lock_guard<mutex> gmo(mo);
      cout << name << " thinks " << duration << "ms\n" << flush;
    }
    this_thread::sleep_for(chrono::milliseconds(duration));
    if (stop_requested.test(memory_order_relaxed)) {
      break;
    }
    {
      lock_guard<mutex> gmo(mo);
      cout << "\t\t" << name << " is hungry\n" << flush;
    }
    lock_guard<mutex> gma(ma);
    this_thread::sleep_for(chrono::milliseconds(myrand(2000, 8000)));
    lock_guard<mutex> gmb(mb);
    duration = myrand(2000, 8000);
    {
      lock_guard<mutex> gmo(mo);
      cout << "\t\t\t\t" << name << " eats " << duration << "ms\n" << flush;
    }
    this_thread::sleep_for(chrono::milliseconds(duration));
  }
}

int main() {
  signal(SIGINT, handle_signal);
  signal(SIGTERM, handle_signal);

  cout << "Dining Philosophers C++20 with Resource Hierarchy\n" << flush;
  // resources/chopsticks or forks used by each thread/philosopher
  mutex m1, m2, m3, m4, m5, m6, m7, m8, m9;

  mutex mo;
  // Philosophers (always lock lower-numbered mutex first to avoid deadlock)
  thread t1([&] { phil("Socrates", m1, m2, mo); });
  thread t2([&] { phil("Plato", m2, m3, mo); });
  thread t3([&] { phil("Aristotle", m3, m4, mo); });
  thread t4([&] { phil("Diogenes", m4, m5, mo); });
  thread t5([&] { phil("Heraclitus", m5, m6, mo); });
  thread t6([&] { phil("Marcus Aurelius", m6, m7, mo); });
  thread t7([&] { phil("Seneca", m7, m8, mo); });
  thread t8([&] { phil("Epictetus", m8, m9, mo); });
  thread t9([&] { phil("Thomas Aquinas", m1, m9, mo); });
  t1.join();
  t2.join();
  t3.join();
  t4.join();
  t5.join();
  t6.join();
  t7.join();
  t8.join();
  t9.join();

  return 0;
}
