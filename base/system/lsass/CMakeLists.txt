include(${CMAKE_SOURCE_DIR}/sdk/lib/cmake/VeaUserModules.cmake)

file(GLOB_RECURSE SAMSRV_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/samsrv/*.c")
file(GLOB_RECURSE LSASRV_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/lsasrv/*.c")
file(GLOB_RECURSE MSV1_0_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/msv1_0/*.c")
file(GLOB_RECURSE LSASS_SOURCES  CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/lsass/*.c")
file(GLOB_RECURSE SECURAPI_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/securapi/*.c")

# 1. SAMSRV.SO
add_library(samsrv SHARED ${SAMSRV_SOURCES})
set_module_type(samsrv veadll)
target_include_directories(samsrv PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Include
    ${CMAKE_CURRENT_SOURCE_DIR}/samsrv
)
add_importlibs(samsrv vea veaso kernelapi)

# 2. LSASRV.SO
add_library(lsasrv SHARED ${LSASRV_SOURCES})
set_module_type(lsasrv veadll)
target_include_directories(lsasrv PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Include
    ${CMAKE_CURRENT_SOURCE_DIR}/lsasrv
)
add_importlibs(lsasrv samsrv vea veaso kernelapi userapi)

# 3. MSV1_0.SO
add_library(msv1_0 SHARED ${MSV1_0_SOURCES})
set_module_type(msv1_0 veadll)
target_include_directories(msv1_0 PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Include
    ${CMAKE_CURRENT_SOURCE_DIR}/msv1_0
)
add_importlibs(msv1_0 lsasrv samsrv vea veaso kernelapi)

# 4. LSASS.ELF (Subsystem GUI tanpa window, entry point WinMain)
add_executable(lsass ${LSASS_SOURCES})
set_module_type(lsass veagui)
target_include_directories(lsass PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Include
)
add_importlibs(lsass vea veaso lsasrv samsrv userapi kernelapi)

# 5. SECURAPI.SO
add_library(securapi SHARED ${SECURAPI_SOURCES})
set_module_type(securapi veadll)
target_include_directories(securapi PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/Include
    ${CMAKE_CURRENT_SOURCE_DIR}/securapi
)
add_importlibs(securapi vea veaso)