cmake_minimum_required(VERSION 3.20)
project(solace VERSION 3.2 LANGUAGES C CXX)

# Standards
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Options
option(SOLACE_USE_SYSTEM_SDL2 "Use system-installed SDL2 instead of FetchContent" ON)

# Dependencies
include(FetchContent)

# SDL2
if(SOLACE_USE_SYSTEM_SDL2)
    find_package(SDL2 REQUIRED)
else()
    FetchContent_Declare(
        SDL2
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG        release-2.30.12
        GIT_SHALLOW    TRUE
    )
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(SDL2)
endif()

# Dear ImGui
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.91.8
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(imgui)

# ImGui library
add_library(imgui_lib STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl2.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer2.cpp
)
target_include_directories(imgui_lib PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_compile_features(imgui_lib PUBLIC cxx_std_17)

if(SOLACE_USE_SYSTEM_SDL2)
    target_include_directories(imgui_lib PUBLIC ${SDL2_INCLUDE_DIRS})
else()
    target_link_libraries(imgui_lib PUBLIC SDL2::SDL2-static)
endif()

# Core emulator library (C)
set(SOLACE_CORE_SOURCES
    src/core/Z80.c
    src/core/Debug.c
    src/core/debugger.c
    src/core/scheduler.c
    src/core/solace.c
    src/core/audio.c
    src/core/vtape.c
    src/core/hexfile.c
    src/core/script.c
    src/core/srcdbg.c
    src/core/emt_traps.c
    src/core/charset_6574.c
    src/core/charset_6575.c
    src/core/charset_devanagri.c
    src/core/charset_dzonkha.c
    src/core/solos_rom_cpm.c
    src/core/vdisk_ns_cpm.c
    src/core/vdisk_nsdos_52dq.c
    src/core/vdisk_svdlib.c
    src/core/vdisk_svn.c
    src/core/vdisk_svnlib.c
    # vdisk_svh.c excluded - not compiled in original project, has structural issues
    # src/core/vdisk_svh.c
    # src/core/vdisk_svhlib.c
)

add_library(solace_core STATIC ${SOLACE_CORE_SOURCES})
target_include_directories(solace_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/include
)
target_compile_definitions(solace_core PRIVATE
    $<$<PLATFORM_ID:Windows>:_CRT_SECURE_NO_WARNINGS>
)

# Suppress warnings in legacy C code
if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(solace_core PRIVATE
        -Wno-implicit-function-declaration
        -Wno-incompatible-pointer-types
        -Wno-int-conversion
        -Wno-parentheses
        -Wno-dangling-else
        -Wno-unused-variable
        -Wno-unused-but-set-variable
        -Wno-pointer-sign
        -Wno-format
        -Wno-switch
        -Wno-implicit-int
    )
endif()

# Math library on Linux
if(UNIX AND NOT APPLE)
    target_link_libraries(solace_core PRIVATE m)
endif()

# Platform layer (C++)
set(SOLACE_PLATFORM_SOURCES
    src/platform/main.cpp
    src/platform/ui_screen.cpp
    src/platform/ui_keyboard.cpp
    src/platform/ui_audio.cpp
    src/platform/ui_debugger.cpp
    src/platform/ui_options.cpp
    src/platform/ui_tape.cpp
    src/platform/ui_disk.cpp
    src/platform/ui_toolbar.cpp
    src/platform/ui_settings.cpp
    src/platform/ui_filebrowser.cpp
    src/platform/host_funcs.cpp
)

# Executable
add_executable(solace ${SOLACE_PLATFORM_SOURCES})

target_include_directories(solace PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/include
)

target_link_libraries(solace PRIVATE
    solace_core
    imgui_lib
)

if(SOLACE_USE_SYSTEM_SDL2)
    target_link_libraries(solace PRIVATE ${SDL2_LIBRARIES})
    target_include_directories(solace PRIVATE ${SDL2_INCLUDE_DIRS})
else()
    target_link_libraries(solace PRIVATE SDL2::SDL2-static SDL2::SDL2main)
endif()

# macOS frameworks for SDL2
if(APPLE)
    target_link_libraries(solace PRIVATE
        "-framework Cocoa"
        "-framework IOKit"
        "-framework CoreVideo"
        "-framework CoreAudio"
        "-framework AudioToolbox"
        "-framework Carbon"
        "-framework ForceFeedback"
        "-framework GameController"
        "-framework CoreHaptics"
        "-framework Metal"
    )
endif()

# Copy resources to build output
add_custom_command(TARGET solace POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/resource
        $<TARGET_FILE_DIR:solace>/resource
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/ROMs
        $<TARGET_FILE_DIR:solace>/ROMs
    COMMENT "Copying resource/ and ROMs/ to build output"
)

# Headless test harness (no GUI dependencies -- no SDL2, no ImGui)
add_executable(solace_headless src/platform/main_headless.cpp)
target_include_directories(solace_headless PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/include
)
target_link_libraries(solace_headless PRIVATE solace_core)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(solace_headless PRIVATE -Wno-format)
endif()

# Copy resources for headless target too
add_custom_command(TARGET solace_headless POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/ROMs
        $<TARGET_FILE_DIR:solace_headless>/ROMs
    COMMENT "Copying ROMs/ to headless build output"
)

# Install
install(TARGETS solace solace_headless RUNTIME DESTINATION bin)
install(DIRECTORY resource/ DESTINATION share/solace/resource)
install(DIRECTORY ROMs/ DESTINATION share/solace/ROMs)
