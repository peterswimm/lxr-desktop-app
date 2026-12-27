# No surface driver and no device is in this repository: the OPSL service
# (opsld) owns the surfaces, and third_party/opsl-link is all the app has of it.
# The manual (the .md files) may name the surfaces a player can use.
#   cmake -DSRC=<source dir> -P tests/no_devices.cmake
set(names "mikro|maschine|launchkey|stream.?deck|drumpad\\.h|opsl.drumpad|hidraw|iokit|coremidi")
set(link CMakeLists.txt VENDORED.txt drum_host.h json.h opsl_link.cpp opsl_link.h socket_path.h synth_host.h)
file(GLOB files RELATIVE ${SRC} ${SRC}/*)
foreach(dir src tools tests packaging third_party)
    file(GLOB_RECURSE more RELATIVE ${SRC} ${SRC}/${dir}/*)
    list(APPEND files ${more})
endforeach()
set(bad "")
foreach(f ${files})
    if(IS_DIRECTORY ${SRC}/${f} OR f MATCHES "\\.(md|png|pyc)$")
        continue()
    endif()
    string(TOLOWER "${f}" low)
    if(low MATCHES "${names}|drumpad|hid_|midi_|\\.rules$|\\.layout\\.json$")
        string(APPEND bad "  ${f}: a driver or mapping file\n")
    elseif(f MATCHES "^third_party/opsl-link/(.*)$")
        # The service's client, whose host interfaces carry the drivers' names.
        if(NOT CMAKE_MATCH_1 IN_LIST link)
            string(APPEND bad "  ${f}: not part of opsl-link\n")
        endif()
    # But for this script, and the test that plays the service's fake surfaces.
    elseif(NOT f MATCHES "^tests/(no_devices\\.cmake|test_opsld_e2e\\.cpp)$")
        file(READ ${SRC}/${f} text)
        string(TOLOWER "${text}" text)
        string(REPLACE "\"mikro\"" "" text "${text}")   # the setting's old name
        if(text MATCHES "${names}")
            string(APPEND bad "  ${f}: names a device (${CMAKE_MATCH_0})\n")
        endif()
    endif()
endforeach()
if(bad)
    message(FATAL_ERROR "device support belongs in opsld, not here:\n${bad}")
endif()
