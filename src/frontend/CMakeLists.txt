cmake_minimum_required(VERSION 3.16)
project(wwr_frontend LANGUAGES C)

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

add_library(wwr_frontend_core STATIC
    src/gfx.c
    src/cluster_widgets.c
    src/splash.c
    src/dashboard.c
)

target_include_directories(wwr_frontend_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src/shared
)

target_link_libraries(wwr_frontend_core PUBLIC wwr_backend_core)
target_compile_options(wwr_frontend_core PRIVATE -Wall -Wextra -O2)

if(PkgConfig_FOUND)
    target_include_directories(wwr_frontend_core PUBLIC
        ${SDL2_INCLUDE_DIRS}
        ${SDL2_TTF_INCLUDE_DIRS}
        ${SDL2_IMAGE_INCLUDE_DIRS}
    )
    target_link_directories(wwr_frontend_core PUBLIC
        ${SDL2_LIBRARY_DIRS}
        ${SDL2_TTF_LIBRARY_DIRS}
        ${SDL2_IMAGE_LIBRARY_DIRS}
    )
    target_link_libraries(wwr_frontend_core PUBLIC
        ${SDL2_LIBRARIES}
        ${SDL2_TTF_LIBRARIES}
        ${SDL2_IMAGE_LIBRARIES}
    )
else()
    target_link_libraries(wwr_frontend_core PUBLIC
        SDL2::SDL2
        SDL2_ttf::SDL2_ttf
        SDL2_image::SDL2_image
    )
endif()

add_executable(fs_dashboard
    src/main.c
)

target_link_libraries(fs_dashboard PRIVATE wwr_frontend_core)
target_compile_options(fs_dashboard PRIVATE -Wall -Wextra -O2)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    install(TARGETS fs_dashboard
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )
    foreach(LOGO_NAME LOGO.png LOGO.jpeg)
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/${LOGO_NAME}")
            install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/assets/${LOGO_NAME}"
                DESTINATION ${CMAKE_INSTALL_DATADIR}/wwr-dashboard
            )
        endif()
    endforeach()
endif()

if(BUILD_TESTING)
    add_executable(dashboard_tests
        tests/dashboard_tests.c
    )
    target_link_libraries(dashboard_tests PRIVATE wwr_frontend_core)
    target_compile_options(dashboard_tests PRIVATE -Wall -Wextra -O2)
    if(UNIX)
        target_link_libraries(dashboard_tests PRIVATE pthread)
    endif()
    add_test(NAME dashboard_tests COMMAND dashboard_tests)
endif()
