cmake_minimum_required(VERSION 3.18)
project(BlockForge C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(BFC_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")

# Experimental: build chunk terrain on one POSIX worker thread and hand the
# block arrays back to the main thread for lighting, decoration and meshing.
# Off by default; the synchronous path stays the supported one.
option(BLOCKFORGE_ASYNC_CHUNKS "Generate chunk terrain on a worker thread (POSIX only)" OFF)
if(BLOCKFORGE_ASYNC_CHUNKS)
    find_package(Threads REQUIRED)
endif()

# The worker header is GL-free, so its queue check always builds. The worker
# itself only links when the switch is on.
add_library(blockforge_chunkqueue STATIC ${BFC_ROOT}/src/chunkqueue.c)
target_include_directories(blockforge_chunkqueue PUBLIC ${BFC_ROOT}/src)

# Dependencies may be unpacked next to the sources (CI) or one level up.
if(EXISTS "${BFC_ROOT}/glfw_deps" OR EXISTS "${BFC_ROOT}/glew_deps")
    set(DEPS_ROOT "${BFC_ROOT}")
else()
    set(DEPS_ROOT "${BFC_ROOT}/..")
endif()

file(GLOB_RECURSE BFC_SOURCES CONFIGURE_DEPENDS "${BFC_ROOT}/src/*.c")

add_executable(blockforge ${BFC_SOURCES})

# GLFW must not pull in a system GL header; GLEW provides the GL entry points.
target_compile_definitions(blockforge PRIVATE GLFW_INCLUDE_NONE GLEW_NO_GLU)
if(BLOCKFORGE_ASYNC_CHUNKS)
    target_compile_definitions(blockforge PRIVATE BG_ASYNC_CHUNKS)
    target_link_libraries(blockforge PRIVATE Threads::Threads blockforge_chunkqueue)
endif()
target_include_directories(blockforge PRIVATE
    ${BFC_ROOT}/src
    ${DEPS_ROOT}/glfw_deps/include
    ${DEPS_ROOT}/glew_deps/include
)

# ---- GLFW ----
# Three sources, in order: the CMake config (the Windows CI download, or a
# distro package such as Ubuntu's libglfw3-dev), pkg-config (older distros
# shipped only a .pc file), then a plain header+library search. Any of them
# is enough, so the checks job does not hinge on one packaging choice.
if(NOT glfw3_DIR AND EXISTS "${DEPS_ROOT}/glfw_deps/glfw3Config.cmake")
    set(glfw3_DIR "${DEPS_ROOT}/glfw_deps")
endif()
find_package(glfw3 CONFIG QUIET)

set(BFC_GLFW_TARGET "")
set(BFC_GLFW_LIBS "")
set(BFC_GLFW_INCLUDES "")

# Package configs across versions export different target names.
foreach(candidate glfw glfw3 glfw3::glfw GLFW::GLFW)
    if(NOT BFC_GLFW_TARGET AND TARGET ${candidate})
        set(BFC_GLFW_TARGET ${candidate})
    endif()
endforeach()

# Some configs (including the generated one in CI) only set variables.
if(NOT BFC_GLFW_TARGET AND DEFINED glfw3_LIBRARIES)
    set(BFC_GLFW_LIBS ${glfw3_LIBRARIES})
    set(BFC_GLFW_INCLUDES ${glfw3_INCLUDE_DIRS})
endif()

if(NOT BFC_GLFW_TARGET AND NOT BFC_GLFW_LIBS)
    find_package(PkgConfig QUIET)
    if(PKG_CONFIG_FOUND)
        pkg_check_modules(BFC_GLFW_PC QUIET IMPORTED_TARGET glfw3)
        if(BFC_GLFW_PC_FOUND)
            set(BFC_GLFW_TARGET PkgConfig::BFC_GLFW_PC)
        endif()
    endif()
endif()

if(NOT BFC_GLFW_TARGET AND NOT BFC_GLFW_LIBS)
    find_path(BFC_GLFW_INCLUDE_DIR GLFW/glfw3.h)
    find_library(BFC_GLFW_LIBRARY NAMES glfw glfw3)
    if(BFC_GLFW_INCLUDE_DIR AND BFC_GLFW_LIBRARY)
        set(BFC_GLFW_LIBS ${BFC_GLFW_LIBRARY})
        set(BFC_GLFW_INCLUDES ${BFC_GLFW_INCLUDE_DIR})
    endif()
endif()

if(NOT BFC_GLFW_TARGET AND NOT BFC_GLFW_LIBS)
    message(FATAL_ERROR
        "GLFW not found. Install libglfw3-dev (Debian/Ubuntu) or set "
        "CMAKE_PREFIX_PATH to the directory containing glfw3Config.cmake")
endif()

if(BFC_GLFW_INCLUDES)
    target_include_directories(blockforge PRIVATE ${BFC_GLFW_INCLUDES})
endif()

# ---- GLEW ----
if(WIN32)
    file(GLOB_RECURSE BFC_GLEW_STATIC_LIBS "${DEPS_ROOT}/glew_deps/*glew32s.lib")
    file(GLOB_RECURSE BFC_GLEW_SHARED_LIBS "${DEPS_ROOT}/glew_deps/*glew32.lib")
    if(BFC_GLEW_STATIC_LIBS)
        list(GET BFC_GLEW_STATIC_LIBS 0 BFC_GLEW_LIB)
        target_compile_definitions(blockforge PRIVATE GLEW_STATIC)
    elseif(BFC_GLEW_SHARED_LIBS)
        list(GET BFC_GLEW_SHARED_LIBS 0 BFC_GLEW_LIB)
    else()
        message(FATAL_ERROR "GLEW import library not found under ${DEPS_ROOT}/glew_deps")
    endif()
else()
    find_package(GLEW QUIET)
    if(TARGET GLEW::GLEW)
        set(BFC_GLEW_LIB GLEW::GLEW)
    elseif(GLEW_FOUND AND GLEW_LIBRARIES)
        set(BFC_GLEW_LIB ${GLEW_LIBRARIES})
    else()
        set(BFC_GLEW_LIB GL)
    endif()
endif()

target_link_libraries(blockforge PRIVATE ${BFC_GLEW_LIB})
if(BFC_GLFW_TARGET)
    target_link_libraries(blockforge PRIVATE ${BFC_GLFW_TARGET})
else()
    target_link_libraries(blockforge PRIVATE ${BFC_GLFW_LIBS})
endif()

if(WIN32)
    # winmm provides the waveOut mixer that src/audio.c drives.
    target_link_libraries(blockforge PRIVATE opengl32 gdi32 user32 shell32 winmm)
else()
    find_package(OpenGL QUIET)
    if(TARGET OpenGL::GL)
        target_link_libraries(blockforge PRIVATE OpenGL::GL ${CMAKE_DL_LIBS} pthread m)
    else()
        message(WARNING "OpenGL development libraries not found; install libgl-dev for a local Linux build")
        target_link_libraries(blockforge PRIVATE GL ${CMAKE_DL_LIBS} pthread m)
    endif()
endif()

if(MSVC)
    target_compile_options(blockforge PRIVATE /W4)
else()
    target_compile_options(blockforge PRIVATE -Wall -Wextra)
endif()

# Headless checks: pure C, no window or GPU needed. Build with
# -DBUILD_TESTING=ON (the default) and run them with ctest.
include(CTest)
if(BUILD_TESTING)
    # libm is a separate library only on Unix. Windows gets the math functions
    # from the CRT, and asking for "m" there makes the linker look for m.lib,
    # which does not exist (LNK1181). So the checks share one list that is
    # empty on Windows and "m" everywhere else.
    set(BFC_CHECK_LIBS "")
    if(NOT WIN32)
        set(BFC_CHECK_LIBS m)
    endif()

    # Every check is plain C that needs no window, GPU or game state, so they
    # share the same include path and math library setup.
    function(bfc_check name)
        target_include_directories(${name} PRIVATE ${BFC_ROOT}/src)
        if(BFC_CHECK_LIBS)
            target_link_libraries(${name} PRIVATE ${BFC_CHECK_LIBS})
        endif()
    endfunction()

    add_executable(check_shader_variation
        ${BFC_ROOT}/tests/check_shader_variation.c
        ${BFC_ROOT}/src/shaders.c
    )
    bfc_check(check_shader_variation)
    add_test(NAME shader_variation COMMAND check_shader_variation)

    add_executable(check_timestep
        ${BFC_ROOT}/tests/check_timestep.c
        ${BFC_ROOT}/src/timestep.c
    )
    bfc_check(check_timestep)
    add_test(NAME timestep COMMAND check_timestep)

    add_executable(check_interp ${BFC_ROOT}/tests/check_interp.c)
    bfc_check(check_interp)
    add_test(NAME interpolation COMMAND check_interp)

    add_executable(check_effects ${BFC_ROOT}/tests/check_effects.c)
    bfc_check(check_effects)
    add_test(NAME effects COMMAND check_effects)

    add_executable(check_framecap
        ${BFC_ROOT}/tests/check_framecap.c
        ${BFC_ROOT}/src/framecap.c
    )
    bfc_check(check_framecap)
    add_test(NAME framecap COMMAND check_framecap)

    add_executable(check_framestats
        ${BFC_ROOT}/tests/check_framestats.c
        ${BFC_ROOT}/src/framestats.c
    )
    bfc_check(check_framestats)
    add_test(NAME framestats COMMAND check_framestats)

    add_executable(check_framegovernor
        ${BFC_ROOT}/tests/check_framegovernor.c
        ${BFC_ROOT}/src/framegovernor.c
        ${BFC_ROOT}/src/chunkbudget.c
    )
    bfc_check(check_framegovernor)
    add_test(NAME framegovernor COMMAND check_framegovernor)

    add_executable(check_streamqueue
        ${BFC_ROOT}/tests/check_streamqueue.c
        ${BFC_ROOT}/src/streamqueue.c
    )
    bfc_check(check_streamqueue)
    add_test(NAME streamqueue COMMAND check_streamqueue)

    add_executable(check_scrollwindow
        ${BFC_ROOT}/tests/check_scrollwindow.c
        ${BFC_ROOT}/src/scrollwindow.c
    )
    bfc_check(check_scrollwindow)
    add_test(NAME scrollwindow COMMAND check_scrollwindow)

    add_executable(check_worldmeta
        ${BFC_ROOT}/tests/check_worldmeta.c
        ${BFC_ROOT}/src/worldmeta.c
    )
    bfc_check(check_worldmeta)
    add_test(NAME worldmeta COMMAND check_worldmeta)

    add_executable(check_worldscan
        ${BFC_ROOT}/tests/check_worldscan.c
        ${BFC_ROOT}/src/worldscan.c
    )
    bfc_check(check_worldscan)
    add_test(NAME worldscan COMMAND check_worldscan)

    add_executable(check_loadorder
        ${BFC_ROOT}/tests/check_loadorder.c
        ${BFC_ROOT}/src/loadorder.c
    )
    bfc_check(check_loadorder)
    add_test(NAME loadorder COMMAND check_loadorder)

    add_executable(check_worldhealth
        ${BFC_ROOT}/tests/check_worldhealth.c
        ${BFC_ROOT}/src/worldhealth.c
    )
    bfc_check(check_worldhealth)
    add_test(NAME worldhealth COMMAND check_worldhealth)

    add_executable(check_worldrecovery
        ${BFC_ROOT}/tests/check_worldrecovery.c
        ${BFC_ROOT}/src/worldscan.c
        ${BFC_ROOT}/src/loadorder.c
        ${BFC_ROOT}/src/worldhealth.c
        ${BFC_ROOT}/src/backup.c
    )
    bfc_check(check_worldrecovery)
    add_test(NAME worldrecovery COMMAND check_worldrecovery)

    add_executable(check_savestatus
        ${BFC_ROOT}/tests/check_savestatus.c
        ${BFC_ROOT}/src/savestatus.c
    )
    bfc_check(check_savestatus)
    add_test(NAME savestatus COMMAND check_savestatus)

    add_executable(check_gltrace
        ${BFC_ROOT}/tests/check_gltrace.c
        ${BFC_ROOT}/src/gltrace.c
    )
    bfc_check(check_gltrace)
    add_test(NAME gltrace COMMAND check_gltrace)

    add_executable(check_loot
        ${BFC_ROOT}/tests/check_loot.c
        ${BFC_ROOT}/src/loot.c
    )
    bfc_check(check_loot)
    add_test(NAME loot COMMAND check_loot)

    add_executable(check_texturepack
        ${BFC_ROOT}/tests/check_texturepack.c
        ${BFC_ROOT}/src/texture.c
    )
    bfc_check(check_texturepack)
    add_test(NAME texturepack COMMAND check_texturepack)

    add_executable(check_pickup
        ${BFC_ROOT}/tests/check_pickup.c
        ${BFC_ROOT}/src/drops.c
        ${BFC_ROOT}/src/inventory.c
        ${BFC_ROOT}/src/world.c
    )
    bfc_check(check_pickup)
    add_test(NAME pickup COMMAND check_pickup)

    add_executable(check_windowsize
        ${BFC_ROOT}/tests/check_windowsize.c
        ${BFC_ROOT}/src/windowsize.c
    )
    bfc_check(check_windowsize)
    add_test(NAME windowsize COMMAND check_windowsize)

    add_executable(check_uiscale
        ${BFC_ROOT}/tests/check_uiscale.c
        ${BFC_ROOT}/src/uiscale.c
    )
    bfc_check(check_uiscale)
    add_test(NAME uiscale COMMAND check_uiscale)

    add_executable(check_chunkbudget
        ${BFC_ROOT}/tests/check_chunkbudget.c
        ${BFC_ROOT}/src/chunkbudget.c
    )
    bfc_check(check_chunkbudget)
    add_test(NAME chunkbudget COMMAND check_chunkbudget)

    add_executable(check_remesh
        ${BFC_ROOT}/tests/check_remesh.c
        ${BFC_ROOT}/src/remesh.c
    )
    bfc_check(check_remesh)
    add_test(NAME remesh COMMAND check_remesh)

    add_executable(check_mobpacing
        ${BFC_ROOT}/tests/check_mobpacing.c
        ${BFC_ROOT}/src/mobpacing.c
    )
    bfc_check(check_mobpacing)
    add_test(NAME mobpacing COMMAND check_mobpacing)

    add_executable(check_comfort
        ${BFC_ROOT}/tests/check_comfort.c
        ${BFC_ROOT}/src/comfort.c
    )
    bfc_check(check_comfort)
    add_test(NAME comfort COMMAND check_comfort)

    add_executable(check_worldlist
        ${BFC_ROOT}/tests/check_worldlist.c
        ${BFC_ROOT}/src/worldlist.c
        ${BFC_ROOT}/src/worldmeta.c
    )
    bfc_check(check_worldlist)
    add_test(NAME worldlist COMMAND check_worldlist)

    add_executable(check_gamepad
        ${BFC_ROOT}/tests/check_gamepad.c
        ${BFC_ROOT}/src/gamepad.c
    )
    bfc_check(check_gamepad)
    add_test(NAME gamepad COMMAND check_gamepad)

    add_executable(check_volume
        ${BFC_ROOT}/tests/check_volume.c
        ${BFC_ROOT}/src/volume.c
    )
    bfc_check(check_volume)
    add_test(NAME volume COMMAND check_volume)

    add_executable(check_audiosynth
        ${BFC_ROOT}/tests/check_audiosynth.c
        ${BFC_ROOT}/src/audiosynth.c
    )
    bfc_check(check_audiosynth)
    add_test(NAME audiosynth COMMAND check_audiosynth)

    add_executable(check_audioqueue
        ${BFC_ROOT}/tests/check_audioqueue.c
        ${BFC_ROOT}/src/audioqueue.c
    )
    bfc_check(check_audioqueue)
    add_test(NAME audioqueue COMMAND check_audioqueue)

    add_executable(check_backup
        ${BFC_ROOT}/tests/check_backup.c
        ${BFC_ROOT}/src/backup.c
    )
    bfc_check(check_backup)
    add_test(NAME backup COMMAND check_backup)

    add_executable(check_helppanel
        ${BFC_ROOT}/tests/check_helppanel.c
        ${BFC_ROOT}/src/helppanel.c
        ${BFC_ROOT}/src/bindings.c
        ${BFC_ROOT}/src/gamepad.c
    )
    bfc_check(check_helppanel)
    add_test(NAME helppanel COMMAND check_helppanel)

    add_executable(check_brightness
        ${BFC_ROOT}/tests/check_brightness.c
        ${BFC_ROOT}/src/brightness.c
    )
    bfc_check(check_brightness)
    add_test(NAME brightness COMMAND check_brightness)

    add_executable(check_transfer
        ${BFC_ROOT}/tests/check_transfer.c
        ${BFC_ROOT}/src/inventory.c
        ${BFC_ROOT}/src/hunger.c
        ${BFC_ROOT}/src/world.c
    )
    bfc_check(check_transfer)
    add_test(NAME transfer COMMAND check_transfer)

    # Writes one save in every historical layout and loads it with the real
    # loader, so a layout change cannot silently strand an old world.
    add_executable(check_saveformat
        ${BFC_ROOT}/tests/check_saveformat.c
        ${BFC_ROOT}/src/save.c
        ${BFC_ROOT}/src/world.c
        ${BFC_ROOT}/src/inventory.c
        ${BFC_ROOT}/src/hunger.c
        ${BFC_ROOT}/src/water.c
        ${BFC_ROOT}/src/chunkcodec.c
        ${BFC_ROOT}/src/backup.c
        ${BFC_ROOT}/src/player.c
        ${BFC_ROOT}/src/bindings.c
    )
    bfc_check(check_saveformat)
    add_test(NAME saveformat COMMAND check_saveformat)

    add_executable(check_worldgen
        ${BFC_ROOT}/tests/check_worldgen.c
        ${BFC_ROOT}/src/world.c
        ${BFC_ROOT}/src/inventory.c
        ${BFC_ROOT}/src/hunger.c
        ${BFC_ROOT}/src/water.c
    )
    bfc_check(check_worldgen)
    add_test(NAME worldgen COMMAND check_worldgen)

    add_executable(check_recipebook
        ${BFC_ROOT}/tests/check_recipebook.c
        ${BFC_ROOT}/src/recipebook.c
        ${BFC_ROOT}/src/inventory.c
        ${BFC_ROOT}/src/hunger.c
        ${BFC_ROOT}/src/world.c
    )
    bfc_check(check_recipebook)
    add_test(NAME recipebook COMMAND check_recipebook)

    add_executable(check_water
        ${BFC_ROOT}/tests/check_water.c
        ${BFC_ROOT}/src/water.c
        ${BFC_ROOT}/src/inventory.c
        ${BFC_ROOT}/src/hunger.c
        ${BFC_ROOT}/src/world.c
    )
    bfc_check(check_water)
    add_test(NAME water COMMAND check_water)

    add_executable(check_grave
        ${BFC_ROOT}/tests/check_grave.c
        ${BFC_ROOT}/src/grave.c
        ${BFC_ROOT}/src/inventory.c
        ${BFC_ROOT}/src/hunger.c
        ${BFC_ROOT}/src/world.c
    )
    bfc_check(check_grave)
    add_test(NAME grave COMMAND check_grave)

    add_executable(check_hunger
        ${BFC_ROOT}/tests/check_hunger.c
        ${BFC_ROOT}/src/hunger.c
    )
    bfc_check(check_hunger)
    add_test(NAME hunger COMMAND check_hunger)

    add_executable(check_recipes
        ${BFC_ROOT}/tests/check_recipes.c
        ${BFC_ROOT}/src/inventory.c
        ${BFC_ROOT}/src/hunger.c
        ${BFC_ROOT}/src/world.c
    )
    bfc_check(check_recipes)
    add_test(NAME recipes COMMAND check_recipes)

    add_executable(check_chunkcodec
        ${BFC_ROOT}/tests/check_chunkcodec.c
        ${BFC_ROOT}/src/chunkcodec.c
    )
    bfc_check(check_chunkcodec)
    add_test(NAME chunkcodec COMMAND check_chunkcodec)

    add_executable(check_chunkqueue ${BFC_ROOT}/tests/check_chunkqueue.c)
    bfc_check(check_chunkqueue)
    target_link_libraries(check_chunkqueue PRIVATE blockforge_chunkqueue)
    add_test(NAME chunkqueue COMMAND check_chunkqueue)

    # Real threads, so only registered when the experimental path is built.
    if(BLOCKFORGE_ASYNC_CHUNKS)
        add_executable(check_chunkworker
            ${BFC_ROOT}/tests/check_chunkworker.c
            ${BFC_ROOT}/src/chunkworker.c
        )
        bfc_check(check_chunkworker)
        target_compile_definitions(check_chunkworker PRIVATE BG_ASYNC_CHUNKS)
        target_link_libraries(check_chunkworker PRIVATE Threads::Threads blockforge_chunkqueue)
        add_test(NAME chunkworker COMMAND check_chunkworker)
    endif()
endif()

# Copy runtime DLLs next to the executable so the build output is runnable.
if(WIN32)
    file(GLOB_RECURSE BFC_RUNTIME_DLLS
        "${DEPS_ROOT}/glew_deps/*.dll"
        "${DEPS_ROOT}/glfw_deps/*.dll")
    foreach(dll ${BFC_RUNTIME_DLLS})
        add_custom_command(TARGET blockforge POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${dll}" "$<TARGET_FILE_DIR:blockforge>")
    endforeach()
endif()
