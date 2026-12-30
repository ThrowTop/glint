# Run at every build (the launcher_build_info target): writes BuildInfo.h with the version and the commits this build is
# made of. Only when they change, so nothing is built again without need.
#   -DREPO=<Glint> -DAUI_DIR=<AppleUIKit's snapshot; dev.ps1 writes its commit beside it> -DVERSION=<x.y.z> -DOUT=<header>
execute_process(COMMAND git -C "${REPO}" rev-parse --short=7 HEAD
    OUTPUT_VARIABLE glint OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
if(glint STREQUAL "")
    set(glint "unknown")
else()
    # aui.rev is written by the build itself, and that commit is told anyway.
    execute_process(COMMAND git -C "${REPO}" status --porcelain --untracked-files=no -- . ":!aui.rev"
        OUTPUT_VARIABLE changes OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(NOT changes STREQUAL "")
        string(APPEND glint "-dirty")
    endif()
endif()
set(aui "unknown")
if(EXISTS "${AUI_DIR}.rev")
    file(READ "${AUI_DIR}.rev" aui)
    string(STRIP "${aui}" aui)
    string(SUBSTRING "${aui}" 0 7 aui)
endif()

set(text "// Made by cmake/BuildInfo.cmake at every build.\n#define GLINT_COMMIT \"${glint}\"\n#define GLINT_AUI_COMMIT \"${aui}\"\n#define GLINT_VERSION_TEXT \"${VERSION}\"\n#define GLINT_BUILD_TEXT \"${VERSION} (${glint}, AppleUIKit ${aui})\"\n")
set(current "")
if(EXISTS "${OUT}")
    file(READ "${OUT}" current)
endif()
if(NOT current STREQUAL text)
    file(WRITE "${OUT}" "${text}")
endif()
