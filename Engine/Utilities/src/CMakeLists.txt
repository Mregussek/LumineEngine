
# Target Library

file(GLOB_RECURSE UTILITIES_SOURCES CONFIGURE_DEPENDS
    *.cpp
)

file(GLOB_RECURSE UTILITIES_HEADERS CONFIGURE_DEPENDS
    *.h
)

add_library(LumineUtilities STATIC)
LumineSetLocalOptions(LumineUtilities)
target_sources(LumineUtilities
    PRIVATE
        ${UTILITIES_SOURCES}
    PUBLIC
        ${UTILITIES_HEADERS}
)
target_include_directories(LumineUtilities
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(LumineUtilities
    PRIVATE
        spdlog::spdlog
)
target_compile_features(LumineUtilities PUBLIC cxx_std_23)
target_compile_definitions(LumineUtilities
    PRIVATE
        LUMINE_WIN64=${LUMINE_WIN64}
        LUMINE_LINUX=${LUMINE_LINUX}
        LUMINE_RELEASE=${LUMINE_RELEASE}
        LUMINE_DEBUG=${LUMINE_DEBUG}
)
