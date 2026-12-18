# A Sony-enabled Linux build produces a complete Debian package by default.
if(ASTROSONY_SONY_SDK_ROOT)
    set(_astro_package_default ON)
else()
    set(_astro_package_default OFF)
endif()
option(ASTROSONY_ENABLE_DEBIAN_PACKAGE "Build a complete Debian 13 amd64 package" ${_astro_package_default})
if(NOT ASTROSONY_ENABLE_DEBIAN_PACKAGE)
    return()
endif()
if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64|AMD64)$")
    message(FATAL_ERROR "The Debian package currently targets amd64 only")
endif()
if(NOT ASTROSONY_SONY_SDK_ROOT)
    message(FATAL_ERROR "The Debian package requires a locally supplied Linux Sony SDK")
endif()
foreach(_source libusb.zip libssh2.zip openssl.zip)
    if(NOT EXISTS "${ASTROSONY_SONY_OSS_ROOT}/${_source}")
        message(FATAL_ERROR "Sony's supplied OSS source archive is missing: ${ASTROSONY_SONY_OSS_ROOT}/${_source}. Set ASTROSONY_SONY_DISTRIBUTION_ROOT or ASTROSONY_SONY_OSS_ROOT.")
    endif()
endforeach()
if(NOT EXISTS "${ASTROSONY_SONY_SDK_ROOT}/README.md")
    message(FATAL_ERROR "Sony SimpleCli README.md with third-party notices is missing")
endif()

set_target_properties(AstroSony astrosony_hardware_test PROPERTIES INSTALL_RPATH "$ORIGIN")
set_target_properties(indi_astrosony PROPERTIES INSTALL_RPATH "$ORIGIN/indi-usb;$ORIGIN")
install(FILES "$<TARGET_FILE_DIR:indi_astrosony>/indi-usb/libusb-1.0.so.0"
        DESTINATION lib/astrosony/indi-usb)
install(TARGETS AstroSony astrosony_hardware_test indi_astrosony RUNTIME DESTINATION lib/astrosony)
install(PROGRAMS packaging/debian/indi_astrosony.sh DESTINATION bin RENAME indi_astrosony)
install(FILES packaging/debian/indi_astrosony.xml DESTINATION share/indi)
install(DIRECTORY "${_sony_runtime}/" DESTINATION lib/astrosony
        FILES_MATCHING PATTERN "*.so*")
install(FILES "${ASTROSONY_SONY_SDK_ROOT}/README.md"
        DESTINATION share/doc/astrosony RENAME sony-sdk-oss-notices.txt)
file(ARCHIVE_EXTRACT INPUT "${ASTROSONY_SONY_OSS_ROOT}/libusb.zip"
     DESTINATION "${CMAKE_BINARY_DIR}/sony-oss-notices" PATTERNS "libusb/COPYING")
install(FILES "${CMAKE_BINARY_DIR}/sony-oss-notices/libusb/COPYING"
        DESTINATION share/doc/astrosony RENAME libusb-COPYING.txt)
install(FILES "${ASTROSONY_SONY_OSS_ROOT}/libusb.zip"
              "${ASTROSONY_SONY_OSS_ROOT}/libssh2.zip"
              "${ASTROSONY_SONY_OSS_ROOT}/openssl.zip"
        DESTINATION share/doc/astrosony/sony-oss-source)
install(FILES packaging/debian/astrosony.desktop DESTINATION share/applications)
install(FILES packaging/debian/astrosony.svg DESTINATION share/icons/hicolor/scalable/apps)
install(FILES packaging/debian/70-astrosony-a7iv.rules DESTINATION lib/udev/rules.d)

set(CPACK_GENERATOR DEB)
set(CPACK_PACKAGE_NAME astrosony)
set(CPACK_PACKAGE_VENDOR "AstroSony")
set(CPACK_PACKAGE_CONTACT "AstroSony maintainers")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Sony camera control and astronomical acquisition")
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE amd64)
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libc6 (>= 2.41), libgcc-s1, libstdc++6, libqt6core6t64 (>= 6.8.2), libqt6gui6 (>= 6.8.2), libqt6widgets6 (>= 6.8.2), libxml2, libudev1, libcrypt1, udev")
astrosony_indi_dependencies(_indi_dependencies)
string(TOLOWER "${ASTROSONY_INDI_TARGET}" CPACK_ASTROSONY_INDI_TARGET)
string(APPEND CPACK_DEBIAN_PACKAGE_DEPENDS ", ${_indi_dependencies}, libraw23t64, libcfitsio10t64, libqt6concurrent6 (>= 6.8.2)")
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/debian-control")
configure_file("${CMAKE_SOURCE_DIR}/packaging/debian/postinst" "${CMAKE_BINARY_DIR}/debian-control/postinst" COPYONLY)
file(CHMOD "${CMAKE_BINARY_DIR}/debian-control/postinst"
     PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA "${CMAKE_BINARY_DIR}/debian-control/postinst")
set(CPACK_DEBIAN_PACKAGE_CONTROL_STRICT_PERMISSION TRUE)
set(CPACK_PROJECT_CONFIG_FILE "${CMAKE_SOURCE_DIR}/packaging/debian/cpack-project.cmake")
include(CPack)

# CPack runs for each complete SDK-enabled build, even when sources are unchanged.
add_custom_target(astrosony_debian_package ALL
    COMMAND "${CMAKE_CPACK_COMMAND}" --config "${CMAKE_BINARY_DIR}/CPackConfig.cmake"
    WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
    DEPENDS AstroSony astrosony_hardware_test indi_astrosony
    COMMENT "Building complete Debian package"
    VERBATIM)
