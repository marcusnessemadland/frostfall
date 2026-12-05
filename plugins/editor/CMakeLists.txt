cmake_dependent_option(FROST_BUILD_TOOLS_SCENEC "Build scene compiler." ON
	"FROST_BUILD_TOOLS;NOT CMAKE_CROSSCOMPILING" OFF)
cmake_dependent_option(FROST_BUILD_TOOLS_UNREALC "Build Unreal glTF scene converter." ON
	"FROST_BUILD_TOOLS;NOT CMAKE_CROSSCOMPILING" OFF)
add_subdirectory(tools)

if(NOT WIN32 OR NOT FROST_EDITOR)
    return()
endif()

find_program(FROST_DOTNET dotnet REQUIRED)
get_filename_component(FROST_DOTNET_ROOT "${FROST_DOTNET}" DIRECTORY)
file(GLOB FROST_NETHOST_DIRS "${FROST_DOTNET_ROOT}/packs/Microsoft.NETCore.App.Host.win-x64/*/runtimes/win-x64/native")
list(SORT FROST_NETHOST_DIRS COMPARE NATURAL ORDER DESCENDING)
if(NOT FROST_NETHOST_DIRS)
    message(FATAL_ERROR "FROST_EDITOR requires the .NET 10 Windows x64 SDK.")
endif()
list(GET FROST_NETHOST_DIRS 0 FROST_NETHOST_DIR)

set(FROST_EDITOR_UI "${CMAKE_CURRENT_SOURCE_DIR}/ui/Frost.Editor.csproj")
set(FROST_EDITOR_MANAGED_OUTPUT "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/editor")
file(GLOB_RECURSE FROST_EDITOR_UI_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/*.cs"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/*.csproj"
    "${CMAKE_CURRENT_SOURCE_DIR}/ui/*.xaml")
set(FROST_EDITOR_UI_STAMP "${FROST_EDITOR_MANAGED_OUTPUT}/editor_ui.stamp")
add_custom_command(OUTPUT "${FROST_EDITOR_UI_STAMP}"
    # Let the installed dotnet SDK resolve its own paths instead of inheriting IDE overrides.
    COMMAND "${CMAKE_COMMAND}" -E env
        --unset=MSBuildSDKsPath
        --unset=DOTNET_MSBUILD_SDK_RESOLVER_SDKS_DIR
        "DOTNET_CLI_HOME=${CMAKE_CURRENT_BINARY_DIR}/dotnet"
        "NUGET_PACKAGES=${CMAKE_CURRENT_BINARY_DIR}/packages"
        "DOTNET_CLI_TELEMETRY_OPTOUT=1"
        "DOTNET_GENERATE_ASPNET_CERTIFICATE=false"
        "LIB="
        "${FROST_DOTNET}" build "${FROST_EDITOR_UI}"
        --no-incremental
        --configuration "$<IF:$<CONFIG:Debug>,Debug,Release>"
        --output "${FROST_EDITOR_MANAGED_OUTPUT}"
        "-p:BaseIntermediateOutputPath=${CMAKE_CURRENT_BINARY_DIR}/obj/"
        --verbosity minimal
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${FROST_NETHOST_DIR}/nethost.dll" "${FROST_EDITOR_MANAGED_OUTPUT}/nethost.dll"
    COMMAND "${CMAKE_COMMAND}" -E touch "${FROST_EDITOR_UI_STAMP}"
    DEPENDS ${FROST_EDITOR_UI_SOURCES} "${FROST_NETHOST_DIR}/nethost.dll"
    COMMENT "Building the editor UI"
    VERBATIM
)

add_library(editor STATIC src/editor.cpp src/session.cpp src/documents.cpp src/api.cpp src/viewport.cpp
    src/session.h src/assets.h src/wire.h include/editor/editor.h include/editor/plugin.h
    "${FROST_EDITOR_UI_STAMP}")
target_include_directories(editor PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include" PRIVATE
    "${FROST_NETHOST_DIR}"
    "${FROST_DIR}/plugins/graphics/3rdparty/bgfx/bgfx/3rdparty"
    "${FROST_DIR}/plugins/graphics/3rdparty/bgfx/bgfx/examples/common")
target_link_libraries(editor PUBLIC frost device graphics scene PRIVATE imgui bgfx bx SDL3::SDL3 user32 ole32 shell32)
target_compile_definitions(editor PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
if(MSVC)
    target_compile_options(editor PRIVATE /EHsc /utf-8)
endif()
set_target_properties(editor PROPERTIES FOLDER "frost/plugins/editor")

option(FROST_BUILD_EDITOR_TESTS "Build native editor integration tests." OFF)
if(FROST_BUILD_EDITOR_TESTS)
    if(NOT TARGET scenec OR NOT TARGET texturec OR NOT TARGET meshc OR NOT TARGET materialc)
        message(FATAL_ERROR "Editor integration tests require the scene, texture, mesh and material compilers.")
    endif()
    add_executable(editor_tests tests/editor.cpp)
    target_link_libraries(editor_tests PRIVATE editor imgui bgfx SDL3::SDL3)
    target_include_directories(editor_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${FROST_DIR}/plugins/graphics/3rdparty/bgfx/bgfx/3rdparty")
    target_compile_definitions(editor_tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_options(editor_tests PRIVATE /EHsc /utf-8)
    add_dependencies(editor_tests scenec texturec meshc materialc)
    set_target_properties(editor_tests PROPERTIES FOLDER "frost/plugins/editor/tests")
    enable_testing()
    add_test(NAME editor_native COMMAND editor_tests)
endif()
