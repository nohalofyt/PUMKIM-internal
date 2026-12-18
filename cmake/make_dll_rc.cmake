# make_dll_rc.cmake
# Usage: cmake -DINPUT_DLL=... -DOUTPUT_FILE=... [-DLOGO_FILE=...] [-DBG_FILE=...] -P make_dll_rc.cmake
if(NOT DEFINED INPUT_DLL OR NOT DEFINED OUTPUT_FILE)
    message(FATAL_ERROR "make_dll_rc.cmake requires INPUT_DLL and OUTPUT_FILE")
endif()
function(escape_path out in)
    file(TO_NATIVE_PATH "${in}" _native)
    string(REPLACE "\\" "\\\\" _escaped "${_native}")
    set(${out} "${_escaped}" PARENT_SCOPE)
endfunction()

escape_path(_dll "${INPUT_DLL}")
set(_rc "101 RCDATA \"${_dll}\"\n")

if(DEFINED LOGO_FILE AND EXISTS "${LOGO_FILE}")
    escape_path(_logo "${LOGO_FILE}")
    string(APPEND _rc "102 RCDATA \"${_logo}\"\n")
endif()
if(DEFINED BG_FILE AND EXISTS "${BG_FILE}")
    escape_path(_bg "${BG_FILE}")
    string(APPEND _rc "103 RCDATA \"${_bg}\"\n")
endif()

file(WRITE "${OUTPUT_FILE}" "${_rc}")
message(STATUS "Generated RC: ${OUTPUT_FILE}")
