# Debian revisions must increase across successive builds, including when
# CMake was not reconfigured. GNU date is available on Debian.
execute_process(COMMAND date -u +%Y%m%d%H%M%S%N
                OUTPUT_VARIABLE _astro_build_stamp OUTPUT_STRIP_TRAILING_WHITESPACE
                RESULT_VARIABLE _astro_date_result)
if(NOT _astro_date_result EQUAL 0 OR NOT _astro_build_stamp MATCHES "^[0-9]+$")
    message(FATAL_ERROR "Could not obtain a UTC build timestamp for the Debian package")
endif()
# Keep the timestamp first so upgrades sort chronologically across builds.
set(CPACK_DEBIAN_PACKAGE_VERSION "${CPACK_PACKAGE_VERSION}+${_astro_build_stamp}.${CPACK_ASTROSONY_INDI_TARGET}")
