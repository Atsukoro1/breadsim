cmake_minimum_required(VERSION 3.20)
project(breadsim LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_library(bsim_core STATIC
  core/src/mna.cpp
  core/src/components.cpp
  core/src/simulator.cpp
  core/src/connectivity.cpp
  core/src/board_model.cpp
  core/src/catalog.cpp
  core/src/examples.cpp
  core/src/storage.cpp
)
target_include_directories(bsim_core PUBLIC core/include)
target_compile_options(bsim_core PRIVATE -Wall -Wextra -Wpedantic)

option(BSIM_BUILD_APP "Build the graphical app (downloads raylib)" ON)
if(BSIM_BUILD_APP)
  include(FetchContent)
  set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  if(EMSCRIPTEN)
    set(PLATFORM Web CACHE STRING "" FORCE)
  endif()
  FetchContent_Declare(raylib
    URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz)
  FetchContent_MakeAvailable(raylib)

  add_executable(breadsim app/main.cpp)
  target_link_libraries(breadsim PRIVATE bsim_core raylib)
  target_compile_options(breadsim PRIVATE -Wall -Wextra)
  if(EMSCRIPTEN)
    set(shell ${CMAKE_SOURCE_DIR}/app/shell.html)
    set_target_properties(breadsim PROPERTIES OUTPUT_NAME index SUFFIX .html LINK_DEPENDS ${shell})
    # The packager reads "@" as "source@destination", so one in the path must be doubled.
    string(REPLACE "@" "@@" assets "${CMAKE_SOURCE_DIR}/app/assets")
    target_link_options(breadsim PRIVATE -sUSE_GLFW=3 -sALLOW_MEMORY_GROWTH=1 --shell-file ${shell}
      --preload-file ${assets}@assets
      "-sDEFAULT_LIBRARY_FUNCS_TO_INCLUDE=$stringToNewUTF8,$UTF8ToString")
  else()
    add_custom_command(TARGET breadsim POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/app/assets $<TARGET_FILE_DIR:breadsim>/assets)
  endif()
endif()

enable_testing()
add_executable(bsim_tests tests/test_core.cpp)
target_link_libraries(bsim_tests PRIVATE bsim_core)
target_compile_definitions(bsim_tests PRIVATE BSIM_LIBRARY_DIR="${CMAKE_SOURCE_DIR}/app/assets/library")
if(EMSCRIPTEN)
  target_link_options(bsim_tests PRIVATE -sNODERAWFS=1)  # lets the tests read the library files under Node
endif()
add_test(NAME core COMMAND bsim_tests)
