cmake_minimum_required(VERSION 3.20)
project(GameVisualControl VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(gvc_core
    src/core/settings.cpp
)
target_include_directories(gvc_core PUBLIC src)

if(WIN32)
    add_executable(GameVisualControl WIN32 src/app/main.cpp)
    target_link_libraries(GameVisualControl PRIVATE gvc_core)
    target_compile_definitions(GameVisualControl PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
else()
    message(STATUS "The interactive application is Windows-only; building core library only.")
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(gvc_core_tests tests/settings_tests.cpp)
    target_link_libraries(gvc_core_tests PRIVATE gvc_core)
    add_test(NAME gvc_core_tests COMMAND gvc_core_tests)
endif()
