file(GLOB_RECURSE HELLOWORLD_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.h")

add_executable(helloworld ${HELLOWORLD_SOURCES})
target_link_libraries(helloworld PRIVATE frost device graphics scene imgui)
target_include_directories(helloworld PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_definitions(helloworld PRIVATE
    FROST_EDITOR=$<BOOL:${FROST_EDITOR}>
    FROST_EXAMPLE_PROJECT="${CMAKE_CURRENT_SOURCE_DIR}")
if(MSVC)
    target_compile_options(helloworld PRIVATE /EHs-c-)
    target_compile_definitions(helloworld PRIVATE _HAS_EXCEPTIONS=0)
endif()
if(FROST_EDITOR)
    target_link_libraries(helloworld PRIVATE editor)
    foreach(tool scenec meshc texturec materialc)
        if(NOT TARGET ${tool})
            message(FATAL_ERROR "FROST_EDITOR requires ${tool}. Enable the graphics/scene compiler tools.")
        endif()
        add_dependencies(helloworld ${tool})
    endforeach()
    if(MSVC)
        set_target_properties(helloworld PROPERTIES WIN32_EXECUTABLE TRUE)
        target_link_options(helloworld PRIVATE /ENTRY:mainCRTStartup)
    endif()
endif()
add_custom_command(TARGET helloworld POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
    "${CMAKE_CURRENT_SOURCE_DIR}/runtime" "$<TARGET_FILE_DIR:helloworld>"
    VERBATIM)
set_target_properties(helloworld PROPERTIES
    FOLDER "frost/examples"
    VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/runtime")
