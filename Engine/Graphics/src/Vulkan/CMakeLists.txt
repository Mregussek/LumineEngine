
# Target Library

file(GLOB_RECURSE LUMINE_VK_SOURCES CONFIGURE_DEPENDS
    *.cpp
)

file(GLOB_RECURSE LUMINE_VK_HEADERS CONFIGURE_DEPENDS
    *.h
)

add_library(Lumine_Vulkan STATIC)
LumineSetLocalOptions(Lumine_Vulkan)
target_sources(Lumine_Vulkan
    PRIVATE
        ${LUMINE_VK_SOURCES}
    PUBLIC
        ${LUMINE_VK_HEADERS}
)
target_include_directories(Lumine_Vulkan
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE
        ${VULKAN_INCLUDE_DIR_LUMINE}
)
target_link_libraries(Lumine_Vulkan
    PUBLIC
        LumineUtilities
        LumineTools
        Lumine_GraphicsCore
    PRIVATE
        volk_headers
)
target_compile_features(Lumine_Vulkan PUBLIC cxx_std_23)
target_compile_definitions(Lumine_Vulkan
    PRIVATE
        LUMINE_WIN64=${LUMINE_WIN64}
        LUMINE_LINUX=${LUMINE_LINUX}
        LUMINE_RELEASE=${LUMINE_RELEASE}
        LUMINE_DEBUG=${LUMINE_DEBUG}
)
