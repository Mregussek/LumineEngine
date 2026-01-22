
# Target Library

file(GLOB_RECURSE LUMINE_CORE_SOURCES CONFIGURE_DEPENDS
    *.cpp
)

file(GLOB_RECURSE LUMINE_CORE_HEADERS CONFIGURE_DEPENDS
    *.h
)

add_library(Lumine_GraphicsCore STATIC)
LumineSetLocalOptions(Lumine_GraphicsCore)
target_sources(Lumine_GraphicsCore
    PRIVATE
        ${LUMINE_CORE_SOURCES}
    PUBLIC
        ${LUMINE_CORE_HEADERS}
)
target_include_directories(Lumine_GraphicsCore
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(Lumine_GraphicsCore
    PUBLIC
        LumineUtilities
        LumineTools
)
target_compile_features(Lumine_GraphicsCore PUBLIC cxx_std_23)
target_compile_definitions(Lumine_GraphicsCore
    PRIVATE
        LUMINE_WIN64=${LUMINE_WIN64}
        LUMINE_LINUX=${LUMINE_LINUX}
        LUMINE_RELEASE=${LUMINE_RELEASE}
        LUMINE_DEBUG=${LUMINE_DEBUG}
)
