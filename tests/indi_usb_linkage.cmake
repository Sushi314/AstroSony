# Check the real driver without starting the SDK or opening USB devices.
# Also usable against the installed binary via cmake -DDRIVER=... -P ...
execute_process(COMMAND ldd -r "${DRIVER}" OUTPUT_VARIABLE libs ERROR_VARIABLE errors
                COMMAND_ERROR_IS_FATAL ANY)
if("${libs}${errors}" MATCHES "not found|undefined symbol")
    message(FATAL_ERROR "Unresolved INDI driver dependencies: ${libs}${errors}")
endif()
string(REGEX MATCH "libusb-1[.]0[.]so[.]0 => ([^\n]+) \\(" match "${libs}")
if(match)
    file(REAL_PATH "${CMAKE_MATCH_1}" loaded)
    get_filename_component(dir "${DRIVER}" DIRECTORY)
    file(REAL_PATH "${dir}/CrAdapter/libusb-1.0.so" sony)
    if(NOT loaded STREQUAL sony)
        message(FATAL_ERROR "INDI loads ${loaded} but the Sony adapter loads ${sony}")
    endif()
endif()
