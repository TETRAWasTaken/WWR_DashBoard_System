cmake_minimum_required(VERSION 3.16)
project(wwr_backend LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_library(wwr_backend_core STATIC
    src/can_bus.c
    src/mqtt_client.c
    src/telemetry.c
)

target_include_directories(wwr_backend_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_SOURCE_DIR}/src/shared
)

target_compile_options(wwr_backend_core PRIVATE -Wall -Wextra -O2)

if(WIN32)
    target_link_libraries(wwr_backend_core PUBLIC ws2_32)
endif()
if(UNIX)
    target_link_libraries(wwr_backend_core PUBLIC m)
endif()

add_executable(pi_can_comm
    src/can_comm_main.c
)

target_link_libraries(pi_can_comm PRIVATE wwr_backend_core)
target_compile_options(pi_can_comm PRIVATE -Wall -Wextra -O2)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    install(TARGETS pi_can_comm
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )
endif()

if(BUILD_TESTING)
    add_executable(wwr_backend_tests
        tests/backend_tests.c
    )
    target_link_libraries(wwr_backend_tests PRIVATE wwr_backend_core)
    target_compile_options(wwr_backend_tests PRIVATE -Wall -Wextra -O2)
    add_test(NAME wwr_backend_tests COMMAND wwr_backend_tests)
endif()
