# LuaJIT, built by its own script with Microsoft's compiler and linked into the program. The commit is the one HyprWin
# uses. LUAJIT_ENABLE_CHECKHOOK lets a time limit stop code that LuaJIT has compiled.
include_guard(GLOBAL)
include(FetchContent)

FetchContent_Declare(luajit
    URL https://codeload.github.com/LuaJIT/LuaJIT/tar.gz/c6ffc141a8762b41703f9287d63d93622a13dd8f
    URL_HASH SHA256=6e5fec07750add912e7c3eae0c194d24cd6d023714e1f04a0298a5b4819e4457
    DOWNLOAD_EXTRACT_TIMESTAMP OFF)
FetchContent_MakeAvailable(luajit)

cmake_path(SET vswhere NORMALIZE "$ENV{ProgramFiles\(x86\)}/Microsoft Visual Studio/Installer/vswhere.exe")
execute_process(COMMAND "${vswhere}" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64
    -property installationPath OUTPUT_VARIABLE visual_studio OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
cmake_path(SET vcvars NORMALIZE "${visual_studio}/VC/Auxiliary/Build/vcvars64.bat")
if(NOT EXISTS "${vcvars}")
    message(FATAL_ERROR "LuaJIT needs the Visual Studio C++ tools.")
endif()

set(luajit_library "${luajit_SOURCE_DIR}/src/lua51.lib")
file(TO_NATIVE_PATH "${vcvars}" vcvars)
file(CONFIGURE OUTPUT "${CMAKE_BINARY_DIR}/build-luajit.bat" CONTENT
"@call \"${vcvars}\" >nul || exit /b 1
@rem The script runs programs it has just built by name; some shells turn that off.
@set NoDefaultCurrentDirectoryInExePath=
@set CL=/DLUAJIT_ENABLE_CHECKHOOK
@cd /d \"%~1\"
@if exist lua51.lib del lua51.lib
@call msvcbuild.bat amalg static
@if not exist lua51.lib exit /b 1
")
add_custom_command(OUTPUT "${luajit_library}"
    COMMAND cmd /c "${CMAKE_BINARY_DIR}/build-luajit.bat" "${luajit_SOURCE_DIR}/src"
    DEPENDS "${CMAKE_BINARY_DIR}/build-luajit.bat"
    COMMENT "Building LuaJIT" VERBATIM)
add_custom_target(luajit_build DEPENDS "${luajit_library}")
add_library(luajit INTERFACE)
add_dependencies(luajit luajit_build)
target_include_directories(luajit SYSTEM INTERFACE "${luajit_SOURCE_DIR}/src")
target_link_libraries(luajit INTERFACE "${luajit_library}")
