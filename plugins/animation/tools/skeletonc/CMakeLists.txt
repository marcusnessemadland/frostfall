add_executable(skeletonc skeletonc.cpp)
target_link_libraries(skeletonc PRIVATE animation_import)
set_target_properties(skeletonc PROPERTIES
	FOLDER "frost/plugins/animation/tools"
	OUTPUT_NAME "${FROST_TOOLS_PREFIX}skeletonc")
add_executable(frost::skeletonc ALIAS skeletonc)
