add_executable(scenec scenec.cpp)
target_link_libraries(scenec PRIVATE scene)
target_include_directories(scenec PRIVATE "${FROST_DIR}/plugins/graphics/include")
set_target_properties(scenec PROPERTIES
	FOLDER "frost/plugins/editor/tools"
	OUTPUT_NAME "${FROST_TOOLS_PREFIX}scenec"
)
add_executable(frost::scenec ALIAS scenec)

if(MSVC)
	target_compile_options(scenec PRIVATE /EHsc)
endif()
