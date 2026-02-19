cmake_minimum_required(VERSION 3.16)
project(ims_media_gateway LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(IMS_MGW_BUILD_TESTS "Build tests" OFF)
option(IMS_MGW_USE_LIBSRTP2 "Enable SRTP via libsrtp2 (optional)" OFF)

add_library(ims_mgw_lib
    src/common/clock.cpp
    src/common/config.cpp
    src/common/log.cpp
    src/common/net.cpp
    src/common/os.cpp
    src/common/thread.cpp
    src/common/telemetry.cpp
    src/control/mrfc_protocol.cpp
    src/core/bearer.cpp
    src/core/call_manager.cpp
    src/core/conference_manager.cpp
    src/core/mixer_engine.cpp
    src/core/resource_manager.cpp
    src/core/rtp_codec.cpp
    src/core/jitter_buffer.cpp
    src/core/media_router.cpp
    src/core/streaming_engine.cpp
    src/core/srtp_libsrtp2.cpp
    src/core/health_manager.cpp
    src/service/mgw_service.cpp
    src/control/tcp_mrfc_protocol.cpp
)

target_include_directories(ims_mgw_lib PUBLIC include)
target_compile_options(ims_mgw_lib PRIVATE -Wall -Wextra -Wpedantic)

if(IMS_MGW_USE_LIBSRTP2)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SRTP2 REQUIRED libsrtp2)
  target_compile_definitions(ims_mgw_lib PUBLIC IMS_USE_LIBSRTP2=1)
  target_include_directories(ims_mgw_lib PUBLIC ${SRTP2_INCLUDE_DIRS})
  target_link_directories(ims_mgw_lib PUBLIC ${SRTP2_LIBRARY_DIRS})
  target_link_libraries(ims_mgw_lib PUBLIC ${SRTP2_LIBRARIES})
endif()

add_executable(ims_mgw src/main.cpp)
target_link_libraries(ims_mgw PRIVATE ims_mgw_lib pthread)

set_target_properties(ims_mgw PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
)

add_executable(mrfc_send src/tools/mrfc_send.cpp)
target_link_libraries(mrfc_send PRIVATE pthread)
set_target_properties(mrfc_send PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

add_executable(rtp_endpoint_sim src/tools/rtp_endpoint_sim.cpp)
target_link_libraries(rtp_endpoint_sim PRIVATE ims_mgw_lib pthread)
set_target_properties(rtp_endpoint_sim PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

if(IMS_MGW_BUILD_TESTS)
  enable_testing()
  add_executable(test_basic tests/test_basic.cpp)
  target_link_libraries(test_basic PRIVATE ims_mgw_lib pthread)
  add_test(NAME basic COMMAND test_basic)
endif()
