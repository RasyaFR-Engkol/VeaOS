file(GLOB_RECURSE SHELLAPI_SOURCE CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.c"
)

add_library(shellapi SHARED
    ${SHELLAPI_SOURCE}
)

target_include_directories(shellapi PRIVATE
    ${CMAKE_SOURCE_DIR}/veapi/include
    ${CMAKE_SOURCE_DIR}/so/veaso
    ${CMAKE_SOURCE_DIR}/so/shellapi
    ${CMAKE_CURRENT_SOURCE_DIR}/Include
)

set_module_type(shellapi veadll ENTRYPOINT DllMain)
add_importlibs(shellapi veaso userapi advapi kernelapi ole32)