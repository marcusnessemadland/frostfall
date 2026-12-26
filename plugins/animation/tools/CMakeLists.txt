add_library(animation_import STATIC gltf/compiler.cpp gltf/compiler.h gltf/3rdparty/gltf_importer.h)
target_include_directories(animation_import PRIVATE
	../3rdparty/ozz-animation/src/animation/offline/gltf)
target_link_libraries(animation_import PRIVATE animation ozz_animation_offline)
set_target_properties(animation_import PROPERTIES FOLDER "frost/plugins/animation/tools")

if(FROST_BUILD_TOOLS_SKELETONC)
	add_subdirectory(skeletonc)
endif()
if(FROST_BUILD_TOOLS_ANIMATIONC)
	add_subdirectory(animationc)
endif()
