# Builds InfiniSim with the firmware of this repository and adds the sources that InfiniSim doesn't know.
cmake_minimum_required(VERSION 3.16)
project(FocusPineTimeSimulator LANGUAGES C CXX)

set(InfiniTime_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../firmware" CACHE PATH "")
set(BUILD_RESOURCES OFF CACHE BOOL "")
add_subdirectory(InfiniSim)

target_sources(infinisim PRIVATE
  ${InfiniTime_DIR}/src/components/routine/Routine.cpp
  ${InfiniTime_DIR}/src/components/routine/RoutineController.cpp
  ${InfiniTime_DIR}/src/components/ble/RoutineService.cpp
)
target_compile_definitions(infinisim PRIVATE FOCUSPINETIME_SIMULATOR)
