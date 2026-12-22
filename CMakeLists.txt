cmake_minimum_required(VERSION 3.16)
project(wwr_dashboard VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Place all compiled executables cleanly in the root build directory
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

include(CTest)
include(GNUInstallDirs)

add_subdirectory(src/backend)
add_subdirectory(src/frontend)

foreach(LOGO_NAME LOGO.png LOGO.jpeg)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/assets/${LOGO_NAME}")
        configure_file(
            "${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/assets/${LOGO_NAME}"
            "${CMAKE_CURRENT_BINARY_DIR}/${LOGO_NAME}"
            COPYONLY
        )
    endif()
endforeach()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    install(FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/fs-dashboard.service
        ${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/pi-can-comm.service
        DESTINATION lib/systemd/system
    )

    install(FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/wwr-dashboard.desktop
        DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications
    )

    # Debian (.deb) package configuration via CPack
    set(CPACK_GENERATOR "DEB")
    set(CPACK_PACKAGE_DIRECTORY "${CMAKE_BINARY_DIR}")
    set(CPACK_PACKAGE_NAME "wwr-dashboard")
    set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
    set(CPACK_PACKAGE_CONTACT "Wrench Weilders Racing <wwr@example.com>")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY
        "WWR Vehicle Telemetry Dashboard (Pure C11 SDL2 KMS/DRM + SocketCAN/MQTT)"
    )
    set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
    set(CPACK_SET_DESTDIR OFF)

    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
        set(WWR_DEB_ARCH "arm64")
    elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^arm")
        set(WWR_DEB_ARCH "armhf")
    elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
        set(WWR_DEB_ARCH "amd64")
    else()
        set(WWR_DEB_ARCH "${CMAKE_SYSTEM_PROCESSOR}")
    endif()

    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "${WWR_DEB_ARCH}")
    set(CPACK_DEBIAN_PACKAGE_SECTION "electronics")
    set(CPACK_DEBIAN_PACKAGE_DEPENDS
        "libsdl2-2.0-0, libsdl2-ttf-2.0-0, libsdl2-image-2.0-0, fonts-dejavu-core, libdrm2, libgbm1, libegl1, libgles2"
    )
    set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
        "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/postinst;${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/prerm"
    )
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)

    include(CPack)
endif()
