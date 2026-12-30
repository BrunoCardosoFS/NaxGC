cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" ON)
option(ENABLE_QT "Use Qt functionality" ON)
option(NAXTV_BUILD_TESTS "Build NaxTV unit tests" ON)
option(NAXTV_ENABLE_PCH "Enable precompiled headers for faster compilation" ON)
option(NAXTV_MODULE_GC "Build NaxTV GC (Character Generator) module" ON)
option(NAXTV_MODULE_LAYOUT "Build NaxTV Layout (Split-Screen) module" OFF)

include(compilerconfig)
include(defaults)
include(helpers)

if(MSVC)
  if(POLICY CMP0141)
    cmake_policy(SET CMP0141 NEW)
  endif()
  set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "Embedded")
  string(REPLACE "/Zi" "/Z7" CMAKE_C_FLAGS_RELWITHDEBINFO "${CMAKE_C_FLAGS_RELWITHDEBINFO}")
  string(REPLACE "/Zi" "/Z7" CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO}")
  string(REPLACE "/Zi" "/Z7" CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")
  string(REPLACE "/Zi" "/Z7" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
endif()

include(FetchContent)

set(JSON_BuildTests OFF CACHE INTERNAL "")
set(JSON_Install OFF CACHE INTERNAL "")
set(LUNASVG_BUILD_EXAMPLES OFF CACHE INTERNAL "")
set(BUILD_SHARED_LIBS OFF CACHE INTERNAL "")
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
# gersemi: off
FetchContent_Declare(
  nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
  URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
  SYSTEM
  EXCLUDE_FROM_ALL
)
FetchContent_Declare(
  lunasvg
  URL https://github.com/sammycage/lunasvg/archive/refs/tags/v2.4.1.tar.gz
  URL_HASH SHA256=db9d2134c8c2545694e71e62fb0772a7d089fe53e1ace1e08c2279a89e450534
  SYSTEM
  EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(nlohmann_json lunasvg)
# gersemi: on

target_compile_definitions(lunasvg PUBLIC LUNASVG_BUILD_STATIC)
set_property(TARGET lunasvg PROPERTY POSITION_INDEPENDENT_CODE ON)
set_property(TARGET lunasvg PROPERTY COMPILE_WARNING_AS_ERROR OFF)
if(MSVC)
  target_compile_options(lunasvg PRIVATE /W0)
else()
  target_compile_options(lunasvg PRIVATE -w)
endif()

find_package(libobs REQUIRED)
if(ENABLE_FRONTEND_API)
  find_package(obs-frontend-api REQUIRED)
endif()
if(ENABLE_QT)
  find_package(Qt6 COMPONENTS Widgets Gui Core REQUIRED)
endif()

set(_naxtv_use_pch ${NAXTV_ENABLE_PCH})
if(MSVC AND CMAKE_CXX_COMPILER_LAUNCHER MATCHES "sccache")
  set(_naxtv_use_pch OFF)
  message(STATUS "NaxTV: disabling PCH on MSVC because sccache compiler launcher is active")
endif()

add_subdirectory(src/common)
add_subdirectory(src/platform)
if(NAXTV_MODULE_GC)
  add_subdirectory(src/modules/gc)
endif()

add_library(${CMAKE_PROJECT_NAME} MODULE src/plugin-main.cpp)
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE src)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs naxtv_platform_obs)

if(ENABLE_FRONTEND_API)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::obs-frontend-api)
endif()

if(ENABLE_QT)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
  target_compile_options(
    ${CMAKE_PROJECT_NAME}
    PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
  )
endif()

if(NAXTV_MODULE_GC AND ENABLE_QT AND ENABLE_FRONTEND_API)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE naxtv_gc_obs)
  target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE NAXTV_MODULE_GC=1)
endif()

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})

if(NAXTV_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
