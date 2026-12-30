cmake_minimum_required(VERSION 4.3)
# The version of the next release.
project(launcher VERSION 1.1.0 LANGUAGES C CXX RC)

set(CMAKE_CXX_EXTENSIONS OFF)
enable_testing()

function(launcher_target name)
    target_compile_features(${name} PRIVATE cxx_std_23)
    target_compile_options(${name} PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
    # For the glint.pdb of a release, which gives crashes their names and lines.
    target_compile_options(${name} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-gcodeview>)
    target_compile_definitions(${name} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _WIN32_WINNT=0x0A00)
endfunction()

# What to find and in which order, without anything of Windows or AppleUIKit.
add_library(launcher_core STATIC
    src/core/match.cpp src/core/history.cpp src/core/search.cpp src/core/store.cpp src/core/config.cpp
    src/core/hotkey.cpp src/core/calculator.cpp src/core/icon_store.cpp src/core/clips.cpp src/core/shown_text.cpp src/core/shown_path.cpp
    src/core/command_line.cpp src/core/pick_list.cpp src/core/log.cpp)
target_include_directories(launcher_core PUBLIC src)
launcher_target(launcher_core)

add_library(launcher_platform STATIC
    src/platform/windows_index.cpp src/platform/settings_pages.cpp src/platform/windows_text.cpp
    src/platform/windows_icons.cpp src/platform/windows_actions.cpp src/platform/windows_folders.cpp
    src/platform/windows_shortcut.cpp src/platform/windows_startup.cpp src/platform/windows_environment.cpp src/platform/windows_desktop.cpp
    src/platform/windows_program.cpp src/platform/windows_preview.cpp src/platform/windows_files.cpp
    src/platform/windows_names.cpp src/platform/windows_winrt.cpp src/platform/windows_web.cpp src/platform/windows_database.cpp
    src/platform/windows_media.cpp src/platform/windows_audio.cpp src/platform/windows_screen.cpp src/platform/windows_apps.cpp
    src/platform/control_panel.cpp src/platform/windows_clipboard.cpp src/platform/windows_command.cpp
    src/platform/windows_autostart.cpp)
target_link_libraries(launcher_platform PUBLIC launcher_core PRIVATE ole32 shell32 shlwapi propsys uuid user32 gdi32 advapi32
    dwmapi winhttp winsqlite3 runtimeobject msi windowscodecs cabinet userenv crypt32 version taskschd)
launcher_target(launcher_platform)
set_source_files_properties(src/platform/windows_winrt.cpp src/platform/windows_media.cpp
    src/platform/windows_screen.cpp src/platform/windows_apps.cpp src/platform/windows_autostart.cpp PROPERTIES COMPILE_OPTIONS "-w") # Windows' headers
target_compile_options(launcher_platform PRIVATE -Wno-language-extension-token) # __uuidof

include(cmake/LuaJIT.cmake)
add_library(launcher_lua STATIC 
    src/lua/state.cpp src/lua/config_file.cpp src/lua/extension_host.cpp src/lua/extension_api.cpp src/lua/api_system.cpp
    src/lua/api_waiting.cpp src/lua/json.cpp src/lua/flow_import.cpp)
target_link_libraries(launcher_lua PUBLIC launcher_core luajit PRIVATE launcher_platform ole32)
launcher_target(launcher_lua)

# What the panel shows and does, without AppleUIKit.
add_library(launcher_app STATIC src/app/session.cpp src/app/session_rows.cpp src/app/session_settings.cpp src/app/pick.cpp src/app/update.cpp)
target_link_libraries(launcher_app PUBLIC launcher_lua launcher_platform PRIVATE ole32 bcrypt)
launcher_target(launcher_app)

# Put there by dev.ps1.
set(LAUNCHER_AUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/build/aui-head")
# The SF Symbols the panel draws, added to AppleUIKit's symbol catalog.
set(AUI_APP_SYMBOL_LISTS "${CMAKE_CURRENT_SOURCE_DIR}/symbols.txt" CACHE STRING "" FORCE)
add_subdirectory("${LAUNCHER_AUI_DIR}" AppleUIKit EXCLUDE_FROM_ALL)

add_executable(launcher src/app/main.cpp src/app/panel.cpp src/app/panel_model.cpp src/app/pictures.cpp src/app/row_files.cpp
    src/app/colors.cpp src/app/keys.cpp src/app/aui_log.cpp src/app/log_page.cpp
    src/app/settings_window.cpp src/app/glint.rc)
target_link_libraries(launcher PRIVATE launcher_app AppleUIKit::AppleUIKit AppleUIKit::Syntax)
target_link_options(launcher PRIVATE -Wl,/SUBSYSTEM:WINDOWS -Wl,/ENTRY:mainCRTStartup)
# Without the folder of this PC in the program, which names its PDB.
target_link_options(launcher PRIVATE -Wl,/DEBUG,/OPT:REF,/OPT:ICF,/PDBALTPATH:glint.pdb)
launcher_target(launcher)
set_target_properties(launcher PROPERTIES OUTPUT_NAME glint)
set_source_files_properties(src/app/glint.rc PROPERTIES COMPILE_DEFINITIONS
    "GLINT_VERSION=${PROJECT_VERSION_MAJOR},${PROJECT_VERSION_MINOR},${PROJECT_VERSION_PATCH},0")
set(LAUNCHER_BUILD_INFO "${CMAKE_CURRENT_BINARY_DIR}/generated/BuildInfo.h")
add_custom_target(launcher_build_info
    COMMAND "${CMAKE_COMMAND}" "-DREPO=${CMAKE_CURRENT_SOURCE_DIR}" "-DAUI_DIR=${LAUNCHER_AUI_DIR}"
        "-DVERSION=${PROJECT_VERSION}" "-DOUT=${LAUNCHER_BUILD_INFO}" -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/BuildInfo.cmake"
    BYPRODUCTS "${LAUNCHER_BUILD_INFO}"
    VERBATIM)
add_dependencies(launcher launcher_build_info)
target_include_directories(launcher PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
set_source_files_properties(src/app/glint.rc PROPERTIES OBJECT_DEPENDS "${LAUNCHER_BUILD_INFO}")

# The extensions that come with the launcher, beside it. Anew each time, so one that was taken out goes there too.
add_custom_target(launcher_extensions ALL
    COMMAND "${CMAKE_COMMAND}" -E rm -rf "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/extensions"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/extensions" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/extensions")

function(launcher_test_program name)
    add_executable(launcher-${name}-tests tests/${name}_tests.cpp)
    target_link_libraries(launcher-${name}-tests PRIVATE ${ARGN})
    launcher_target(launcher-${name}-tests)
    set_target_properties(launcher-${name}-tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/tests")
endfunction()

launcher_test_program(core launcher_core)
launcher_test_program(app launcher_app ole32 gdi32)

target_compile_options(launcher-app-tests PRIVATE -Wno-language-extension-token) # __uuidof
target_compile_definitions(launcher-app-tests PRIVATE LAUNCHER_EXTENSIONS="${CMAKE_CURRENT_SOURCE_DIR}/extensions")

add_test(NAME core COMMAND launcher-core-tests)
set_tests_properties(core PROPERTIES TIMEOUT 20)
# Each part in a process of its own, so ctest runs them at the same time.
foreach(part config environment limit extensions pills waiting session opening ranking nofiles pages keys options bundled define files names command database processes audio apps autostart update kill folder windows clipboard loan start handover pick)
    add_test(NAME ${part} COMMAND launcher-app-tests ${part})
    set_tests_properties(${part} PROPERTIES TIMEOUT 20)
endforeach()
# Without rights of an administrator all window stations made here are the same one, and so is its clipboard.
set_tests_properties(clipboard loan PROPERTIES RESOURCE_LOCK clipboard)
# It measures one busy thread, which needs a processor for itself: a PC with few has none left beside the others.
set_tests_properties(processes PROPERTIES RUN_SERIAL TRUE)
