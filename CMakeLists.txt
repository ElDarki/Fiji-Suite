# --- Detect if the plugin is build out of tree or not ---
if(CMAKE_PROJECT_NAME STREQUAL "obs-studio")
  set(BUILD_OUT_OF_TREE OFF)
else()
  set(BUILD_OUT_OF_TREE ON)
  cmake_minimum_required(VERSION 3.16...3.26)
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

# buildspec.json holds the version; the plugin manifest OBS reads has to say the same.
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/data/manifest.json" _manifest)
string(JSON _manifest_version GET "${_manifest}" version)
if(NOT _manifest_version STREQUAL "${_version}")
  message(FATAL_ERROR "data/manifest.json says version ${_manifest_version} but buildspec.json says ${_version}")
endif()

include(compilerconfig)
include(defaults)
include(helpers)

add_library(${PROJECT_NAME} MODULE)

if(BUILD_OUT_OF_TREE)
  find_package(libobs REQUIRED)
  find_package(obs-frontend-api REQUIRED)
  target_link_libraries(${PROJECT_NAME} PRIVATE OBS::obs-frontend-api)
else()
  target_link_libraries(${PROJECT_NAME} PRIVATE OBS::frontend-api)
endif()
target_link_libraries(${PROJECT_NAME} PRIVATE OBS::libobs)

find_package(Qt6 COMPONENTS Widgets Core Network)
if(BUILD_OUT_OF_TREE)
  if(OS_LINUX OR OS_FREEBSD OR OS_OPENBSD)
    find_package(Qt6 REQUIRED Gui)
  endif()
endif()
target_link_libraries(${PROJECT_NAME} PRIVATE Qt::Core Qt::Widgets Qt::Network)

# libcurl ships with OBS; the bot link uses its WebSocket client.
if(BUILD_OUT_OF_TREE)
  find_package(CURL REQUIRED)
endif()
target_link_libraries(${PROJECT_NAME} PRIVATE CURL::libcurl)
if(WIN32)
  target_link_libraries(${PROJECT_NAME} PRIVATE ws2_32)
endif()

if((OS_LINUX OR OS_FREEBSD OR OS_OPENBSD) AND Qt6_VERSION VERSION_LESS "6.9.0")
  find_package(Qt6 COMPONENTS GuiPrivate)
  target_link_libraries(${PROJECT_NAME} PRIVATE Qt::GuiPrivate)
endif()

target_compile_options(
${PROJECT_NAME} PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header
                                -Wno-comma>)
set_target_properties(${PROJECT_NAME} PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
set_target_properties(
${PROJECT_NAME}
PROPERTIES AUTOMOC ON
            AUTOUIC ON
            AUTORCC ON)

configure_file(${CMAKE_CURRENT_SOURCE_DIR}/src/version.h.in ${CMAKE_CURRENT_SOURCE_DIR}/src/version.h)
# Third-party headers kept as they come (obs-websocket's vendor API).
target_include_directories(${PROJECT_NAME} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/deps/obs-websocket-api)

if(OS_WINDOWS)
  configure_file(cmake/windows/resources/installer-Windows.iss.in "${CMAKE_CURRENT_BINARY_DIR}/installer-Windows.generated.iss")
endif()

target_sources(${PROJECT_NAME} PRIVATE
  src/app/plugin.cpp
  src/obs/component-source.c
  resources.qrc
  src/version.h)

target_sources(${PROJECT_NAME} PRIVATE
  src/view/canvas-dock.hpp
  src/view/canvas-dock.cpp
  src/app/canvas-docks.cpp
  src/app/canvas-docks.hpp
  src/view/canvas-clone-dock.cpp
  src/controller/clone-controller.cpp
  src/controller/clone-controller.hpp
  src/view/canvas-clone-dock.hpp
  src/view/multiview-dock.cpp
  src/view/multiview-dock.hpp
  src/view/scenes-dock.cpp
  src/view/scenes-dock.hpp
  src/view/sources-dock.cpp
  src/view/sources-dock.hpp)

target_sources(${PROJECT_NAME} PRIVATE)

target_sources(${PROJECT_NAME} PRIVATE
  src/view/config-dialog.cpp
  src/view/config-dialog.hpp
  src/view/ffmpeg-output-dialog.cpp
  src/view/ffmpeg-output-dialog.hpp
  src/view/name-dialog.cpp
  src/view/name-dialog.hpp
  src/view/record-output-dialog.cpp
  src/view/record-output-dialog.hpp
  src/view/stream-output-dialog.cpp
  src/view/stream-output-dialog.hpp)

# The MVC + State layers (CLAUDE.md).
set(FIJI_CORE_SOURCES
  src/bridge/bridge-acl.cpp
  src/bridge/bridge-acl.hpp
  src/bridge/catalogue.cpp
  src/bridge/catalogue.hpp
  src/bridge/envelope.cpp
  src/bridge/envelope.hpp
  src/controller/command-dispatcher.cpp
  src/controller/command-dispatcher.hpp
  src/controller/command.hpp
  src/controller/capture-controller.cpp
  src/controller/capture-controller.hpp
  src/controller/deck-controller.cpp
  src/controller/deck-controller.hpp
  src/controller/live-scenes-controller.cpp
  src/controller/live-scenes-controller.hpp
  src/controller/filters-controller.cpp
  src/controller/filters-controller.hpp
  src/controller/obs-command-handler.cpp
  src/controller/obs-command-handler.hpp
  src/controller/output-controller.cpp
  src/controller/reaction-controller.cpp
  src/controller/reaction-controller.hpp
  src/controller/output-controller.hpp
  src/controller/transitions-controller.cpp
  src/controller/transitions-controller.hpp
  src/controller/stats-controller.cpp
  src/controller/stats-controller.hpp
  src/controller/output-sequencer.cpp
  src/controller/output-sequencer.hpp
  src/controller/update-checker.cpp
  src/controller/update-checker.hpp
  src/model/deck-engine.cpp
  src/model/deck-engine.hpp
  src/model/deck-model.cpp
  src/model/deck-model.hpp
  src/model/data.cpp
  src/model/data.hpp
  src/model/display-fit.cpp
  src/model/display-fit.hpp
  src/model/encoding.cpp
  src/model/encoding.hpp
  src/model/hotkeys.hpp
  src/model/captures.cpp
  src/model/captures.hpp
  src/model/live-scenes.cpp
  src/model/live-scenes.hpp
  src/model/filters.cpp
  src/model/filters.hpp
  src/model/item-transform.cpp
  src/model/item-transform.hpp
  src/model/multiview.cpp
  src/model/multiview.hpp
  src/model/local-store.hpp
  src/model/obs-status.cpp
  src/model/obs-status.hpp
  src/model/output-info.cpp
  src/model/output-info.hpp
  src/model/output-sequence.cpp
  src/model/output-sequence.hpp
  src/model/output-targets.cpp
  src/model/output-targets.hpp
  src/model/property-form.cpp
  src/model/reaction-profile.cpp
  src/model/reaction-profile.hpp
  src/model/property-form.hpp
  src/model/output-stats.cpp
  src/model/output-stats.hpp
  src/model/release-version.cpp
  src/model/release-version.hpp
  src/model/stream-platforms.cpp
  src/model/stream-platforms.hpp
  src/model/theme-files.cpp
  src/model/theme-files.hpp
  src/model/web-files.cpp
  src/model/web-files.hpp
  src/model/transitions.cpp
  src/model/transitions.hpp
  src/obs/deck-port.hpp
  src/obs/filter-port.hpp
  src/obs/obs-api.hpp
  src/obs/output-port.hpp
  src/obs/capture-port.hpp
  src/obs/audio-level-port.hpp
  src/obs/scene-port.hpp
  src/obs/transition-port.hpp
  src/obs/stats-port.hpp
  src/obs/startable-port.hpp
  src/obs/update-port.hpp
  src/state/deck-keys.cpp
  src/state/deck-keys.hpp
  src/state/deck-toggles.cpp
  src/state/deck-toggles.hpp
  src/state/reaction-state.cpp
  src/state/reaction-state.hpp
  src/state/output-states.cpp
  src/state/output-states.hpp
  src/state/link-state.cpp
  src/state/link-state.hpp)
target_sources(${PROJECT_NAME} PRIVATE
  ${FIJI_CORE_SOURCES}
  src/bridge/bot-link.cpp
  src/bridge/bot-link.hpp
  src/bridge/deck-server.cpp
  src/bridge/deck-server.hpp
  src/bridge/link-transport.cpp
  src/bridge/link-transport.hpp
  src/obs/obs-data-store.cpp
  src/obs/obs-data-store.hpp
  src/obs/obs-deck-hotkeys.cpp
  src/obs/obs-deck-hotkeys.hpp
  src/obs/obs-deck-steps.cpp
  src/obs/obs-deck-steps.hpp
  src/obs/github-releases.cpp
  src/obs/update-installer.cpp
  src/obs/update-installer.hpp
  src/obs/github-releases.hpp
  src/obs/obs-filters.cpp
  src/obs/obs-filters.hpp
  src/obs/obs-look.cpp
  src/obs/obs-look.hpp
  src/obs/obs-icons.cpp
  src/obs/obs-icons.hpp
  src/controller/properties-controller.cpp
  src/controller/properties-controller.hpp
  src/controller/transform-controller.cpp
  src/controller/transform-controller.hpp
  src/controller/outputs-controller.cpp
  src/controller/outputs-controller.hpp
  src/controller/settings-controller.cpp
  src/controller/canvas-controller.cpp
  src/controller/canvas-controller.hpp
  src/controller/settings-controller.hpp
  src/obs/property-session.cpp
  src/obs/property-session.hpp
  src/obs/scene-selection.cpp
  src/obs/scene-selection.hpp
  src/obs/item-transformer.cpp
  src/obs/item-transformer.hpp
  src/obs/output-entry.cpp
  src/obs/output-entry.hpp
  src/obs/main-outputs.cpp
  src/obs/main-outputs.hpp
  src/obs/output-catalog.cpp
  src/obs/output-catalog.hpp
  src/obs/frontend-settings.cpp
  src/obs/frontend-settings.hpp
  src/obs/canvas-editor.cpp
  src/obs/obs-scene-items.cpp
  src/obs/canvas-scenes.cpp
  src/obs/canvas-clone.cpp
  src/obs/canvas-clone.hpp
  src/obs/followed-scenes.cpp
  src/obs/followed-scenes.hpp
  src/model/scenes.hpp
  src/obs/canvas-scenes.hpp
  src/obs/scene-undo.cpp
  src/obs/scene-undo.hpp
  src/obs/obs-scene-items.hpp
  src/model/scene-items.hpp
  src/model/canvas.hpp
  src/app/obs-picture.cpp
  src/app/projectors.cpp
  src/app/canvas-preview.cpp
  src/app/canvas-preview.hpp
  src/app/projectors.hpp
  src/app/obs-picture.hpp
  src/view/picture.cpp
  src/view/picture.hpp
  src/controller/multiview-controller.hpp
  src/obs/canvas-editor.hpp
  src/obs/settings-catalog.cpp
  src/obs/settings-catalog.hpp
  src/obs/ffmpeg-catalog.cpp
  src/obs/obs-hotkeys.cpp
  src/obs/obs-hotkeys.hpp
  src/obs/deck-server-settings.cpp
  src/obs/deck-server-settings.hpp
  src/obs/display.cpp
  src/obs/display.hpp
  src/obs/safe-areas.cpp
  src/obs/safe-areas.hpp
  src/obs/obs-captures.cpp
  src/obs/obs-audio-level.cpp
  src/obs/obs-audio-level.hpp
  src/app/reactive-image-source.cpp
  src/app/reactive-image-source.hpp
  src/obs/obs-captures.hpp
  src/obs/obs-live-scenes.cpp
  src/obs/obs-live-scenes.hpp
  src/obs/output-runner.cpp
  src/obs/output-runner.hpp
  src/obs/request-obs-api.cpp
  src/obs/request-obs-api.hpp
  src/obs/obs-transitions.cpp
  src/obs/obs-transitions.hpp
  src/view/text.cpp
  src/view/text.hpp
  src/view/icons.cpp
  src/view/icons.hpp
  src/view/property-form-widget.cpp
  src/view/property-form-widget.hpp
  src/view/properties-dock.cpp
  src/view/properties-dock.hpp
  src/view/transform-dock.cpp
  src/view/transform-dock.hpp
  src/view/output-widget.cpp
  src/view/output-widget.hpp
  src/view/output-dock.cpp
  src/view/output-dock.hpp
  src/view/display-widget.cpp
  src/view/display-widget.hpp
  src/app/obs-display-widget.cpp
  src/app/obs-display-widget.hpp
  src/app/deck-server.cpp
  src/app/deck-server.hpp
  src/view/restart-notice.cpp
  src/view/restart-notice.hpp
  src/view/transitions-dock.cpp
  src/view/transitions-dock.hpp
  src/view/filters-dock.cpp
  src/view/filters-dock.hpp
  src/obs/obs-stats.cpp
  src/obs/obs-stats.hpp
  src/view/stats-dock.cpp
  src/view/stats-dock.hpp
  src/view/update-offer.cpp
  src/view/update-offer.hpp
  src/view/capture-dock.cpp
  src/view/reaction-dock.cpp
  src/view/reaction-dock.hpp
  src/view/capture-dock.hpp
  src/view/live-scenes-dock.cpp
  src/view/live-scenes-dock.hpp)

target_sources(${PROJECT_NAME} PRIVATE
  src/app/fiji-events.hpp
  src/view/color.cpp
  src/view/event-filter.cpp
  src/app/obs-websocket.cpp
  src/view/widgets/accessible-alignment-cell.cpp
  src/view/widgets/accessible-alignment-selector.cpp
  src/view/widgets/alignment-selector.cpp
  src/view/widgets/double-slider.cpp
  src/view/widgets/focus-scroll-spinbox.cpp
  src/view/widgets/hotkey-edit.cpp
  src/view/widgets/locked-checkbox.cpp
  src/view/widgets/pixmap-label.cpp
  src/view/widgets/scene-list-widget-item.cpp
  src/view/widgets/slider-ignore-scroll.cpp
  src/view/source-tree.cpp
  src/view/item-menus.cpp
  src/view/sources-panel.cpp
  src/view/widgets/stream-key-input.cpp
  src/view/widgets/switching-splitter.cpp
  src/view/projector.cpp
  src/view/widgets/visibility-checkbox.cpp
  src/view/color.hpp
  src/view/event-filter.hpp
  src/view/widgets/accessible-alignment-cell.hpp
  src/view/widgets/accessible-alignment-selector.hpp
  src/view/widgets/alignment-selector.hpp
  src/view/widgets/double-slider.hpp
  src/view/widgets/focus-scroll-spinbox.hpp
  src/view/widgets/hotkey-edit.hpp
  src/view/widgets/locked-checkbox.hpp
  src/view/widgets/pixmap-label.hpp
  src/view/widgets/scene-list-widget-item.hpp
  src/view/widgets/slider-ignore-scroll.hpp
  src/view/source-tree.hpp
  src/view/item-menus.hpp
  src/view/sources-panel.hpp
  src/view/widgets/stream-key-input.hpp
  src/view/widgets/switching-splitter.hpp
  src/view/projector.hpp
  src/view/widgets/visibility-checkbox.hpp)

if(BUILD_OUT_OF_TREE)
	set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})
else()
	set_target_properties_obs(${PROJECT_NAME} PROPERTIES FOLDER "plugins/fiji" PREFIX "")
endif()

# Unit tests for the deck engine core, which depends on Qt Core only.
#   cmake --build build_x64 --config RelWithDebInfo --target decks-engine-test
if(BUILD_OUT_OF_TREE)
  add_executable(decks-engine-test tests/engine-test.cpp src/model/deck-engine.cpp)
  target_link_libraries(decks-engine-test PRIVATE Qt::Core)
  set_target_properties(decks-engine-test PROPERTIES EXCLUDE_FROM_ALL ON)

  # The MVC + State layers (CLAUDE.md) with Qt Core alone: every header compiles (fiji-arch-test), and the link
  # state machine, dispatcher and bridge ACL work against a fake ObsApi (fiji-core-test). Plus the include rules and
  # the bridge contract check. Build the test targets, then run them all:
  #   cmake --build build_x86_64 --target fiji-arch-test fiji-core-test decks-engine-test && ctest --test-dir build_x86_64
  add_executable(fiji-arch-test tests/arch-headers.cpp ${FIJI_CORE_SOURCES})
  target_link_libraries(fiji-arch-test PRIVATE Qt::Core)
  set_target_properties(fiji-arch-test PROPERTIES EXCLUDE_FROM_ALL ON AUTOMOC ON)
  add_executable(fiji-core-test tests/core-test.cpp ${FIJI_CORE_SOURCES})
  target_link_libraries(fiji-core-test PRIVATE Qt::Core)
  set_target_properties(fiji-core-test PROPERTIES EXCLUDE_FROM_ALL ON AUTOMOC ON)

  enable_testing()
  find_package(Python3 COMPONENTS Interpreter)
  add_test(NAME decks-engine COMMAND decks-engine-test)
  add_test(NAME architecture-headers COMMAND fiji-arch-test)
  add_test(NAME core COMMAND fiji-core-test)
  set_tests_properties(core PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
  if(Python3_Interpreter_FOUND)
    add_test(NAME architecture-rules COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-architecture.py)
    # the deck pages against Fiji-chan's style guide (tokens, no capitals, no confirm())
    add_test(NAME guidelines COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-guidelines.py)
    # Linux links a plugin even when one of its own functions is missing (Windows does not): catch it here.
    if(NOT WIN32 AND NOT APPLE)
      add_test(NAME undefined-symbols COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/check-undefined.py
                                              $<TARGET_FILE:${PROJECT_NAME}>)
    endif()
  endif()
endif()
