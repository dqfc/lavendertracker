cmake_minimum_required(VERSION 3.16)
project(LavenderTracker VERSION 1.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Debug or Release" FORCE)
endif()

# --- SDL2, for the sound output ----------------------------------------------
option(LAVENDER_FETCH_SDL "Download SDL2 and build it into the program, instead of using an installed one" OFF)
if(LAVENDER_FETCH_SDL)
  include(FetchContent)
  # Only the sound part is needed.
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  foreach(part TEST VIDEO RENDER JOYSTICK HAPTIC HIDAPI SENSOR POWER)
    set(SDL_${part} OFF CACHE BOOL "" FORCE)
  endforeach()
  set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
  set(SDL2_DISABLE_UNINSTALL ON CACHE BOOL "" FORCE)
  FetchContent_Declare(SDL2
    URL https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10.tar.gz
    URL_HASH SHA256=5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165)
  FetchContent_MakeAvailable(SDL2)
  set(SDL_LIB SDL2::SDL2-static)
else()
  find_package(SDL2 REQUIRED)
  if(TARGET SDL2::SDL2)
    set(SDL_LIB SDL2::SDL2)
  else()
    set(SDL_LIB ${SDL2_LIBRARIES})
  endif()
endif()

# --- Qt 6 or Qt 5.15, whichever is installed ---------------------------------
find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(MSVC)
  # The source files are UTF-8. M_PI is only defined on request.
  add_compile_options(/W3 /utf-8 /wd4244 /wd4267 /wd4305)
  add_compile_definitions(_USE_MATH_DEFINES NOMINMAX _CRT_SECURE_NO_WARNINGS)
else()
  add_compile_options(-Wall -Wextra)
endif()

# --- the engine: no windows, so tests and the exporter can use it alone ------
add_library(lavender_core STATIC
  src/core/song.cpp src/core/effects.cpp src/core/sample_ops.cpp
  src/core/starter_sounds.cpp src/core/demo_song.cpp
  src/engine/player.cpp
  src/io/lavender_format.cpp src/io/it_format.cpp src/io/other_formats.cpp src/io/wav.cpp
  src/io/recorded_sounds.cpp src/io/demo_songs.cpp
  resources/sounds/sounds_keys.qrc resources/sounds/sounds_strings.qrc
  resources/sounds/sounds_wind.qrc resources/sounds/sounds_percussion.qrc
  resources/songs/songs.qrc)
target_link_libraries(lavender_core PUBLIC Qt${QT_VERSION_MAJOR}::Core)
target_include_directories(lavender_core PUBLIC src)

# --- the program -------------------------------------------------------------
# Everything except main() is a library, so that the tests can open the window.
add_library(lavender_app STATIC
  src/engine/audio.cpp
  src/app/commands.cpp src/app/controls.cpp src/app/dialogs.cpp src/app/effect_chooser.cpp
  src/app/help.cpp src/app/helper_panel.cpp src/app/instrument_page.cpp
  src/app/instrument_panel.cpp src/app/main_window.cpp src/app/manual.cpp
  src/app/order_strip.cpp src/app/pattern_view.cpp src/app/piano_keys.cpp
  src/app/piano_widget.cpp src/app/session.cpp src/app/song_page.cpp
  src/app/sound_page.cpp src/app/theme.cpp src/app/tour.cpp src/app/tutorial.cpp
  src/app/wave_view.cpp)
target_include_directories(lavender_app PUBLIC ${SDL2_INCLUDE_DIRS})
target_link_libraries(lavender_app PUBLIC lavender_core Qt${QT_VERSION_MAJOR}::Widgets ${SDL_LIB})

add_executable(lavendertracker WIN32 src/app/main.cpp resources/lavender.qrc)
target_compile_definitions(lavendertracker PRIVATE LAVENDER_VERSION="${PROJECT_VERSION}")
target_link_libraries(lavendertracker PRIVATE lavender_app)
if(WIN32)
  # The icon and the details shown by the Explorer.
  configure_file(packaging/lavendertracker.rc.in lavendertracker.rc @ONLY)
  target_sources(lavendertracker PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/lavendertracker.rc)
endif()

include(GNUInstallDirs)
install(TARGETS lavendertracker RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} BUNDLE DESTINATION .)
if(UNIX AND NOT APPLE)
  install(FILES packaging/lavendertracker.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES packaging/lavendertracker.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
  install(FILES packaging/lavendertracker.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages)
  include(packaging/deb.cmake)
elseif(MSVC)
  # Puts the Visual C++ runtime next to the program, so that nothing else has to be installed.
  set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
  set(CMAKE_INSTALL_UCRT_LIBRARIES OFF)
  include(InstallRequiredSystemLibraries)
endif()

# --- tests: ctest --output-on-failure ----------------------------------------
option(LAVENDER_TESTS "Build the tests" ON)
find_package(Qt${QT_VERSION_MAJOR} QUIET COMPONENTS Test)
if(LAVENDER_TESTS AND TARGET Qt${QT_VERSION_MAJOR}::Test)
  enable_testing()
  add_executable(test_core tests/test_core.cpp)
  target_link_libraries(test_core PRIVATE lavender_core Qt${QT_VERSION_MAJOR}::Test)
  add_test(NAME core COMMAND test_core)
  add_executable(test_app tests/test_app.cpp resources/lavender.qrc)
  target_link_libraries(test_app PRIVATE lavender_app Qt${QT_VERSION_MAJOR}::Test)
  add_test(NAME app COMMAND test_app)
  set_tests_properties(app PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;SDL_AUDIODRIVER=dummy")
endif()
