add_library(naxtv_gc_core STATIC)
set_property(TARGET naxtv_gc_core PROPERTY POSITION_INDEPENDENT_CODE ON)
target_sources(
  naxtv_gc_core
  PRIVATE
    core/util/property_path.hpp
    core/manifest/manifest_types.hpp
    core/manifest/svg_inspector.hpp
    core/manifest/svg_inspector.cpp
    core/manifest/manifest_parser.hpp
    core/manifest/manifest_parser.cpp
    core/manifest/manifest_validator.hpp
    core/manifest/manifest_validator.cpp
    core/manifest/json_location.hpp
    core/manifest/json_location.cpp
    core/scene/scene.hpp
    core/scene/scene.cpp
    core/anim/interpolator.hpp
    core/anim/interpolator.cpp
    core/anim/track_evaluator.hpp
    core/anim/track_evaluator.cpp
    core/anim/clip_instance.hpp
    core/anim/clip_instance.cpp
    core/anim/action_scheduler.hpp
    core/anim/action_scheduler.cpp
    core/anim/animator.hpp
    core/anim/animator.cpp
    core/engine/engine_types.hpp
    core/engine/control_persistence.hpp
    core/engine/control_persistence.cpp
    core/engine/command_queue.hpp
    core/engine/command_queue.cpp
    core/engine/engine.hpp
    core/engine/engine.cpp
)
target_include_directories(naxtv_gc_core PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(naxtv_gc_core PUBLIC naxtv_common PRIVATE nlohmann_json::nlohmann_json)

if(ENABLE_QT)
  add_library(naxtv_gc_raster STATIC)
  set_property(TARGET naxtv_gc_raster PROPERTY POSITION_INDEPENDENT_CODE ON)
  target_sources(
    naxtv_gc_raster
    PRIVATE render/rasterizer_svg.hpp render/rasterizer_svg.cpp render/rasterizer_text.hpp render/rasterizer_text.cpp
  )
  target_include_directories(naxtv_gc_raster PUBLIC "${CMAKE_SOURCE_DIR}/src")
  target_link_libraries(naxtv_gc_raster PUBLIC naxtv_gc_core PRIVATE lunasvg Qt6::Core Qt6::Gui)
  target_compile_options(
    naxtv_gc_raster
    PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
  )

  add_library(naxtv_gc_ui_widgets STATIC)
  set_property(TARGET naxtv_gc_ui_widgets PROPERTY POSITION_INDEPENDENT_CODE ON)
  set_target_properties(naxtv_gc_ui_widgets PROPERTIES AUTOMOC ON)
  target_sources(naxtv_gc_ui_widgets PRIVATE ui/control_factory.hpp ui/control_factory.cpp)
  target_include_directories(naxtv_gc_ui_widgets PUBLIC "${CMAKE_SOURCE_DIR}/src")
  target_link_libraries(
    naxtv_gc_ui_widgets
    PUBLIC naxtv_gc_core naxtv_platform_ui Qt6::Core Qt6::Gui Qt6::Widgets
  )
  target_compile_options(
    naxtv_gc_ui_widgets
    PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
  )
endif()

add_library(naxtv_gc_ws_core STATIC)
set_property(TARGET naxtv_gc_ws_core PROPERTY POSITION_INDEPENDENT_CODE ON)
target_sources(naxtv_gc_ws_core PRIVATE ws/ws_protocol.hpp ws/ws_protocol.cpp)
target_include_directories(naxtv_gc_ws_core PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(naxtv_gc_ws_core PUBLIC naxtv_gc_core naxtv_platform_ws_core nlohmann_json::nlohmann_json)

if(_naxtv_use_pch)
  # gersemi: off
  target_precompile_headers(
    naxtv_gc_core
    PRIVATE
      <algorithm>
      <cmath>
      <cstdint>
      <filesystem>
      <memory>
      <optional>
      <string>
      <string_view>
      <unordered_map>
      <unordered_set>
      <variant>
      <vector>
  )
  if(ENABLE_QT)
    target_precompile_headers(
      naxtv_gc_ui_widgets
      PRIVATE
        <QHBoxLayout>
        <QLabel>
        <QPushButton>
        <QString>
        <QVBoxLayout>
        <QWidget>
    )
  endif()
  # gersemi: on
endif()

if(ENABLE_QT AND ENABLE_FRONTEND_API)
  add_library(naxtv_gc_obs STATIC)
  set_property(TARGET naxtv_gc_obs PROPERTY POSITION_INDEPENDENT_CODE ON)
  set_target_properties(naxtv_gc_obs PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON)
  target_sources(
    naxtv_gc_obs
    PRIVATE
      gc_module.hpp
      gc_module.cpp
      obs/gc_source.hpp
      obs/gc_source.cpp
      obs/settings.hpp
      obs/settings.cpp
      obs/hotkeys.hpp
      obs/hotkeys.cpp
      obs/source_registry.hpp
      obs/source_registry.cpp
      ui/instance_selector.hpp
      ui/instance_selector.cpp
      ui/dock.hpp
      ui/dock.cpp
      render/texture_cache.hpp
      render/texture_cache.cpp
      render/renderer.hpp
      render/renderer.cpp
      render/debug_overlay.hpp
      render/debug_overlay.cpp
      ws/gc_ws_bridge.hpp
      ws/gc_ws_bridge.cpp
  )
  target_include_directories(naxtv_gc_obs PUBLIC "${CMAKE_SOURCE_DIR}/src" PRIVATE "${CMAKE_BINARY_DIR}")
  target_link_libraries(
    naxtv_gc_obs
    PUBLIC
      naxtv_platform_obs
      naxtv_gc_core
      naxtv_gc_raster
      naxtv_gc_ui_widgets
      naxtv_gc_ws_core
      OBS::libobs
      OBS::obs-frontend-api
      Qt6::Core
      Qt6::Gui
      Qt6::Widgets
    PRIVATE lunasvg
  )
  target_compile_options(
    naxtv_gc_obs
    PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
  )
endif()
