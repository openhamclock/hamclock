cmake_minimum_required(VERSION 3.15)

project(HamClockWasm LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(HC_SIZE "800x480" CACHE STRING "HamClock display size (800x480, 1600x960, 2400x1440, 3200x1920)")
set(HC_VALID_SIZES 800x480 1600x960 2400x1440 3200x1920)
if(NOT HC_SIZE IN_LIST HC_VALID_SIZES)
  message(FATAL_ERROR "Invalid HC_SIZE='${HC_SIZE}'. Must be one of: ${HC_VALID_SIZES}")
endif()

# ---------------------------------------------------------------------------
# HamClock sources, read from ESPHamClock's own Makefiles so lists stay in sync.
# ---------------------------------------------------------------------------
get_filename_component(HC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../ESPHamClock" ABSOLUTE)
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
set(HC_SRCS ${HC_MAIN_SRCS} ${HC_ARDUINO_SRCS} ${HC_WS_SRCS} ${HC_ZLIB_SRCS})
# a page can't listen on a port: WiFiServer_wasm.cpp takes RESTful requests from devserver.py instead
list(REMOVE_ITEM HC_SRCS "${HC_DIR}/ArduinoLib/WiFiServer.cpp")
# nor open a UDP socket: WiFiUdp_wasm.cpp has devserver.py listen for the DX Cluster's UDP spots
list(REMOVE_ITEM HC_SRCS "${HC_DIR}/ArduinoLib/WiFiUdp.cpp")
list(LENGTH HC_SRCS HC_SRC_COUNT)
message(STATUS "HamClock Wasm (${HC_SIZE}): ${HC_SRC_COUNT} sources from ${HC_DIR}")

add_executable(hamclock
  ${HC_SRCS}
  "${CMAKE_CURRENT_SOURCE_DIR}/wasm_glue.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/WiFiClient_wasm.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/WiFiServer_wasm.cpp"
  "${CMAKE_CURRENT_SOURCE_DIR}/WiFiUdp_wasm.cpp")
set_source_files_properties(${HC_SRCS} PROPERTIES LANGUAGE CXX)

target_include_directories(hamclock PRIVATE
  "${HC_DIR}"
  "${HC_DIR}/ArduinoLib"
  "${HC_DIR}/wsServer/include"
  "${HC_DIR}/zlib-hc")

target_compile_definitions(hamclock PRIVATE
  _WEB_ONLY)

if(NOT HC_SIZE STREQUAL "800x480")
  target_compile_definitions(hamclock PRIVATE "_CLOCK_${HC_SIZE}")
endif()

target_compile_options(hamclock PRIVATE -O2 -g -Wall -pthread)

target_link_options(hamclock PRIVATE
  -pthread
  -Wno-pthreads-mem-growth
  -sPROXY_TO_PTHREAD
  -sPTHREAD_POOL_SIZE=16
  -sALLOW_MEMORY_GROWTH=1
  -sINITIAL_MEMORY=268435456
  -sSTACK_SIZE=8388608
  -sDEFAULT_PTHREAD_STACK_SIZE=2097152
  -sEXIT_RUNTIME=0
  -sINVOKE_RUN=0
  -lidbfs.js
  -sFETCH
  -sFETCH_SUPPORT_INDEXEDDB=0
  -sEXPORTED_RUNTIME_METHODS=FS,HEAPU8,UTF8ToString,stringToNewUTF8,callMain,ENV
  -sEXPORTED_FUNCTIONS=_main,_malloc,_free)

# Stage web assets alongside hamclock.js and hamclock.wasm so devserver.py and launcher.py
# can run directly from the build directory. A separate target that runs on every build, not a
# POST_BUILD step, so a change to index.html or devserver.py alone still reaches the build folder.
# hamclock.ico and hamclock.png are the page's tab icon, the same picture as the other versions'
# (favicon.cpp); Safari takes the PNG, which iPads and iPhones also use on a home screen.
add_custom_target(hamclock_web ALL
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${CMAKE_CURRENT_SOURCE_DIR}/index.html"
    "${CMAKE_CURRENT_SOURCE_DIR}/devserver.py"
    "${CMAKE_CURRENT_SOURCE_DIR}/windows/hamclock.ico"
    "${HC_DIR}/hamclock.png"
    "$<TARGET_FILE_DIR:hamclock>/"
  COMMENT "Staging index.html, devserver.py and the icons")
add_dependencies(hamclock_web hamclock)
