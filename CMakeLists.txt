cmake_minimum_required(VERSION 3.25)
project(crashpay CXX)

# C++17 because Ubuntu builds libpqxx with it; the C++20 symbols are different.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra)

find_package(PkgConfig REQUIRED)
pkg_check_modules(PQXX REQUIRED IMPORTED_TARGET libpqxx)
find_package(nlohmann_json REQUIRED)
pkg_check_modules(HTTPLIB REQUIRED IMPORTED_TARGET cpp-httplib)
find_package(Threads REQUIRED)

add_library(common src/common/db.cpp src/common/http.cpp src/common/crash_points.cpp)
target_include_directories(common PUBLIC src)
target_link_libraries(common PUBLIC PkgConfig::PQXX nlohmann_json::nlohmann_json PkgConfig::HTTPLIB Threads::Threads)

add_library(simple src/simple/simple_payment.cpp)
target_link_libraries(simple PUBLIC common)

add_library(bank_a_core src/bank_a/payments.cpp src/bank_a/bank_b_link.cpp)
target_link_libraries(bank_a_core PUBLIC common)
add_executable(bank-a src/bank_a/main.cpp)
target_link_libraries(bank-a bank_a_core simple)

add_library(bank_b_core src/bank_b/transfers.cpp)
target_link_libraries(bank_b_core PUBLIC common)
add_executable(bank-b src/bank_b/main.cpp)
target_link_libraries(bank-b bank_b_core simple)

add_library(lab_core src/lab/lab.cpp src/lab/judge.cpp src/lab/scenario.cpp src/lab/faulty_link.cpp src/lab/command_line.cpp)
target_link_libraries(lab_core PUBLIC common)
add_executable(crash-lab src/lab/main.cpp)
target_link_libraries(crash-lab lab_core)

find_package(GTest REQUIRED)
add_executable(crashpay-tests tests/support.cpp tests/bank_a_test.cpp tests/bank_b_test.cpp tests/recovery_test.cpp tests/lab_test.cpp)
target_link_libraries(crashpay-tests bank_a_core bank_b_core lab_core GTest::gtest_main)
