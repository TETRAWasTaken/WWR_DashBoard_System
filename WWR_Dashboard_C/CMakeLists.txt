cmake_minimum_required(VERSION 3.16)

project(WWR_Dashboard_C VERSION 1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(SDL2 REQUIRED sdl2)
    pkg_check_modules(SDL2_TTF REQUIRED SDL2_ttf)
    pkg_check_modules(SDL2_IMAGE REQUIRED SDL2_image)
else()
    find_package(SDL2 REQUIRED)
    find_package(SDL2_ttf REQUIRED)
    find_package(SDL2_image REQUIRED)
endif()

add_executable(fs_dashboard
    src/frontend/main.c
    src/frontend/gfx.c
    src/frontend/cluster_widgets.c
    src/frontend/splash.c
    src/frontend/dashboard.c
    src/backend/telemetry.c
    src/backend/can_bus.c
    src/backend/mqtt_client.c
)

target_include_directories(fs_dashboard PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend
    ${CMAKE_CURRENT_SOURCE_DIR}/src/backend
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shared
)

target_compile_options(fs_dashboard PRIVATE -Wall -Wextra -O2)

if(PkgConfig_FOUND)
    target_include_directories(fs_dashboard PRIVATE
        ${SDL2_INCLUDE_DIRS}
        ${SDL2_TTF_INCLUDE_DIRS}
        ${SDL2_IMAGE_INCLUDE_DIRS}
    )
    target_link_directories(fs_dashboard PRIVATE
        ${SDL2_LIBRARY_DIRS}
        ${SDL2_TTF_LIBRARY_DIRS}
        ${SDL2_IMAGE_LIBRARY_DIRS}
    )
    target_link_libraries(fs_dashboard PRIVATE
        ${SDL2_LIBRARIES}
        ${SDL2_TTF_LIBRARIES}
        ${SDL2_IMAGE_LIBRARIES}
    )
else()
    target_link_libraries(fs_dashboard PRIVATE
        SDL2::SDL2
        SDL2_ttf::SDL2_ttf
        SDL2_image::SDL2_image
    )
endif()

if(WIN32)
    target_link_libraries(fs_dashboard PRIVATE ws2_32)
endif()
if(UNIX)
    target_link_libraries(fs_dashboard PRIVATE m)
endif()

add_executable(pi_can_comm
    src/backend/can_comm_main.c
    src/backend/can_bus.c
    src/backend/mqtt_client.c
)

target_include_directories(pi_can_comm PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/backend
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shared
)

target_compile_options(pi_can_comm PRIVATE -Wall -Wextra -O2)

if(WIN32)
    target_link_libraries(pi_can_comm PRIVATE ws2_32)
endif()
if(UNIX)
    target_link_libraries(pi_can_comm PRIVATE m)
endif()

foreach(LOGO_NAME LOGO.png LOGO.jpeg)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${LOGO_NAME}")
        configure_file(
            "${CMAKE_CURRENT_SOURCE_DIR}/${LOGO_NAME}"
            "${CMAKE_CURRENT_BINARY_DIR}/${LOGO_NAME}"
            COPYONLY
        )
    endif()
endforeach()

option(BUILD_TESTS "Build automated tests" ON)

if(BUILD_TESTS)
enable_testing()

add_executable(dashboard_tests
    tests/dashboard_tests.c
    src/frontend/gfx.c
    src/frontend/cluster_widgets.c
    src/frontend/splash.c
    src/frontend/dashboard.c
    src/backend/telemetry.c
    src/backend/can_bus.c
    src/backend/mqtt_client.c
)

target_include_directories(dashboard_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend
    ${CMAKE_CURRENT_SOURCE_DIR}/src/backend
    ${CMAKE_CURRENT_SOURCE_DIR}/src/shared
)

target_compile_options(dashboard_tests PRIVATE -Wall -Wextra -O2)

if(PkgConfig_FOUND)
    target_include_directories(dashboard_tests PRIVATE
        ${SDL2_INCLUDE_DIRS}
        ${SDL2_TTF_INCLUDE_DIRS}
        ${SDL2_IMAGE_INCLUDE_DIRS}
    )
    target_link_directories(dashboard_tests PRIVATE
        ${SDL2_LIBRARY_DIRS}
        ${SDL2_TTF_LIBRARY_DIRS}
        ${SDL2_IMAGE_LIBRARY_DIRS}
    )
    target_link_libraries(dashboard_tests PRIVATE
        ${SDL2_LIBRARIES}
        ${SDL2_TTF_LIBRARIES}
        ${SDL2_IMAGE_LIBRARIES}
    )
else()
    target_link_libraries(dashboard_tests PRIVATE
        SDL2::SDL2
        SDL2_ttf::SDL2_ttf
        SDL2_image::SDL2_image
    )
endif()

if(WIN32)
    target_link_libraries(dashboard_tests PRIVATE ws2_32)
endif()
if(UNIX)
    target_link_libraries(dashboard_tests PRIVATE m pthread)
endif()

add_test(NAME dashboard_tests COMMAND dashboard_tests)
endif()
