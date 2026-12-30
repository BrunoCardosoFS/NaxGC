# gersemi: off
FetchContent_Declare(
  doctest
  URL https://github.com/doctest/doctest/archive/refs/tags/v2.4.11.tar.gz
  URL_HASH SHA256=632ed2c05a7f53fa961381497bf8069093f0d6628c5f26286161fbd32a560186
  SOURCE_SUBDIR cmake_header_only_ignore
  SYSTEM
)
FetchContent_MakeAvailable(doctest)
# gersemi: on

add_executable(naxtv_tests test_main.cpp common/easing_test.cpp platform/ws_router_test.cpp)
target_include_directories(naxtv_tests PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_include_directories(naxtv_tests SYSTEM PRIVATE ${doctest_SOURCE_DIR})
target_link_libraries(
  naxtv_tests
  PRIVATE naxtv_common naxtv_platform_ws_core naxtv_platform_ui nlohmann_json::nlohmann_json Qt6::Core Qt6::Gui Qt6::Widgets
)
target_compile_definitions(naxtv_tests PRIVATE NAXTV_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(
  naxtv_tests
  PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
)

if(NAXTV_MODULE_GC)
  target_sources(
    naxtv_tests
    PRIVATE
      modules/gc/manifest_test.cpp
      modules/gc/scene_test.cpp
      modules/gc/rasterizer_test.cpp
      modules/gc/animator_test.cpp
      modules/gc/golden_test.cpp
      modules/gc/mask_test.cpp
      modules/gc/engine_test.cpp
      modules/gc/control_factory_test.cpp
      modules/gc/ws_protocol_test.cpp
  )
  target_link_libraries(
    naxtv_tests
    PRIVATE naxtv_gc_core naxtv_gc_raster naxtv_gc_ui_widgets naxtv_gc_ws_core
  )
  target_compile_definitions(naxtv_tests PRIVATE NAXTV_MODULE_GC=1)

  add_executable(naxtv_gc_perf_tests modules/gc/perf_test.cpp)
  target_include_directories(naxtv_gc_perf_tests PRIVATE "${CMAKE_SOURCE_DIR}/src")
  target_include_directories(naxtv_gc_perf_tests SYSTEM PRIVATE ${doctest_SOURCE_DIR})
  target_link_libraries(naxtv_gc_perf_tests PRIVATE naxtv_gc_core)
  target_compile_definitions(naxtv_gc_perf_tests PRIVATE NAXTV_SOURCE_DIR="${CMAKE_SOURCE_DIR}")

  add_test(NAME naxtv_gc_perf_tests COMMAND naxtv_gc_perf_tests)
endif()

add_test(NAME naxtv_tests COMMAND naxtv_tests)

if(WIN32)
  # gersemi: off
  set_tests_properties(
    naxtv_tests
    PROPERTIES
      ENVIRONMENT_MODIFICATION
        "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>;QT_PLUGIN_PATH=set:$<TARGET_FILE_DIR:Qt6::Core>/../plugins"
  )
  # gersemi: on
elseif(APPLE)
  set(_qt_lib_dir "${Qt6_DIR}/../..")
  cmake_path(NORMAL_PATH _qt_lib_dir)
  set(_qt_plugin_dir "${Qt6_DIR}/../../../plugins")
  cmake_path(NORMAL_PATH _qt_plugin_dir)

  set(_macos_test_rpaths "${_qt_lib_dir}")
  foreach(_prefix IN LISTS CMAKE_PREFIX_PATH)
    if(EXISTS "${_prefix}/lib")
      list(APPEND _macos_test_rpaths "${_prefix}/lib")
    endif()
    if(EXISTS "${_prefix}/Frameworks")
      list(APPEND _macos_test_rpaths "${_prefix}/Frameworks")
    endif()
  endforeach()
  list(REMOVE_DUPLICATES _macos_test_rpaths)

  foreach(_rpath IN LISTS _macos_test_rpaths)
    target_link_options(naxtv_tests PRIVATE "LINKER:-rpath,${_rpath}")
  endforeach()

  # gersemi: off
  set(_macos_test_targets naxtv_tests)
  if(NAXTV_MODULE_GC)
    list(APPEND _macos_test_targets naxtv_gc_perf_tests)
  endif()
  set_target_properties(
    ${_macos_test_targets}
    PROPERTIES
      OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}"
      XCODE_ATTRIBUTE_ENABLE_HARDENED_RUNTIME NO
      "XCODE_ATTRIBUTE_ENABLE_HARDENED_RUNTIME[variant=Release]" NO
      "XCODE_ATTRIBUTE_ENABLE_HARDENED_RUNTIME[variant=RelWithDebInfo]" NO
      "XCODE_ATTRIBUTE_ENABLE_HARDENED_RUNTIME[variant=MinSizeRel]" NO
      XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "-"
  )
  set_tests_properties(
    naxtv_tests
    PROPERTIES
      ENVIRONMENT_MODIFICATION
        "DYLD_FRAMEWORK_PATH=path_list_prepend:${_qt_lib_dir};QT_PLUGIN_PATH=set:${_qt_plugin_dir}"
  )
  # gersemi: on
endif()
