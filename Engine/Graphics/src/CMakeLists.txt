
add_subdirectory(Core)
add_subdirectory(Vulkan)

if(${LUMINE_WIN64})
    add_subdirectory(DirectX12)
endif()

# Target Library

set(GRAPHICS_SOURCES LoggerGraphics.h GraphicsFactory.cpp GraphicsFactory.h GraphicsBackend.h)

add_library(LumineGraphics STATIC)
LumineSetLocalOptions(LumineGraphics)
target_sources(LumineGraphics
    PRIVATE
        ${GRAPHICS_SOURCES}
)
target_include_directories(LumineGraphics
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)
target_compile_features(LumineGraphics PUBLIC cxx_std_23)
target_compile_definitions(LumineGraphics
    PRIVATE
        LUMINE_USE_DIRECTX12=${LUMINE_USE_DIRECTX12}
        LUMINE_USE_VULKAN=${LUMINE_USE_VULKAN}
        LUMINE_WIN64=${LUMINE_WIN64}
        LUMINE_LINUX=${LUMINE_LINUX}
        LUMINE_RELEASE=${LUMINE_RELEASE}
        LUMINE_DEBUG=${LUMINE_DEBUG}
)

target_link_libraries(LumineGraphics
    PUBLIC
        LumineUtilities
        Lumine_GraphicsCore
        Lumine_Vulkan
        LumineTools
)
if(${LUMINE_WIN64})
    target_link_libraries(LumineGraphics
        PUBLIC
            Lumine_DirectX12
    )
    target_include_directories(LumineGraphics
        PUBLIC
            ${CMAKE_CURRENT_SOURCE_DIR}/DirectX12
    )
endif()

