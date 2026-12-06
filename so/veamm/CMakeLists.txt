add_library(veamm SHARED
    timer.c
    waveout.c
    sound.c
)

target_include_directories(veamm PRIVATE
    ${CMAKE_SOURCE_DIR}/so/veaso
    ${CMAKE_CURRENT_SOURCE_DIR}/Include
)

set_module_type(veamm veadll ENTRYPOINT DllMain)
add_importlibs(veamm veaso userapi kernelapi)