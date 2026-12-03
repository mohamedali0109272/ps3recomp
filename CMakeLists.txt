cmake_minimum_required(VERSION 3.20)
project(ps3recomp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(PS3RECOMP_BUILD_HOST "Build the host static recompiler CLI" ON)
option(PS3RECOMP_BUILD_RUNTIME "Build the target runtime library" ON)
option(PS3RECOMP_BUILD_TESTS "Build synthetic ELF and decoder tests" ON)

if(PS3RECOMP_BUILD_RUNTIME)
    add_library(ps3rt STATIC
        runtime/src/memory_bus.cpp
        runtime/src/lv2_syscalls.cpp
        runtime/src/rsx_vulkan.cpp
        runtime/src/spu_core.cpp
    )
    target_include_directories(ps3rt PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
    )
    if(ANDROID)
        find_library(ANDROID_LOG_LIB log)
        find_library(VULKAN_LIB vulkan)
        target_link_libraries(ps3rt PUBLIC ${ANDROID_LOG_LIB})
        if(VULKAN_LIB)
            target_link_libraries(ps3rt PUBLIC ${VULKAN_LIB})
            target_compile_definitions(ps3rt PUBLIC PS3RT_HAS_VULKAN=1)
        endif()
    endif()
endif()

if(PS3RECOMP_BUILD_HOST AND NOT ANDROID)
    add_library(ps3recomp_core STATIC
        recompiler/src/elf_loader.cpp
        recompiler/src/iso9660.cpp
        recompiler/src/ppc_decoder.cpp
        recompiler/src/cpp_lifter.cpp
    )
    target_include_directories(ps3recomp_core PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/recompiler/include
    )

    add_executable(ps3recomp
        recompiler/src/main.cpp
    )
    target_link_libraries(ps3recomp PRIVATE ps3recomp_core)

    if(PS3RECOMP_BUILD_TESTS)
        enable_testing()
        add_executable(ps3recomp_tests
            tests/test_main.cpp
        )
        target_link_libraries(ps3recomp_tests PRIVATE ps3recomp_core ps3rt)
        add_test(NAME ps3recomp_tests COMMAND ps3recomp_tests)
    endif()
endif()
