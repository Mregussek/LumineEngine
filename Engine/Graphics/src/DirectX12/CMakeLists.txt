
# Target Library

file(GLOB_RECURSE LUMINE_DX12_SOURCES CONFIGURE_DEPENDS
    *.cpp
)

file(GLOB_RECURSE LUMINE_DX12_HEADERS CONFIGURE_DEPENDS
    *.h
)

add_library(Lumine_DirectX12 STATIC)
LumineSetLocalOptions(Lumine_DirectX12)
target_sources(Lumine_DirectX12
    PRIVATE
        ${LUMINE_DX12_SOURCES}
    PUBLIC
        ${LUMINE_DX12_HEADERS}
)
target_include_directories(Lumine_DirectX12
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE
        ${LUMINE_UTIL_INCLUDE_DIR}
        ${DXHEADERS_INCLUDE_DIR_LUMINE}
)
target_link_libraries(Lumine_DirectX12
    PUBLIC
        LumineUtilities
        LumineTools
        Lumine_GraphicsCore
    PRIVATE
        dxgi.lib
        d3d12.lib
        d3dcompiler.lib
        DirectX-Headers
        DirectX-Guids
)
target_compile_features(Lumine_DirectX12 PUBLIC cxx_std_23)
target_compile_definitions(Lumine_DirectX12
    PRIVATE
        LUMINE_WIN64=${LUMINE_WIN64}
        LUMINE_LINUX=${LUMINE_LINUX}
        LUMINE_RELEASE=${LUMINE_RELEASE}
        LUMINE_DEBUG=${LUMINE_DEBUG}
)
