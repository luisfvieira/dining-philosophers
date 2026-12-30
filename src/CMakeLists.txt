cmake_minimum_required(VERSION 3.10)
project(philosophers LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

add_executable(philosophers
  philosophers.cpp
  simulation.cpp
  tui.cpp
)
target_link_libraries(philosophers PRIVATE Threads::Threads)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(philosophers PRIVATE -Wall -Wextra)
endif()
