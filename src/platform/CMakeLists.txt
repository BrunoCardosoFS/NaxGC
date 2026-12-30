add_library(naxtv_platform_ws_core STATIC)
set_property(TARGET naxtv_platform_ws_core PROPERTY POSITION_INDEPENDENT_CODE ON)
target_sources(naxtv_platform_ws_core PRIVATE ws/ws_router.hpp ws/ws_router.cpp)
target_include_directories(naxtv_platform_ws_core PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_link_libraries(naxtv_platform_ws_core PUBLIC naxtv_common nlohmann_json::nlohmann_json)

if(ENABLE_QT)
  add_library(naxtv_platform_ui STATIC)
  set_property(TARGET naxtv_platform_ui PROPERTY POSITION_INDEPENDENT_CODE ON)
  set_target_properties(naxtv_platform_ui PROPERTIES AUTOMOC ON)
  target_sources(naxtv_platform_ui PRIVATE ui/collapsible_section.hpp ui/collapsible_section.cpp)
  target_include_directories(naxtv_platform_ui PUBLIC "${CMAKE_SOURCE_DIR}/src")
  target_link_libraries(naxtv_platform_ui PUBLIC naxtv_common Qt6::Core Qt6::Gui Qt6::Widgets)
  target_compile_options(
    naxtv_platform_ui
    PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
  )
endif()

add_library(naxtv_platform_obs STATIC)
set_property(TARGET naxtv_platform_obs PROPERTY POSITION_INDEPENDENT_CODE ON)
target_sources(
  naxtv_platform_obs
  PRIVATE
    module.hpp
    module_registry.hpp
    module_registry.cpp
    render/texrender_pool.hpp
    render/texrender_pool.cpp
    ws/obs_data_json.hpp
    ws/obs_data_json.cpp
    ws/vendor_host.hpp
    ws/vendor_host.cpp
)
target_include_directories(naxtv_platform_obs PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_include_directories(naxtv_platform_obs SYSTEM PUBLIC "${CMAKE_SOURCE_DIR}/third_party/obs-websocket")
target_link_libraries(
  naxtv_platform_obs
  PUBLIC naxtv_common naxtv_platform_ws_core OBS::libobs OBS::obs-frontend-api
)
