cmake_minimum_required(VERSION 3.20)
project(meddesk_services LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
if(NOT MSVC)
  add_compile_options(-Wall -Wextra)
endif()

# Shared measurement contract and recording format. Header-only, portable.
add_library(meddesk_common INTERFACE)
target_include_directories(meddesk_common INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/common/include)

# Recording verifier: portable, builds on any host.
add_executable(md_dump recorder/md_dump.c)
target_link_libraries(md_dump PRIVATE meddesk_common)

# Unit tests of the portable parts: cmake --build <dir> && ctest --test-dir <dir>
enable_testing()
add_executable(test_json ${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/test_json.c gateway/json.c)
target_include_directories(test_json PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/gateway)
add_test(NAME json COMMAND test_json)
add_executable(test_mqtt ${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/test_mqtt.c adapters/common/mqtt.c)
target_include_directories(test_mqtt PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/adapters/common/include)
# The test is made of assertions, so they stay on in every build type.
target_compile_options(test_mqtt PRIVATE $<$<NOT:$<C_COMPILER_ID:MSVC>>:-UNDEBUG>)
add_test(NAME mqtt COMMAND test_mqtt)
# ECG 3 Click line parser, compiled from the adapter source itself.
add_executable(test_ecg ${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/test_ecg.c)
target_include_directories(test_ecg PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/common/include ${CMAKE_CURRENT_SOURCE_DIR}/adapters/common/include)
add_test(NAME ecg COMMAND test_ecg)
add_executable(test_spo2 ${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/test_spo2.c)
target_include_directories(test_spo2 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/common/include ${CMAKE_CURRENT_SOURCE_DIR}/adapters/common/include)
add_test(NAME spo2 COMMAND test_spo2)
# The ECG board's own "is this readable" check, compiled from the firmware header.
add_executable(test_ecg_check ${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/test_ecg_check.c)
if(NOT WIN32)
  target_link_libraries(test_ecg_check m)
endif()
add_test(NAME ecg_check COMMAND test_ecg_check)
add_executable(test_accel ${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/test_accel.c)
target_include_directories(test_accel PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/common/include ${CMAKE_CURRENT_SOURCE_DIR}/adapters/common/include)
if(NOT WIN32)
  target_link_libraries(test_accel m)
endif()
add_test(NAME accel COMMAND test_accel)
add_executable(test_catalog ${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/test_catalog.c recorder/catalog.c)
target_include_directories(test_catalog PRIVATE recorder bus/include)
target_compile_options(test_catalog PRIVATE $<$<NOT:$<C_COMPILER_ID:MSVC>>:-UNDEBUG>)
add_test(NAME catalog COMMAND test_catalog)

# Everything that uses QNX IPC is built only for QNX.
if(CMAKE_SYSTEM_NAME STREQUAL "QNX")
  # QNX declares its extensions only when this is defined alongside -std=c11.
  add_compile_definitions(_QNX_SOURCE)

  add_library(meddesk_bus STATIC bus/bus.c)
  target_include_directories(meddesk_bus PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/bus/include)
  target_link_libraries(meddesk_bus PUBLIC meddesk_common)

  add_library(meddesk_adapter STATIC adapters/common/adapter.c adapters/common/mqtt.c)
  target_include_directories(meddesk_adapter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/adapters/common/include)
  target_link_libraries(meddesk_adapter PUBLIC meddesk_bus socket)

  foreach(name ecg spo2 accel)
    add_executable(meddesk-adapter-${name} adapters/${name}/${name}.c)
    target_link_libraries(meddesk-adapter-${name} PRIVATE meddesk_adapter m)
  endforeach()

  add_executable(meddesk-recorder recorder/recorder.c recorder/hub.c recorder/catalog.c)
  target_link_libraries(meddesk-recorder PRIVATE meddesk_bus)

  add_executable(meddesk-gateway gateway/gateway.c gateway/feed.c gateway/json.c)
  target_link_libraries(meddesk-gateway PRIVATE meddesk_bus socket m)

  add_executable(meddesk-load load/load.c)

  add_executable(test_hub ${CMAKE_CURRENT_SOURCE_DIR}/../tests/unit/test_hub.c recorder/hub.c)
  target_include_directories(test_hub PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/recorder)
  target_link_libraries(test_hub PRIVATE meddesk_bus)
  add_test(NAME hub COMMAND test_hub)

  # Benchmark tool, not part of the product (not installed).
  add_executable(md_kill_loop ${CMAKE_CURRENT_SOURCE_DIR}/../tests/benchmarks/kill_loop.c)

  add_executable(meddesk-supervisor supervisor/supervisor.c)
  target_link_libraries(meddesk-supervisor PRIVATE meddesk_bus)
endif()
