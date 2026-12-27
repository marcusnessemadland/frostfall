add_executable(collisionc collisionc.cpp)
target_include_directories(collisionc PRIVATE ../../3rdparty/cgltf)
target_link_libraries(collisionc PRIVATE physics Jolt)
set_target_properties(collisionc PROPERTIES FOLDER "frost/plugins/physics/tools"
	OUTPUT_NAME "${FROST_TOOLS_PREFIX}collisionc" XCODE_GENERATE_SCHEME TRUE)
