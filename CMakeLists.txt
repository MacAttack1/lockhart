cmake_minimum_required(VERSION 3.20)
project(Lockhart LANGUAGES CXX)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Lockhart builds for 64-bit Windows only (Visual Studio 2022, x64).")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static CRT: our DLLs must not depend on whichever VC runtime the game folder ships.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_compile_definitions(UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)

set(LH_OUT ${CMAKE_BINARY_DIR}/out)

# Debug information in every configuration (PDB beside each DLL): lockhart.log names the
# Lockhart function a crash is in instead of a bare d3d12_xs.dll+0x... offset.
if(MSVC)
  add_compile_options(/Zi)
  add_link_options(/DEBUG /OPT:REF /OPT:ICF)
endif()

# ---- launcher
add_executable(lockhart launcher/main.cpp launcher/selftest.cpp)
set_target_properties(lockhart PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${LH_OUT}
                                          RUNTIME_OUTPUT_DIRECTORY_RELEASE ${LH_OUT}
                                          RUNTIME_OUTPUT_DIRECTORY_DEBUG ${LH_OUT})

# ---- shared code for shims
add_library(lh_stub_runtime STATIC shims/common/stub_runtime.cpp shims/common/probe.cpp)
target_include_directories(lh_stub_runtime PUBLIC shims/common)
target_link_libraries(lh_stub_runtime PUBLIC user32)

# lh_add_shim(<source folder> <output name>) - builds shims/<folder> into <output name>.dll
function(lh_add_shim folder outname)
  file(GLOB srcs CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/shims/${folder}/*.cpp)
  add_library(${folder} SHARED ${srcs} ${CMAKE_SOURCE_DIR}/shims/${folder}/exports.def)
  target_link_libraries(${folder} PRIVATE lh_stub_runtime)
  set_target_properties(${folder} PROPERTIES OUTPUT_NAME "${outname}" PREFIX ""
                        RUNTIME_OUTPUT_DIRECTORY ${LH_OUT}/shims
                        RUNTIME_OUTPUT_DIRECTORY_RELEASE ${LH_OUT}/shims
                        RUNTIME_OUTPUT_DIRECTORY_DEBUG ${LH_OUT}/shims)
  add_dependencies(lockhart ${folder})
endfunction()

add_subdirectory(shims)

# Not an Xbox DLL: a logging pass-through to the PC Gaming Runtime. xmem.dll redirects the
# game's LoadLibraryExW("xgameruntime.dll") to it (see shims/lh_xgameruntime).
lh_add_shim(lh_xgameruntime "lockhart_xgameruntime")
