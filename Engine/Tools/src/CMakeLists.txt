
# Target Library

file(GLOB_RECURSE TOOLS_SOURCES CONFIGURE_DEPENDS
    *.cpp
)

file(GLOB_RECURSE TOOLS_HEADERS CONFIGURE_DEPENDS
    *.h
)

add_library(LumineTools STATIC)
LumineSetLocalOptions(LumineTools)
target_sources(LumineTools
    PRIVATE
        ${TOOLS_SOURCES}
    PUBLIC
        ${TOOLS_HEADERS}
)
target_include_directories(LumineTools
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE
        ${STB_INCLUDE_DIR_LUMINE}
)
target_link_libraries(LumineTools
    PUBLIC
        LumineUtilities
    PRIVATE
        CrossWindow
        glfw
)
target_compile_features(LumineTools PUBLIC cxx_std_23)
target_compile_definitions(LumineTools
    PRIVATE
        LUMINE_WIN64=${LUMINE_WIN64}
        LUMINE_LINUX=${LUMINE_LINUX}
        LUMINE_RELEASE=${LUMINE_RELEASE}
        LUMINE_DEBUG=${LUMINE_DEBUG}
        STB_IMAGE_IMPLEMENTATION
)
