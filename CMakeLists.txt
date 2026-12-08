cmake_minimum_required(VERSION 3.21)
project(AS_MED_Qt VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Widgets Sql)
include(CTest)

add_library(med_core STATIC src/core.cpp src/core.hpp)
target_include_directories(med_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_features(med_core PUBLIC cxx_std_17)

add_executable(AS_MED WIN32
    src/main.cpp
    src/window.cpp src/window.hpp
    src/calculation_csv.cpp src/calculation_csv.hpp
    src/plot.cpp src/plot.hpp
    src/series_comparison.cpp src/series_comparison.hpp
    src/modeling_service.cpp src/modeling_service.hpp
    src/storage.cpp src/storage.hpp
)
target_link_libraries(AS_MED PRIVATE med_core Qt6::Widgets Qt6::Sql)
set_target_properties(AS_MED PROPERTIES OUTPUT_NAME "AS_MED")

if(BUILD_TESTING)
  add_executable(med_core_tests tests/core_tests.cpp)
  target_link_libraries(med_core_tests PRIVATE med_core)
  add_test(NAME med_core_tests COMMAND med_core_tests)
endif()

install(TARGETS AS_MED RUNTIME DESTINATION .)
install(DIRECTORY examples/ DESTINATION examples)
