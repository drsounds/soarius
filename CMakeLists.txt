cmake_minimum_required(VERSION 3.22)
project(Soarius VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()
if(MSVC)
  # Nothing to install besides the plugin itself.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
  add_compile_options(/utf-8 /MP)
endif()

# --- The arpeggiator, which doesn't need a plugin host, and its tests ---

find_package(Threads REQUIRED)
add_library(soarius-core STATIC
  src/engine/Arpeggiator.cpp
  src/engine/Pattern.cpp
)
target_link_libraries(soarius-core PUBLIC Threads::Threads)
if(MSVC)
  target_compile_options(soarius-core PRIVATE /W4)
else()
  target_compile_options(soarius-core PRIVATE -Wall -Wextra)
endif()

enable_testing()
add_executable(engine-test tests/engine_test.cpp)
target_link_libraries(engine-test PRIVATE soarius-core)
add_test(NAME engine COMMAND engine-test)

# --- The plugin ---

option(SOARIUS_PLUGIN "Build the plugin, not only the arpeggiator and its tests" ON)
if(NOT SOARIUS_PLUGIN)
  return()
endif()

include(cmake/Dependencies.cmake)
set(IPLUG_DEPLOY_PLUGINS OFF CACHE BOOL "Copy built plugins to where hosts look for them")
include(${IPLUG2_DIR}/iPlug2.cmake)
find_package(iPlug2 REQUIRED)

iplug_add_plugin(${PROJECT_NAME}
  FORMATS APP VST3 CLAP
  SOURCES
    config.h
    resources/resource.h
    src/plugin/Params.cpp
    src/plugin/Soarius.cpp
    src/ui/Controls.cpp
    src/ui/Editor.cpp
    src/ui/Grid.cpp
  RESOURCES
    resources/fonts/BarlowCondensed-Medium.ttf
    resources/fonts/BarlowCondensed-SemiBold.ttf
  LINK soarius-core
)
# They share a name, so their import libraries would overwrite each other in a parallel build.
foreach(format vst3 clap)
  set_target_properties(${PROJECT_NAME}-${format} PROPERTIES ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib/${format})
endforeach()
if(NOT WIN32)
  # The app's windows and menu elsewhere, for working on the plugin there: those of an example do.
  foreach(file main.rc_mac_dlg main.rc_mac_menu)
    configure_file(${IPLUG2_DIR}/Examples/IPlugMidiEffect/resources/${file} ${CMAKE_BINARY_DIR}/app/resources/${file} COPYONLY)
  endforeach()
  target_include_directories(${PROJECT_NAME}-app PRIVATE ${CMAKE_BINARY_DIR}/app)
endif()

# Plays the built plugin as a DAW would.
add_executable(plugin-test tests/plugin_test.cpp)
target_include_directories(plugin-test SYSTEM PRIVATE ${sdks}/CLAP_SDK/include)
target_link_libraries(plugin-test PRIVATE ${CMAKE_DL_LIBS})
add_dependencies(plugin-test ${PROJECT_NAME}-clap)
add_test(NAME plugin COMMAND plugin-test "${CMAKE_BINARY_DIR}/out/${PROJECT_NAME}.clap")

# Uses its menus and settings with the mouse, so it needs a screen of its own: not a part of ctest.
if(WIN32)
  add_executable(menu-test tests/menu_test.cpp)
  target_include_directories(menu-test SYSTEM PRIVATE ${sdks}/CLAP_SDK/include)
endif()

# --- What is handed out: cmake --install <build> --prefix <folder> ---

install(DIRECTORY ${CMAKE_BINARY_DIR}/out/${PROJECT_NAME}.vst3 DESTINATION . USE_SOURCE_PERMISSIONS)
install(PROGRAMS ${CMAKE_BINARY_DIR}/out/${PROJECT_NAME}.clap DESTINATION .)
install(PROGRAMS $<TARGET_FILE:${PROJECT_NAME}-app> DESTINATION .)
install(FILES installer/README.txt DESTINATION .)
install(FILES LICENSE DESTINATION . RENAME LICENSE.txt)
install(FILES resources/licenses/THIRD-PARTY.txt DESTINATION licenses)
install(FILES resources/fonts/OFL.txt DESTINATION licenses RENAME BarlowCondensed.txt)
foreach(pair
    "iPlug2|${IPLUG2_DIR}/LICENSE.txt"
    "NanoVG|${IPLUG2_DIR}/Dependencies/IGraphics/NanoVG/LICENSE.txt"
    "NanoSVG|${IPLUG2_DIR}/Dependencies/IGraphics/NanoSVG/LICENSE.txt"
    "RtAudio|${IPLUG2_DIR}/Dependencies/IPlug/RTAudio/LICENSE"
    "VST3-SDK|${sdks}/VST3_SDK/pluginterfaces/LICENSE.txt"
    "CLAP|${sdks}/CLAP_SDK/LICENSE"
    "CLAP-helpers|${sdks}/CLAP_HELPERS/LICENSE")
  string(REPLACE "|" ";" pair "${pair}")
  list(GET pair 0 name)
  list(GET pair 1 file)
  install(FILES ${file} DESTINATION licenses RENAME ${name}.txt)
endforeach()
