add_library(scene
	src/scene.cpp
	include/scene/scene.h
	include/scene/plugin.h
)
target_link_libraries(scene PUBLIC frost)
target_include_directories(scene PUBLIC
	$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
	$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
if(MSVC)
	target_compile_options(scene PRIVATE /EHs-c-)
	target_compile_definitions(scene PRIVATE _HAS_EXCEPTIONS=0)
endif()
set_target_properties(scene PROPERTIES FOLDER "frost/plugins/scene")
