cmake_minimum_required(VERSION 3.20)
project(GameVisualControl VERSION 0.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(WIN32)
    add_executable(GameVisualControl WIN32
        src/app/main.cpp
        src/core/settings.cpp
    )
    target_include_directories(GameVisualControl PRIVATE src)
    target_link_libraries(GameVisualControl PRIVATE comctl32 comdlg32)
    target_compile_definitions(GameVisualControl PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)

    # Independent D3D12 rendering component. A DX12 host still has to provide
    # swap-chain resources, queue synchronization and the supported game integration.
    add_library(gvc_dx12_backend STATIC src/graphics/dx12_color_pass.cpp)
    target_include_directories(gvc_dx12_backend PUBLIC src)
    target_link_libraries(gvc_dx12_backend PUBLIC d3d12 dxgi d3dcompiler)
    target_compile_definitions(gvc_dx12_backend PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
endif()

include(CTest)
if(BUILD_TESTING)
    add_library(gvc_core src/core/settings.cpp)
    target_include_directories(gvc_core PUBLIC src)
    add_executable(gvc_core_tests tests/settings_tests.cpp)
    target_link_libraries(gvc_core_tests PRIVATE gvc_core)
    add_test(NAME gvc_core_tests COMMAND gvc_core_tests)
endif()