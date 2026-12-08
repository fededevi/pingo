# The renderer: rasterizer, scene graph, textures, depth buffer.

file(GLOB_RECURSE render_src CONFIGURE_DEPENDS *.c)
list(FILTER render_src EXCLUDE REGEX "/tests/")

add_library(pingo_render ${render_src})

target_include_directories(pingo_render PUBLIC
    # Sources refer to each other both as "pixel.h" and as "render/pixel.h".
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/pingo>)

# PUBLIC: the render headers expose Vec3f, Mat4 and friends, so anything
# linking the renderer needs the maths too.
target_link_libraries(pingo_render PUBLIC pingo_math)

# Pixel and depth formats (render/pixel.h, render/depth.h). PUBLIC: the
# layout of Pixel and PingoDepth must be the same in the code that uses them.
set(PINGO_PIXEL_FORMAT "" CACHE STRING
    "Pixel format: UINT8, RGB565, RGB565_BIG_ENDIAN, RGB888, RGBA8888 or BGRA8888. Empty: BGRA8888")
set_property(CACHE PINGO_PIXEL_FORMAT PROPERTY STRINGS
    "" UINT8 RGB565 RGB565_BIG_ENDIAN RGB888 RGBA8888 BGRA8888)
set(PINGO_DEPTH_FORMAT "" CACHE STRING
    "Depth buffer format: ZBUFFER32, ZBUFFER16 or ZBUFFER8. Empty: ZBUFFER32")
set_property(CACHE PINGO_DEPTH_FORMAT PROPERTY STRINGS "" ZBUFFER32 ZBUFFER16 ZBUFFER8)

if(PINGO_PIXEL_FORMAT STREQUAL "RGB565_BIG_ENDIAN")
    target_compile_definitions(pingo_render PUBLIC PINGO_PIXEL_RGB565 PINGO_PIXEL_RGB565_BIG_ENDIAN)
elseif(PINGO_PIXEL_FORMAT MATCHES "^(UINT8|RGB565|RGB888|RGBA8888|BGRA8888)$")
    target_compile_definitions(pingo_render PUBLIC PINGO_PIXEL_${PINGO_PIXEL_FORMAT})
elseif(PINGO_PIXEL_FORMAT)
    message(FATAL_ERROR "Unknown PINGO_PIXEL_FORMAT '${PINGO_PIXEL_FORMAT}'")
endif()

if(PINGO_DEPTH_FORMAT MATCHES "^ZBUFFER(32|16|8)$")
    target_compile_definitions(pingo_render PUBLIC ${PINGO_DEPTH_FORMAT})
elseif(PINGO_DEPTH_FORMAT)
    message(FATAL_ERROR "Unknown PINGO_DEPTH_FORMAT '${PINGO_DEPTH_FORMAT}'")
endif()

set_target_properties(pingo_render PROPERTIES
    VERSION ${PROJECT_VERSION}
    SOVERSION ${PROJECT_VERSION_MAJOR})

install(TARGETS pingo_render
    EXPORT pingoTargets
    LIBRARY  DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE  DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME  DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/pingo)

install(DIRECTORY ./
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/pingo/render
    FILES_MATCHING PATTERN "*.h")

add_subdirectory(tests)
