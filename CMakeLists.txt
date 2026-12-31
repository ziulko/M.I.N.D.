cmake_minimum_required(VERSION 3.24)
project(M_I_N_D_)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)

add_library(heat_solver HeatSolver.cpp TransientHeat.cpp)
target_include_directories(heat_solver PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(heat_solver PUBLIC Threads::Threads)

add_executable(heat_benchmark benchmarks/HeatBenchmark.cpp)
target_link_libraries(heat_benchmark PRIVATE heat_solver)

add_executable(M_I_N_D_ main.cpp HeatModule.cpp HeatAnimationHtml.cpp)
target_link_libraries(M_I_N_D_ PRIVATE heat_solver Threads::Threads)

include(CTest)
if(BUILD_TESTING)
    add_executable(heat_solver_test tests/HeatSolverTest.cpp)
    target_link_libraries(heat_solver_test PRIVATE heat_solver)
    add_test(NAME heat_solver_analytical COMMAND heat_solver_test)
    add_executable(transient_heat_test tests/TransientHeatTest.cpp)
    target_link_libraries(transient_heat_test PRIVATE heat_solver)
    add_test(NAME heat_solver_transient COMMAND transient_heat_test)
endif()
