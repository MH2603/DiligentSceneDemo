cmake_minimum_required(VERSION 3.22.1)

project(DiligentSceneDemo LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJC OBJCXX) # OBJC for GLFW (.m), OBJCXX for Platform/Desktop/MetalLayer.mm
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# ---------------------------------------------------------------------------
# Diligent Engine (git submodules in External/)
# ---------------------------------------------------------------------------
# Only what we use: Core (device), Tools (glTF/texture loading), FX (PBR renderer).
set(DILIGENT_BUILD_SAMPLES             OFF CACHE BOOL "" FORCE)
set(DILIGENT_BUILD_TESTS               OFF CACHE BOOL "" FORCE)
set(DILIGENT_NO_ARCHIVER               ON  CACHE BOOL "" FORCE)
set(DILIGENT_NO_RENDER_STATE_PACKAGER  ON  CACHE BOOL "" FORCE)
set(DILIGENT_INSTALL_CORE              OFF CACHE BOOL "" FORCE)
set(DILIGENT_INSTALL_TOOLS             OFF CACHE BOOL "" FORCE)
set(DILIGENT_INSTALL_FX                OFF CACHE BOOL "" FORCE)
if(APPLE)
    # Metal backend requires a commercial license.
    set(DILIGENT_NO_METAL ON CACHE BOOL "" FORCE)
    # Vulkan runs on top of Metal through MoltenVK (Apache 2.0, no license needed).
    # The loader is found at runtime (dlopen) via the executable's rpath.
    option(DEMO_MACOS_VULKAN "Build Vulkan backend on macOS (needs MoltenVK + Vulkan loader)" ON)
    if(DEMO_MACOS_VULKAN)
        find_library(DEMO_VULKAN_LOADER NAMES vulkan vulkan.1
            HINTS "$ENV{VULKAN_SDK}/lib" "$ENV{VULKAN_SDK}/macOS/lib" /opt/homebrew/lib /usr/local/lib
            NO_DEFAULT_PATH)
        if(NOT DEMO_VULKAN_LOADER)
            message(FATAL_ERROR
                "Vulkan loader (libvulkan.dylib) not found. Install it with "
                "'brew install molten-vk vulkan-loader', set VULKAN_SDK, or configure with -DDEMO_MACOS_VULKAN=OFF.")
        endif()
        get_filename_component(DEMO_VULKAN_LIB_DIR "${DEMO_VULKAN_LOADER}" DIRECTORY)
        message(STATUS "Vulkan loader: ${DEMO_VULKAN_LOADER}")
        set(DILIGENT_NO_VULKAN OFF CACHE BOOL "" FORCE)
    else()
        set(DILIGENT_NO_VULKAN ON CACHE BOOL "" FORCE)
    endif()
endif()

# DEMO_EXTERNAL_DIR lets a git worktree (no submodules checked out) build against the
# main checkout's External/: -DDEMO_EXTERNAL_DIR=/path/to/main/External
set(DEMO_EXTERNAL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/External" CACHE PATH "Directory with the Diligent submodules")
add_subdirectory(${DEMO_EXTERNAL_DIR}/DiligentCore  ${CMAKE_BINARY_DIR}/External/DiligentCore)
add_subdirectory(${DEMO_EXTERNAL_DIR}/DiligentTools ${CMAKE_BINARY_DIR}/External/DiligentTools)
add_subdirectory(${DEMO_EXTERNAL_DIR}/DiligentFX    ${CMAKE_BINARY_DIR}/External/DiligentFX)

# ---------------------------------------------------------------------------
# GLFW (desktop windowing + input only)
# ---------------------------------------------------------------------------
if(PLATFORM_MACOS OR PLATFORM_WIN32 OR PLATFORM_LINUX)
    include(FetchContent)
    set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(glfw
        GIT_REPOSITORY https://github.com/glfw/glfw.git
        GIT_TAG        3.4
        GIT_SHALLOW    TRUE
    )
    FetchContent_MakeAvailable(glfw)
endif()

# ---------------------------------------------------------------------------
# Application
# ---------------------------------------------------------------------------
# Shared (platform-independent) code. Scenes are globbed so a new scene only adds
# files inside its own Source/Scenes/<Name>/ directory (no shared file edits).
file(GLOB_RECURSE APP_SOURCES CONFIGURE_DEPENDS
    Source/App/*.cpp Source/App/*.h
    Source/Camera/*.cpp Source/Camera/*.h
    Source/Render/*.cpp Source/Render/*.h
    Source/Scenes/*.cpp Source/Scenes/*.h
    Source/Sim/*.cpp Source/Sim/*.h
    Source/UI/*.cpp Source/UI/*.h
)

if(PLATFORM_MACOS OR PLATFORM_WIN32 OR PLATFORM_LINUX)
    list(APPEND APP_SOURCES Source/Platform/Desktop/MainGLFW.cpp)
    if(PLATFORM_MACOS AND VULKAN_SUPPORTED)
        list(APPEND APP_SOURCES Source/Platform/Desktop/MetalLayer.mm Source/Platform/Desktop/MetalLayer.h)
    endif()
elseif(PLATFORM_WEB)
    list(APPEND APP_SOURCES Source/Platform/Web/MainWeb.cpp)
elseif(PLATFORM_ANDROID)
    list(APPEND APP_SOURCES Source/Platform/Android/MainAndroid.cpp)
else()
    message(FATAL_ERROR "Platform not implemented yet.")
endif()

if(PLATFORM_ANDROID)
    # Loaded by NativeActivity (android.app.lib_name = DiligentSceneDemo).
    add_library(DiligentSceneDemo SHARED ${APP_SOURCES})
else()
    add_executable(DiligentSceneDemo ${APP_SOURCES})
endif()

target_include_directories(DiligentSceneDemo PRIVATE
    Source
    ${DEMO_EXTERNAL_DIR}/DiligentCore
    ${DEMO_EXTERNAL_DIR}/DiligentTools
    ${DEMO_EXTERNAL_DIR}/DiligentFX
)

target_link_libraries(DiligentSceneDemo PRIVATE
    Diligent-BuildSettings
    Diligent-Common
    Diligent-GraphicsTools
    Diligent-TextureLoader
    Diligent-AssetLoader
    Diligent-Imgui
    DiligentFX
)
if(TARGET glfw)
    target_link_libraries(DiligentSceneDemo PRIVATE glfw)
endif()

# Static backends: no dylib loading at runtime, simpler deployment.
if(GL_SUPPORTED OR GLES_SUPPORTED) # GLES = WebGL 2 on the Web
    target_link_libraries(DiligentSceneDemo PRIVATE Diligent-GraphicsEngineOpenGL-static)
    target_compile_definitions(DiligentSceneDemo PRIVATE DEMO_HAS_GL=1)
endif()
if(VULKAN_SUPPORTED)
    target_link_libraries(DiligentSceneDemo PRIVATE Diligent-GraphicsEngineVk-static)
    target_compile_definitions(DiligentSceneDemo PRIVATE DEMO_HAS_VULKAN=1)
    if(PLATFORM_MACOS)
        target_link_libraries(DiligentSceneDemo PRIVATE "-framework QuartzCore" "-framework Cocoa")
        # Diligent dlopen()s libvulkan.dylib by leaf name; dyld resolves it through LC_RPATH.
        set_target_properties(DiligentSceneDemo PROPERTIES BUILD_RPATH "${DEMO_VULKAN_LIB_DIR}")
    endif()
endif()

if(WEBGPU_SUPPORTED)
    target_link_libraries(DiligentSceneDemo PRIVATE Diligent-GraphicsEngineWebGPU-static)
    target_compile_definitions(DiligentSceneDemo PRIVATE DEMO_HAS_WEBGPU=1)
endif()

if(PLATFORM_ANDROID)
    # native_app_glue target comes from DiligentTools/NativeApp/Android.
    target_link_libraries(DiligentSceneDemo PRIVATE native_app_glue android log EGL)
    # Keep the glue's entry point; nothing else references it.
    target_link_options(DiligentSceneDemo PRIVATE "-u" "ANativeActivity_onCreate")
endif()

if(MSVC)
    target_compile_options(DiligentSceneDemo PRIVATE /W4)
else()
    target_compile_options(DiligentSceneDemo PRIVATE -Wall -Wextra)
endif()

if(PLATFORM_WEB)
    # Output: DiligentSceneDemo.js/.wasm/.data + index.html + serve.py in the build dir.
    target_link_options(DiligentSceneDemo PRIVATE
        "SHELL:-s ALLOW_MEMORY_GROWTH=1"
        "SHELL:-s MAXIMUM_MEMORY=4GB"
        "SHELL:-s STACK_SIZE=5MB"
        "SHELL:-s ENVIRONMENT=web,worker"
        "SHELL:-s EXPORTED_RUNTIME_METHODS=UTF8ToString"
        # Assets are packaged into DiligentSceneDemo.data and mounted at /Assets.
        "SHELL:--preload-file ${CMAKE_CURRENT_SOURCE_DIR}/Assets@/Assets"
        "SHELL:--exclude-file *.md"
    )
    set_property(TARGET DiligentSceneDemo APPEND PROPERTY LINK_DEPENDS
        ${CMAKE_CURRENT_SOURCE_DIR}/Assets/Models/DamagedHelmet/DamagedHelmet.gltf
        ${CMAKE_CURRENT_SOURCE_DIR}/Assets/Textures/papermill.ktx
        ${CMAKE_CURRENT_SOURCE_DIR}/Assets/Models/CesiumMan/CesiumMan.glb)
    add_custom_command(TARGET DiligentSceneDemo POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${CMAKE_CURRENT_SOURCE_DIR}/Web/index.html
                ${CMAKE_CURRENT_SOURCE_DIR}/Web/serve.py
                $<TARGET_FILE_DIR:DiligentSceneDemo>
        COMMENT "Copying web shell"
    )
elseif(PLATFORM_ANDROID)
    # Assets are packaged into the APK by Gradle (Android/app/build.gradle).
else()
    # Copy assets next to the executable so it runs from any working directory.
    # A target that runs on every build (not POST_BUILD): shader-only edits must
    # reach Build/*/Assets even when the executable doesn't relink.
    add_custom_target(DemoAssets ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                ${CMAKE_CURRENT_SOURCE_DIR}/Assets $<TARGET_FILE_DIR:DiligentSceneDemo>/Assets
        COMMENT "Copying assets"
    )
    add_dependencies(DiligentSceneDemo DemoAssets)
endif()

# ---------------------------------------------------------------------------
# Unit tests (desktop only): pure CPU logic (Source/Sim, …) with GoogleTest from
# DiligentCore/ThirdParty. Tests live in Tests/<Area>/*.cpp and are globbed.
#   cmake --build --preset macos-debug --target DemoTests && ctest --test-dir Build/macos-debug
# ---------------------------------------------------------------------------
if(PLATFORM_MACOS OR PLATFORM_WIN32 OR PLATFORM_LINUX)
    option(DEMO_BUILD_TESTS "Build unit tests" ON)
endif()
if(DEMO_BUILD_TESTS)
    if(NOT TARGET gtest)
        set(INSTALL_GTEST          OFF CACHE BOOL "" FORCE)
        set(BUILD_GMOCK            OFF CACHE BOOL "" FORCE)
        set(gtest_force_shared_crt ON  CACHE BOOL "" FORCE)
        add_subdirectory(${DEMO_EXTERNAL_DIR}/DiligentCore/ThirdParty/googletest ${CMAKE_BINARY_DIR}/googletest EXCLUDE_FROM_ALL)
    endif()

    # Simulation code is compiled into the tests directly: it must not depend
    # on Diligent or platform code (Docs/ARCHITECTURE.md §3.2 rule 3).
    file(GLOB_RECURSE TEST_SOURCES CONFIGURE_DEPENDS Tests/*.cpp Tests/*.h Source/Sim/*.cpp Source/Sim/*.h)
    add_executable(DemoTests ${TEST_SOURCES})
    target_include_directories(DemoTests PRIVATE Source)
    target_link_libraries(DemoTests PRIVATE gtest_main)
    if(NOT MSVC)
        target_compile_options(DemoTests PRIVATE -Wall -Wextra)
    endif()

    enable_testing()
    add_test(NAME DemoTests COMMAND DemoTests)
endif()
