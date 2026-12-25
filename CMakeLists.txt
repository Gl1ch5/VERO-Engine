cmake_minimum_required(VERSION 3.20)
project(VEROEngine VERSION 0.6.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

option(VERO_BUILD_LAUNCHER "Build native WebView2 VeroLauncher & VeroUpdater" ON)
option(VERO_ENABLE_VALIDATION "Enable Vulkan validation layers in Debug builds" OFF)

# Auto-discover modules under engine/modules/*/module.json
file(GLOB VERO_MODULE_MANIFESTS "${CMAKE_SOURCE_DIR}/engine/modules/*/module.json")
foreach(MOD_JSON ${VERO_MODULE_MANIFESTS})
    get_filename_component(MOD_DIR "${MOD_JSON}" DIRECTORY)
    get_filename_component(MOD_NAME "${MOD_DIR}" NAME)
    message(STATUS "[VERO CMake] Discovered module: ${MOD_NAME}")
endforeach()

# Shader compilation target (GLSL -> SPIR-V, SW-BVH + HW-RT)
find_program(GLSLANG_VALIDATOR glslangValidator)
if(GLSLANG_VALIDATOR)
    file(GLOB COMP_SHADERS "${CMAKE_SOURCE_DIR}/engine/shaders/*.comp")
    set(SPV_OUTPUTS "")
    foreach(SHADER ${COMP_SHADERS})
        get_filename_component(NAME ${SHADER} NAME_WE)
        set(OUT_SW "${CMAKE_BINARY_DIR}/shaders/${NAME}.comp.spv")
        set(OUT_RT "${CMAKE_BINARY_DIR}/shaders/rt/${NAME}.comp.spv")
        add_custom_command(OUTPUT ${OUT_SW} ${OUT_RT}
            COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/shaders/rt"
            COMMAND ${GLSLANG_VALIDATOR} -V --target-env vulkan1.2 "${SHADER}" -o "${OUT_SW}"
            COMMAND ${GLSLANG_VALIDATOR} -V --target-env vulkan1.2 -DAETHER_USE_HW_RT -DUSE_HW_RT "${SHADER}" -o "${OUT_RT}"
            DEPENDS "${SHADER}" "${CMAKE_SOURCE_DIR}/engine/shaders/common.glsl"
            COMMENT "Compiling ${NAME}.comp (SW-BVH + HW-RT)")
        list(APPEND SPV_OUTPUTS ${OUT_SW} ${OUT_RT})
    endforeach()
    add_custom_target(vero_shaders ALL DEPENDS ${SPV_OUTPUTS})
endif()

message(STATUS "VERO Engine v${PROJECT_VERSION} configured. For cross-compilation run: python3 scripts/build.py")
