add_library(naxtv_common STATIC)
set_property(TARGET naxtv_common PROPERTY POSITION_INDEPENDENT_CODE ON)
target_sources(
  naxtv_common
  PRIVATE
    util/result.hpp
    util/color.hpp
    util/color.cpp
    util/mat2d.hpp
    util/safe_path.hpp
    util/safe_path.cpp
    anim/easing.hpp
    anim/easing.cpp
)
target_include_directories(naxtv_common PUBLIC "${CMAKE_SOURCE_DIR}/src")
