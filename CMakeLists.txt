cmake_minimum_required(VERSION 3.16)
project(wwr_dashboard C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Windows always draws in an SDL window. Linux draws straight to /dev/fb0 unless WWR_SDL=ON.
if(WIN32)
  set(WWR_SDL ON)
else()
  option(WWR_SDL "Draw in an SDL window (desktop testing)" OFF)
endif()

set(LV_CONF_PATH ${CMAKE_CURRENT_SOURCE_DIR}/lv_conf.h CACHE STRING "" FORCE)
set(LV_CONF_BUILD_DISABLE_EXAMPLES ON CACHE BOOL "" FORCE)
set(LV_CONF_BUILD_DISABLE_DEMOS ON CACHE BOOL "" FORCE)
set(LV_CONF_BUILD_DISABLE_THORVG_INTERNAL ON CACHE BOOL "" FORCE)

include(FetchContent)
FetchContent_Declare(lvgl
  GIT_REPOSITORY https://github.com/lvgl/lvgl.git
  GIT_TAG v9.2.2
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(lvgl)

add_executable(dashboard src/main.cpp src/ui.cpp src/io.cpp src/logo.c)
target_link_libraries(dashboard PRIVATE lvgl::lvgl)

find_package(Threads REQUIRED)
target_link_libraries(dashboard PRIVATE Threads::Threads)

if(WWR_SDL)
  find_package(SDL2 REQUIRED)
  target_compile_definitions(lvgl PUBLIC WWR_SDL)
  target_include_directories(lvgl PUBLIC ${SDL2_INCLUDE_DIRS})
  target_link_libraries(lvgl PUBLIC SDL2::SDL2)
endif()

find_library(MOSQUITTO_LIB mosquitto)
find_path(MOSQUITTO_INCLUDE mosquitto.h)
if(MOSQUITTO_LIB AND MOSQUITTO_INCLUDE)
  target_compile_definitions(dashboard PRIVATE WWR_MQTT)
  target_include_directories(dashboard PRIVATE ${MOSQUITTO_INCLUDE})
  target_link_libraries(dashboard PRIVATE ${MOSQUITTO_LIB})
else()
  message(WARNING "libmosquitto not found: building without --mqtt")
endif()
