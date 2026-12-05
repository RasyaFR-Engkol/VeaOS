include(${CMAKE_SOURCE_DIR}/sdk/lib/cmake/VeaUserModules.cmake)

file(GLOB_RECURSE SERVICE_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.asm"
)

add_executable(audiosrv ${SERVICE_SOURCES})
set_module_type(audiosrv veagui)

target_include_directories(audiosrv PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/
)

add_importlibs(audiosrv vea veaso userapi kernelapi advapi)
