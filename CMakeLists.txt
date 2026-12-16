cmake_minimum_required(VERSION 3.16)
project(wwr_dashboard VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(CTest)
include(GNUInstallDirs)

add_subdirectory(src/backend)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    install(FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/src/__init__.py
        ${CMAKE_CURRENT_SOURCE_DIR}/src/app.py
        DESTINATION lib/wwr-dashboard/src
    )

    install(DIRECTORY
        ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend
        ${CMAKE_CURRENT_SOURCE_DIR}/src/shared
        DESTINATION lib/wwr-dashboard/src
        PATTERN "__pycache__" EXCLUDE
        PATTERN "*.pyc" EXCLUDE
        PATTERN "requirements.txt" EXCLUDE
    )

    install(PROGRAMS
        ${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/wwr-dashboard
        DESTINATION ${CMAKE_INSTALL_BINDIR}
    )

    install(FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/wwr-dashboard.service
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
        "WWR Vehicle Telemetry Dashboard (C++17 SocketCAN/MQTT backend + PySide6 GUI)"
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
        "python3, python3-pyside6.qtwidgets | python3-pyside6, python3-paho-mqtt, mosquitto, libmosquitto1, fonts-dejavu-core, libegl1, libgles2, libgbm1, libdrm2, libxkbcommon0, libfontconfig1, libdbus-1-3"
    )
    set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
        "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/postinst;${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/prerm"
    )
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)

    include(CPack)
endif()
