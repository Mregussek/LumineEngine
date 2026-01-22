
function(LumineUtilities_Setup3rdparty)

    # spdlog
    set(SPDLOG_3RDPARTY_DIR 3rdparty/spdlog)
    set(SPDLOG_INCLUDE_DIR_LUMINE ${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/spdlog/include CACHE STRING "spdlog Lumine Include Dir")
    add_subdirectory(${SPDLOG_3RDPARTY_DIR})
    message(STATUS "--- SPDLOG_INCLUDE_DIR_LUMINE: ${SPDLOG_INCLUDE_DIR_LUMINE}")

endfunction()
LumineUtilities_Setup3rdparty()

# ------------------- Utilities/src

add_subdirectory(src)
