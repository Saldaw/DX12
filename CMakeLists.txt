cmake_minimum_required(VERSION 3.16)
project(DX12Box LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(DX12Box WIN32
    src/main.cpp
    src/Window.cpp
    src/InputDevice.cpp
    src/GameTimer.cpp
    src/D3DApp.cpp
    src/D3DUtil.h
    src/Geometry.h
    src/Window.h
    src/InputDevice.h
    src/GameTimer.h
    src/D3DApp.h
)

target_compile_definitions(DX12Box PRIVATE UNICODE _UNICODE NOMINMAX)
target_link_libraries(DX12Box PRIVATE d3d12 dxgi d3dcompiler)

# Копируем шейдеры рядом с exe
add_custom_command(TARGET DX12Box POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/shaders $<TARGET_FILE_DIR:DX12Box>/Shaders)

# Офлайн-компиляция шейдеров в .cso через FXC (если найден).
# Если FXC не найден, приложение скомпилирует .hlsl во время запуска.
file(GLOB _kits "C:/Program Files (x86)/Windows Kits/10/bin/*/x64")
find_program(FXC_EXE fxc HINTS ${_kits})
if(FXC_EXE)
    message(STATUS "FXC: ${FXC_EXE}")
    set(SH_SRC ${CMAKE_SOURCE_DIR}/shaders/Phong.hlsl)
    set(SH_OUT $<TARGET_FILE_DIR:DX12Box>/Shaders)
    add_custom_command(TARGET DX12Box POST_BUILD
        COMMAND ${FXC_EXE} /nologo /T vs_5_1 /E VS /Zi /Od /Fo ${SH_OUT}/Phong_VS.cso ${SH_SRC}
        COMMAND ${FXC_EXE} /nologo /T ps_5_1 /E PS /Zi /Od /Fo ${SH_OUT}/Phong_PS.cso ${SH_SRC})
else()
    message(STATUS "FXC not found: shaders will be compiled at runtime")
endif()
