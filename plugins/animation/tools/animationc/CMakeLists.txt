add_executable(animationc animationc.cpp)
target_link_libraries(animationc PRIVATE animation_import)
set_target_properties(animationc PROPERTIES
	FOLDER "frost/plugins/animation/tools"
	OUTPUT_NAME "${FROST_TOOLS_PREFIX}animationc")
add_executable(frost::animationc ALIAS animationc)
