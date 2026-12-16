cmake_minimum_required(VERSION 3.16)
project(wwr_backend LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)
include(GNUInstallDirs)

add_library(wwr_backend_core STATIC
    src/config.cpp
    src/telemetry.cpp
    src/can_decoder.cpp
)

target_include_directories(wwr_backend_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_compile_options(wwr_backend_core
    PRIVATE
        $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic>
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(MOSQUITTO IMPORTED_TARGET libmosquitto)
    endif()

    if(NOT TARGET PkgConfig::MOSQUITTO)
        find_path(MOSQUITTO_INCLUDE_DIR NAMES mosquitto.h)
        find_library(MOSQUITTO_LIBRARY NAMES mosquitto)
        if(NOT MOSQUITTO_INCLUDE_DIR OR NOT MOSQUITTO_LIBRARY)
            message(FATAL_ERROR "libmosquitto not found. Install libmosquitto-dev.")
        endif()
    endif()

    add_executable(wwr_backend
        src/can_socket.cpp
        src/mqtt_distributor.cpp
        src/main.cpp
    )

    target_link_libraries(wwr_backend
        PRIVATE
            wwr_backend_core
    )

    if(TARGET PkgConfig::MOSQUITTO)
        target_link_libraries(wwr_backend PRIVATE PkgConfig::MOSQUITTO)
    else()
        target_include_directories(wwr_backend PRIVATE ${MOSQUITTO_INCLUDE_DIR})
        target_link_libraries(wwr_backend PRIVATE ${MOSQUITTO_LIBRARY})
    endif()

    target_compile_options(wwr_backend
        PRIVATE
            $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic>
    )

    install(TARGETS wwr_backend
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )
else()
    message(STATUS "Non-Linux platform detected (${CMAKE_SYSTEM_NAME}); building wwr_backend_core and tests only (SocketCAN requires Linux).")
endif()

if(BUILD_TESTING)
    add_executable(wwr_backend_tests
        tests/backend_tests.cpp
    )
    target_link_libraries(wwr_backend_tests
        PRIVATE
            wwr_backend_core
    )
    add_test(NAME wwr_backend_tests COMMAND wwr_backend_tests)
endif()
