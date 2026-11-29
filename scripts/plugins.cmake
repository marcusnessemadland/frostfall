add_subdirectory(${FROST_DIR}/plugins/device)
add_subdirectory(${FROST_DIR}/plugins/graphics)
add_subdirectory(${FROST_DIR}/plugins/imgui)
add_subdirectory(${FROST_DIR}/plugins/scene)

if(WIN32 AND FROST_EDITOR)
	add_subdirectory(${FROST_DIR}/plugins/editor)
endif()
