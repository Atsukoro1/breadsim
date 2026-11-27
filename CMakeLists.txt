cmake_minimum_required(VERSION 3.20)
project(breadsim LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Lua reports errors and pauses programs by throwing; WebAssembly builds leave exceptions off unless asked.
if(EMSCRIPTEN)
  add_compile_options(-fwasm-exceptions)
  add_link_options(-fwasm-exceptions)
endif()

# Lua 5.4, the language microcontrollers on the bench are programmed in (MIT licence).
# Built as C++ so that its error handling uses exceptions, which unwind through our own code safely.
file(GLOB lua_sources third_party/lua/*.c)
add_library(lua STATIC ${lua_sources})
set_source_files_properties(${lua_sources} PROPERTIES LANGUAGE CXX)
target_include_directories(lua PUBLIC third_party/lua)
target_compile_options(lua PRIVATE -w)

add_library(bsim_core STATIC
  # solver: the equations and how they are solved
  core/src/solver/mna.cpp
  core/src/solver/simulator.cpp
  # devices: what each kind of component contributes to the equations
  core/src/devices/passives.cpp
  core/src/devices/switch.cpp
  core/src/devices/relay.cpp
  core/src/devices/regulator.cpp
  core/src/devices/sources.cpp
  core/src/devices/diode.cpp
  core/src/devices/bjt.cpp
  core/src/devices/fet.cpp
  core/src/devices/chips/chip.cpp       # the base for behavioural chips
  core/src/devices/chips/factory.cpp
  core/src/devices/chips/timer555.cpp
  core/src/devices/chips/gates.cpp
  core/src/devices/chips/counters.cpp
  core/src/devices/chips/registers.cpp
  core/src/devices/chips/decoders.cpp
  core/src/devices/chips/analog.cpp
  core/src/devices/chips/modules.cpp     # servo, ultrasonic sensor, character display and the other modules
  core/src/devices/chips/microcontroller.cpp
  # catalog: the parts that exist, and where their models come from
  core/src/catalog/catalog.cpp
  core/src/catalog/builtin_parts.cpp
  core/src/catalog/spice_models.cpp
  core/src/catalog/qucs_import.cpp
  # board: what is plugged in where, and the circuit that makes
  core/src/board/connectivity.cpp
  core/src/board/geometry.cpp
  core/src/board/part.cpp
  core/src/board/footprint.cpp
  core/src/board/board_circuit.cpp
  core/src/board/board_model.cpp
  core/src/board/storage.cpp
  core/src/board/examples.cpp
)
target_include_directories(bsim_core PUBLIC core/include)
target_link_libraries(bsim_core PRIVATE lua)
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

  add_executable(breadsim
    app/main.cpp
    app/app.cpp
    app/editor.cpp          # the tool in hand, the hotbar, selection, placing and dragging
    app/picking.cpp         # screen position -> hole or part
    app/scene.cpp           # the 3D picture of the bench
    app/flow.cpp            # the beads that show current
    app/part_pictures.cpp   # 3D pictures of parts for the hotbar and inventory
    app/hud.cpp             # status bar, notices, floating tags
    app/inventory.cpp
    app/inspector.cpp       # the selected part: properties, readings, actions
    app/toolbar.cpp         # the menu bar: menus, tools, the clock, the battery meter
    app/scope.cpp           # the oscilloscope and voltmeter
    app/code_editor.cpp     # the program editor for microcontrollers
    app/audio.cpp           # the bench's sound, out through the speakers
    app/bench_files.cpp     # libraries, the save slot, dropped files
    app/scripted.cpp        # the scripted play-through behind --screenshot
  )
  target_include_directories(breadsim PRIVATE app)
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
