cmake_minimum_required(VERSION 3.15)

project(HcEngine
        VERSION 1.0
        LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Fail at link time for unresolved symbols.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_link_options("LINKER:--no-undefined" "LINKER:-z,defs")
endif()

# ---------------------------------------------------------------------------
# HamClock engine (web-only build), compiled straight from ../../ESPHamClock.
# Source lists are read from HamClock's own Makefiles so this stays in sync.
# ---------------------------------------------------------------------------
get_filename_component(HC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../ESPHamClock" ABSOLUTE)
if(NOT EXISTS "${HC_DIR}/Makefile")
  message(FATAL_ERROR "HamClock sources not found at ${HC_DIR}")
endif()

# hc_makefile_sources(<makefile> <variable> <out>): expand "VAR = a.o b.o \" lists into
# existing .cpp/.c paths next to the Makefile.
function(hc_makefile_sources makefile var out)
  file(READ "${makefile}" text)
  string(REGEX MATCH "\n${var}[ \t]*=[ \t]*([^\n]*\\\\\n)*[^\n]*" block "\n${text}")
  if(NOT block)
    message(FATAL_ERROR "${var} not found in ${makefile}")
  endif()
  string(REGEX REPLACE "^\n${var}[ \t]*=" "" block "${block}")
  string(REPLACE "\\\n" " " block "${block}")
  separate_arguments(items UNIX_COMMAND "${block}")
  get_filename_component(dir "${makefile}" DIRECTORY)
  set(result)
  foreach(item ${items})
    string(REGEX REPLACE "\\.(o|cpp|c)$" "" stem "${item}")
    if(EXISTS "${dir}/${stem}.cpp")
      list(APPEND result "${dir}/${stem}.cpp")
    elseif(EXISTS "${dir}/${stem}.c")
      list(APPEND result "${dir}/${stem}.c")
    else()
      message(FATAL_ERROR "${makefile}: no source for ${item}")
    endif()
  endforeach()
  set(${out} ${result} PARENT_SCOPE)
endfunction()

hc_makefile_sources("${HC_DIR}/Makefile" OBJS HC_MAIN_SRCS)
hc_makefile_sources("${HC_DIR}/ArduinoLib/Makefile" OBJS HC_ARDUINO_SRCS)
hc_makefile_sources("${HC_DIR}/wsServer/Makefile" SRC HC_WS_SRCS)
hc_makefile_sources("${HC_DIR}/zlib-hc/Makefile" LIBOBJ HC_ZLIB_SRCS)
set(HC_ENGINE_SRCS ${HC_MAIN_SRCS} ${HC_ARDUINO_SRCS} ${HC_WS_SRCS} ${HC_ZLIB_SRCS})
list(LENGTH HC_ENGINE_SRCS HC_ENGINE_COUNT)
message(STATUS "HamClock engine: ${HC_ENGINE_COUNT} sources from ${HC_DIR}")

# ---------------------------------------------------------------------------
# Shared host library (no TurboModule autolink.map, so it exports __wrap_*
# and vega_engine_run to both HcEngine and libhcengine_<res>.so)
# ---------------------------------------------------------------------------
set(HOST_SOURCES
    kepler/engine/EngineHost.cpp
    kepler/engine/SysWraps.cpp
    kepler/engine/EngineLog.cpp
    kepler/engine/LanFilter.cpp
    kepler/engine/MdnsResponder.cpp
    kepler/engine/Settings.cpp
    kepler/engine/HttpFetch.cpp
    kepler/engine/PortPick.cpp
    kepler/engine/QrMatrix.cpp
    ${HC_DIR}/qrcodegen.cpp
)
set_source_files_properties(${HC_DIR}/qrcodegen.cpp PROPERTIES LANGUAGE CXX)

set(HC_WRAP_LINK_OPTIONS
    "LINKER:--wrap=exit"
    "LINKER:--wrap=fork"
    "LINKER:--wrap=bind"
    "LINKER:--wrap=accept"
    "LINKER:--wrap=close"
    "LINKER:--wrap=getrusage"
    "LINKER:--wrap=pthread_create"
    # Engine output to its own log, not the app's stdout/stderr; see kepler/engine/EngineLog.cpp.
    "LINKER:--wrap=dup2"
    "LINKER:--wrap=printf"
    "LINKER:--wrap=vprintf"
    "LINKER:--wrap=fprintf"
    "LINKER:--wrap=vfprintf"
    "LINKER:--wrap=fputs"
    "LINKER:--wrap=puts"
    "LINKER:--wrap=putchar"
    "LINKER:--wrap=fwrite"
    "LINKER:--wrap=fflush"
    "LINKER:--wrap=write")

add_library(hcengine_host SHARED ${HOST_SOURCES})
target_include_directories(hcengine_host PRIVATE ${HC_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/kepler/engine)
target_link_libraries(hcengine_host PRIVATE pthread m ${CMAKE_DL_LIBS})
target_link_options(hcengine_host PRIVATE ${HC_WRAP_LINK_OPTIONS})
install(TARGETS hcengine_host)

# ---------------------------------------------------------------------------
# Turbo Module (thin wrapper around hcengine_host)
# ---------------------------------------------------------------------------
set(HEADERS
  kepler/turbo-modules/generated/HcEngineSpec.h
  kepler/turbo-modules/HcEngine.h
  kepler/engine/EngineApi.h
  kepler/engine/EngineHost.h
  kepler/engine/FlatJson.h
  kepler/engine/HttpFetch.h
  kepler/engine/PortPick.h
)
set(SOURCES
    kepler/turbo-modules/generated/HcEngineSpec.cpp
    kepler/turbo-modules/HcEngine.cpp
    kepler/AutoLinkInit.cpp
)

find_package(turbomoduleAPI CONFIG REQUIRED)

kepler_add_turbo_module_library(HcEngine SHARED ${HEADERS} ${SOURCES})

target_link_libraries(HcEngine PRIVATE hcengine_host pthread m)

install(TARGETS HcEngine)

# ---------------------------------------------------------------------------
# HamClock engine shared libraries, one per selectable resolution.
# ---------------------------------------------------------------------------
set(HC_PER_RES_SRCS
    ${HC_ENGINE_SRCS}
    kepler/engine/EngineEntry.cpp
    kepler/engine/NvSeed.cpp
    kepler/engine/FirstRunPresets.cpp
    kepler/engine/VirtualMac.cpp)
set_source_files_properties(${HC_ENGINE_SRCS} PROPERTIES LANGUAGE CXX)

foreach(HC_RES 1600x960 2400x1440 3200x1920)
  set(HC_RES_TARGET "hcengine_${HC_RES}")
  add_library(${HC_RES_TARGET} SHARED ${HC_PER_RES_SRCS})
  target_include_directories(${HC_RES_TARGET} PRIVATE
      ${HC_DIR} ${HC_DIR}/ArduinoLib ${HC_DIR}/wsServer/include ${HC_DIR}/zlib-hc
      ${CMAKE_CURRENT_SOURCE_DIR}/kepler/engine)
  target_compile_definitions(${HC_RES_TARGET} PRIVATE
      _WEB_ONLY "_CLOCK_${HC_RES}"
      NO_UPGRADE
      NO_SYSTEM_CONTROLS
      _IS_VEGA)
  target_compile_options(${HC_RES_TARGET} PRIVATE -w -pthread)
  set_target_properties(${HC_RES_TARGET} PROPERTIES
      POSITION_INDEPENDENT_CODE ON
      CXX_VISIBILITY_PRESET hidden
      VISIBILITY_INLINES_HIDDEN ON)
  target_link_libraries(${HC_RES_TARGET} PRIVATE hcengine_host pthread m)
  target_link_options(${HC_RES_TARGET} PRIVATE
      ${HC_WRAP_LINK_OPTIONS}
      "LINKER:--wrap=_ZN4WiFi10macAddressEv")
  install(TARGETS ${HC_RES_TARGET})
endforeach()
