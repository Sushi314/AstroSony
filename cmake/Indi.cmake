# The Astroberry and stock Debian 13 packages conflict and have different
# driver SONAMEs. Never fall back to the host's headers or cached find results.
set(ASTROSONY_INDI_TARGET "Astroberry" CACHE STRING "Target INDI distribution")
set_property(CACHE ASTROSONY_INDI_TARGET PROPERTY STRINGS Astroberry Debian)
set(ASTROSONY_INDI_ROOT "/" CACHE PATH "Target filesystem with usr/include/libindi, libraries and dpkg database")

if(ASTROSONY_INDI_TARGET STREQUAL "Astroberry")
    set(_indi_version "2.2.1")
    set(_indi_abi 2)
    set(_indi_provider libindi1)
elseif(ASTROSONY_INDI_TARGET STREQUAL "Debian")
    set(_indi_version "1.9.9")
    set(_indi_abi 1)
    set(_indi_provider libindidriver1)
else()
    message(FATAL_ERROR "Choose Astroberry or Debian for ASTROSONY_INDI_TARGET.")
endif()

set(_indi_usr "${ASTROSONY_INDI_ROOT}/usr")
set(_indi_headers "${_indi_usr}/include/libindi")
set(_indi_libdir "${_indi_usr}/lib/${CMAKE_LIBRARY_ARCHITECTURE}")
set(_indi_soname "libindidriver.so.${_indi_abi}")
set(_indi_library "${_indi_libdir}/${_indi_soname}")
if(NOT EXISTS "${_indi_headers}/defaultdevice.h" OR NOT EXISTS "${_indi_headers}/indiversion.h"
   OR NOT EXISTS "${_indi_library}")
    message(FATAL_ERROR "${ASTROSONY_INDI_TARGET} needs INDI ${_indi_version} headers and ${_indi_soname} in ASTROSONY_INDI_ROOT. See DEBIAN13.md.")
endif()
file(STRINGS "${_indi_headers}/indiversion.h" _indi_define REGEX "^#define +INDI_VERSION +")
string(REGEX MATCH "[0-9]+[.][0-9]+[.][0-9]+" _indi_header_version "${_indi_define}")
file(REAL_PATH "${_indi_library}" _indi_real)
get_filename_component(_indi_filename "${_indi_real}" NAME)
execute_process(COMMAND "${CMAKE_READELF}" -d "${_indi_real}" OUTPUT_VARIABLE _indi_dynamic
                COMMAND_ERROR_IS_FATAL ANY)
string(FIND "${_indi_dynamic}" "[${_indi_soname}]" _indi_match)
if(NOT _indi_header_version STREQUAL _indi_version OR
   NOT _indi_filename STREQUAL "libindidriver.so.${_indi_version}" OR _indi_match EQUAL -1)
    message(FATAL_ERROR "Expected ${ASTROSONY_INDI_TARGET} INDI ${_indi_version} (${_indi_soname}), got headers ${_indi_header_version} and ${_indi_real}.")
endif()
message(STATUS "INDI ${_indi_header_version} for ${ASTROSONY_INDI_TARGET}: ${_indi_real} (${_indi_soname})")

# Resolve the actual runtime package in the target root, not the builder's
# libindi-dev package or an unversioned linker symlink.
function(astrosony_indi_dependencies output)
    set(_path "/usr/lib/${CMAKE_LIBRARY_ARCHITECTURE}/${_indi_filename}")
    execute_process(COMMAND dpkg-query "--admindir=${ASTROSONY_INDI_ROOT}/var/lib/dpkg" -S "${_path}"
                    OUTPUT_VARIABLE _owner OUTPUT_STRIP_TRAILING_WHITESPACE
                    COMMAND_ERROR_IS_FATAL ANY)
    string(REGEX MATCH "^[a-z0-9.+-]+" _package "${_owner}")
    if(NOT _package STREQUAL _indi_provider)
        message(FATAL_ERROR "Unexpected INDI provider for ${ASTROSONY_INDI_TARGET}: ${_owner}")
    endif()
    set(${output} "${_package} (>= ${_indi_version}), indi-bin (>= ${_indi_version})" PARENT_SCOPE)
endfunction()
