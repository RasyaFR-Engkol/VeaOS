add_library(kernelapi SHARED
    processthread.c
    error.c
    main.c
    api.c
    object.c
    findfile.c
    environ.c
    tls.c
)

target_include_directories(kernelapi PRIVATE
    ${CMAKE_SOURCE_DIR}/veapi/include
    ${CMAKE_SOURCE_DIR}/so/veaso
    ${CMAKE_CURRENT_SOURCE_DIR}/Include
    ${CMAKE_SOURCE_DIR}/base/system/csrss/Include
)

set_module_type(kernelapi veadll ENTRYPOINT DllMain)
add_importlibs(kernelapi veaso)
target_link_libraries(kernelapi PRIVATE csrlib)