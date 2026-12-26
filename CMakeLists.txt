cmake_minimum_required(VERSION 3.19)

file(READ "${CMAKE_SOURCE_DIR}/VERSION" VER_RAW)
string(STRIP ${VER_RAW} HYPRTOOLKIT_VERSION)

add_compile_definitions(HYPRTOOLKIT_VERSION="${HYPRTOOLKIT_VERSION}")

project(
  hyprtoolkit
  VERSION ${HYPRTOOLKIT_VERSION}
  DESCRIPTION "A modern C++ Wayland-native GUI toolkit")

include(CTest)
include(CheckIncludeFile)
include(GNUInstallDirs)

set(PREFIX ${CMAKE_INSTALL_PREFIX})
set(INCLUDE ${CMAKE_INSTALL_FULL_INCLUDEDIR})
set(LIBDIR ${CMAKE_INSTALL_FULL_LIBDIR})

find_package(PkgConfig REQUIRED)
find_package(OpenGL REQUIRED COMPONENTS "GLES3")
find_package(hyprwayland-scanner 0.4.0 REQUIRED)

set(AQUAMARINE_MINIMUM_VERSION 0.10.0)
set(HYPRLANG_MINIMUM_VERSION 0.6.0)
set(HYPRUTILS_MINIMUM_VERSION 0.14.2)
set(HYPRGRAPHICS_MINIMUM_VERSION 0.8.0)

# quotes and the spaces around '>=' in the list below are necessary for compability with pkg-config grama
set(PUBLIC_PKG_DEPS
    "aquamarine >= ${AQUAMARINE_MINIMUM_VERSION}"
    "hyprgraphics >= ${HYPRGRAPHICS_MINIMUM_VERSION}"
    "hyprutils >= ${HYPRUTILS_MINIMUM_VERSION}"
)
set(PRIVATE_PKG_DEPS
    wayland-client
    wayland-protocols
    egl
    "hyprlang >= ${HYPRLANG_MINIMUM_VERSION}"
    pixman-1
    libdrm
    gbm
    xkbcommon
    pango
    cairo
    pangocairo
    iniparser
    absl_flat_hash_map)

set(ALL_PKG_DEPS ${PUBLIC_PKG_DEPS} ${PRIVATE_PKG_DEPS})
set(HYPRTOOLKIT_PUBLIC_REQUIRES ${PUBLIC_PKG_DEPS})
set(HYPRTOOLKIT_PRIVATE_REQUIRES ${PRIVATE_PKG_DEPS})

pkg_check_modules(deps REQUIRED IMPORTED_TARGET ${ALL_PKG_DEPS})

set(CMAKE_CXX_STANDARD 23)
add_compile_options(-Wall -Wextra -Wno-unused-parameter -Wno-unused-value
                    -Wno-missing-field-initializers -Wpedantic)
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

if(CMAKE_BUILD_TYPE MATCHES Debug OR CMAKE_BUILD_TYPE MATCHES DEBUG)
  message(STATUS "Configuring hyprtoolkit in Debug")
  add_compile_definitions(HYPRTOOLKIT_DEBUG)
  set(BUILD_TESTING ON)
else()
  add_compile_options(-O3)
  message(STATUS "Configuring hyprtoolkit in Release")
  set(BUILD_TESTING OFF)
endif()

add_compile_definitions(HT_HIDDEN=public)

file(GLOB_RECURSE SRCFILES CONFIGURE_DEPENDS "src/*.cpp" "include/*.hpp")
file(GLOB_RECURSE PUBLIC_HEADERS CONFIGURE_DEPENDS "include/*.hpp")

execute_process(COMMAND ./scripts/generateShaderIncludes.sh
                WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})

add_library(hyprtoolkit SHARED ${SRCFILES})
target_include_directories(
  hyprtoolkit
  PUBLIC "./include"
  PRIVATE "./src" "./src/include" "./protocols" "${CMAKE_BINARY_DIR}")
set_target_properties(hyprtoolkit PROPERTIES VERSION ${HYPRTOOLKIT_VERSION}
                                              SOVERSION 9)
target_link_libraries(hyprtoolkit PUBLIC OpenGL::EGL OpenGL::OpenGL
                                         PkgConfig::deps)

# Bind our own calls to our own functions. Otherwise a host exporting a symbol
# with the same name (e.g. Hyprland's CShader::destroy()) would interpose it.
target_link_options(hyprtoolkit PRIVATE -Wl,-Bsymbolic-functions)

check_include_file("sys/inotify.h" HAS_INOTIFY)
pkg_check_modules(inotify IMPORTED_TARGET libinotify)
if(NOT HAS_INOTIFY AND inotify_FOUND)
  target_link_libraries(hyprtoolkit PUBLIC PkgConfig::inotify)
  list(APPEND HYPRTOOLKIT_PRIVATE_REQUIRES "libinotify")
endif()

# convert cmake list to pkg-config `Requires` string
string(REPLACE ";" ", " HYPRTOOLKIT_PUBLIC_REQUIRES "${HYPRTOOLKIT_PUBLIC_REQUIRES}")
string(REPLACE ";" ", " HYPRTOOLKIT_PRIVATE_REQUIRES "${HYPRTOOLKIT_PRIVATE_REQUIRES}")

# configure pkg-config after all actual dependencies have been determined,
# so that conditional dependencies can be correctly included.
configure_file(hyprtoolkit.pc.in hyprtoolkit.pc @ONLY)

# Protocols
pkg_get_variable(WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
message(STATUS "Found wayland-protocols at ${WAYLAND_PROTOCOLS_DIR}")
pkg_get_variable(WAYLAND_SCANNER_PKGDATA_DIR wayland-scanner pkgdatadir)
message(
  STATUS "Found wayland-scanner pkgdatadir at ${WAYLAND_SCANNER_PKGDATA_DIR}")

function(protocolNew protoPath protoName external)
  if(external)
    set(path ${CMAKE_SOURCE_DIR}/${protoPath})
  else()
    set(path ${WAYLAND_PROTOCOLS_DIR}/${protoPath})
  endif()
  add_custom_command(
    OUTPUT ${CMAKE_SOURCE_DIR}/protocols/${protoName}.cpp
           ${CMAKE_SOURCE_DIR}/protocols/${protoName}.hpp
    COMMAND hyprwayland-scanner --client ${path}/${protoName}.xml
            ${CMAKE_SOURCE_DIR}/protocols/
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
  target_sources(hyprtoolkit PRIVATE protocols/${protoName}.cpp
                                     protocols/${protoName}.hpp)
endfunction()
function(protocolWayland)
  add_custom_command(
    OUTPUT ${CMAKE_SOURCE_DIR}/protocols/wayland.cpp
           ${CMAKE_SOURCE_DIR}/protocols/wayland.hpp
    COMMAND
      hyprwayland-scanner --wayland-enums --client
      ${WAYLAND_SCANNER_PKGDATA_DIR}/wayland.xml ${CMAKE_SOURCE_DIR}/protocols/
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
  target_sources(hyprtoolkit PRIVATE protocols/wayland.cpp
                                     protocols/wayland.hpp)
endfunction()

protocolwayland()

protocolnew("stable/xdg-shell" "xdg-shell" false)
protocolnew("unstable/xdg-output" "xdg-output-unstable-v1" false)
protocolnew("stable/linux-dmabuf" "linux-dmabuf-v1" false)
protocolnew("staging/fractional-scale" "fractional-scale-v1" false)
protocolnew("stable/viewporter" "viewporter" false)
protocolnew("staging/cursor-shape" "cursor-shape-v1" false)
protocolnew("staging/ext-session-lock" "ext-session-lock-v1" false)
protocolnew("staging/ext-foreign-toplevel-list" "ext-foreign-toplevel-list-v1" false) # unused, referenced by ext-image-capture-source
protocolnew("staging/ext-image-capture-source" "ext-image-capture-source-v1" false)
protocolnew("staging/ext-image-copy-capture" "ext-image-copy-capture-v1" false)
protocolnew("stable/tablet" "tablet-v2" false)
protocolnew("unstable/text-input" "text-input-unstable-v3" false)
protocolnew("staging/linux-drm-syncobj" "linux-drm-syncobj-v1" false)
protocolnew("protocols" "wlr-layer-shell-unstable-v1" true)
protocolnew("unstable/keyboard-shortcuts-inhibit" "keyboard-shortcuts-inhibit-unstable-v1" false)
protocolnew("unstable/xdg-decoration" "xdg-decoration-unstable-v1" false)
protocolnew("staging/ext-idle-notify" "ext-idle-notify-v1" false)
protocolnew("unstable/idle-inhibit" "idle-inhibit-unstable-v1" false)
protocolnew("protocols" "wlr-foreign-toplevel-management-unstable-v1" true)

# Tests
if(BUILD_TESTING)
  enable_testing()

  # test apps
  add_custom_target(tests)

  add_executable(simpleWindow "tests/SimpleWindow.cpp")
  target_link_libraries(simpleWindow PRIVATE PkgConfig::deps hyprtoolkit)
  add_dependencies(tests simpleWindow)

  add_executable(dialog "tests/Dialog.cpp")
  target_link_libraries(dialog PRIVATE PkgConfig::deps hyprtoolkit)
  add_dependencies(tests dialog)

  add_executable(controls "tests/Controls.cpp")
  target_link_libraries(controls PRIVATE PkgConfig::deps hyprtoolkit)
  add_dependencies(tests controls)

  add_executable(autosizeTest "tests/AutosizeTest.cpp")
  target_link_libraries(autosizeTest PRIVATE PkgConfig::deps hyprtoolkit)
  add_dependencies(tests autosizeTest)

  add_executable(simpleSessionLock "tests/SimpleSessionLock.cpp")
  target_link_libraries(simpleSessionLock PRIVATE PkgConfig::deps hyprtoolkit)
  add_dependencies(tests simpleSessionLock)

  add_executable(shortcutsInhibit "tests/ShortcutsInhibit.cpp")
  target_link_libraries(shortcutsInhibit PRIVATE PkgConfig::deps hyprtoolkit)
  add_dependencies(tests shortcutsInhibit)

  add_executable(accentButton "tests/AccentButton.cpp")
  target_link_libraries(accentButton PRIVATE PkgConfig::deps hyprtoolkit)
  add_dependencies(tests accentButton)

  add_executable(animations "tests/Animations.cpp")
  target_link_libraries(animations PRIVATE PkgConfig::deps hyprtoolkit)
  add_dependencies(tests animations)

  add_executable(simpleLayer "tests/SimpleLayer.cpp")
  target_link_libraries(simpleLayer PRIVATE PkgConfig::deps hyprtoolkit)
  add_dependencies(tests simpleLayer)

  add_executable(screenshot "tests/Screenshot.cpp")
  target_link_libraries(screenshot PRIVATE PkgConfig::deps hyprtoolkit)
  add_dependencies(tests screenshot)

  add_executable(dragAndDrop "tests/DragAndDrop.cpp")
  target_link_libraries(dragAndDrop PRIVATE PkgConfig::deps hyprtoolkit)
  add_dependencies(tests dragAndDrop)

  add_executable(animatedImage "tests/AnimatedImage.cpp")
  target_link_libraries(animatedImage PRIVATE PkgConfig::deps hyprtoolkit)
  target_compile_definitions(animatedImage PRIVATE ASSETS_DIR="${CMAKE_SOURCE_DIR}/tests/assets")
  add_dependencies(tests animatedImage)

  add_executable(textGrid "tests/TextGrid.cpp")
  target_link_libraries(textGrid PRIVATE PkgConfig::deps hyprtoolkit)
  add_dependencies(tests textGrid)

  add_executable(idle "tests/Idle.cpp")
  target_link_libraries(idle PRIVATE PkgConfig::deps hyprtoolkit)
  add_dependencies(tests idle)

  add_executable(foreignToplevels "tests/ForeignToplevels.cpp")
  target_link_libraries(foreignToplevels PRIVATE PkgConfig::deps hyprtoolkit)
  add_dependencies(tests foreignToplevels)

  add_executable(virtualListView "tests/VirtualListView.cpp")
  target_link_libraries(virtualListView PRIVATE PkgConfig::deps hyprtoolkit)
  add_dependencies(tests virtualListView)

  # GTest
  find_package(GTest CONFIG REQUIRED)
  include(GoogleTest)
  file(GLOB_RECURSE TESTFILES CONFIGURE_DEPENDS "tests/unit/*.cpp")
  add_executable(hyprtoolkit_tests ${TESTFILES})
  target_compile_options(hyprtoolkit_tests PRIVATE --coverage)
  target_link_options(hyprtoolkit_tests PRIVATE --coverage)
  target_include_directories(
    hyprtoolkit_tests
    PUBLIC "./include"
    PRIVATE "./src" "./src/include" "./protocols" "${CMAKE_BINARY_DIR}")
  target_link_libraries(
    hyprtoolkit_tests PRIVATE hyprtoolkit GTest::gtest_main OpenGL::EGL
                                     OpenGL::OpenGL PkgConfig::deps)

  gtest_discover_tests(hyprtoolkit_tests)

  add_executable(embeddedRendererTest "tests/EmbeddedRenderer.cpp")
  target_include_directories(embeddedRendererTest PRIVATE "./src" "./protocols")
  target_link_libraries(embeddedRendererTest PRIVATE hyprtoolkit GTest::gtest_main OpenGL::EGL OpenGL::OpenGL PkgConfig::deps)
  gtest_discover_tests(embeddedRendererTest)

  # Add coverage to hyprtoolkit
  target_compile_options(hyprtoolkit PRIVATE --coverage)
  target_link_options(hyprtoolkit PRIVATE --coverage)
endif()

# Installation
install(TARGETS hyprtoolkit)
install(DIRECTORY "include/hyprtoolkit" DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(FILES ${CMAKE_BINARY_DIR}/hyprtoolkit.pc
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
