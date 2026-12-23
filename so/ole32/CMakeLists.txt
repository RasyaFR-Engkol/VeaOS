file(GLOB_RECURSE ole32_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.c"
)

add_library(ole32 SHARED
    ${ole32_SOURCES}
)

target_include_directories(ole32 PRIVATE
    ${CMAKE_SOURCE_DIR}/veapi/include
    ${CMAKE_SOURCE_DIR}/so/veaso
    ${CMAKE_CURRENT_SOURCE_DIR}/Include
)

set_module_type(ole32 veadll ENTRYPOINT DllMain)
add_importlibs(ole32 veaso kernelapi advapi userapi)