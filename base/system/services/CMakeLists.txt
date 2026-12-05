include(${CMAKE_SOURCE_DIR}/sdk/lib/cmake/VeaUserModules.cmake)

file(GLOB_RECURSE SERVICE_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.asm"
)

add_executable(services ${SERVICE_SOURCES})
set_module_type(services veagui)

target_include_directories(services PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Include
)

add_importlibs(services vea veaso userapi kernelapi advapi)
