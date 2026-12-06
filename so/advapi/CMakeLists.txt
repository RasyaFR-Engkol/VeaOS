file(GLOB_RECURSE ADVAPI_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.c"
)

add_library(advapi SHARED
    ${ADVAPI_SOURCES}
)

target_include_directories(advapi PRIVATE
    ${CMAKE_SOURCE_DIR}/veapi/include
    ${CMAKE_SOURCE_DIR}/so/veaso
    ${CMAKE_SOURCE_DIR}/so/kernelapi
    ${CMAKE_CURRENT_SOURCE_DIR}/Include
)

set_module_type(advapi veadll ENTRYPOINT DllMain)
add_importlibs(advapi veaso kernelapi)