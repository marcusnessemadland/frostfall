set(BUILD_SHARED_LIBS OFF)
foreach(option tools fbx gltf samples tests howtos data)
	set(ozz_build_${option} OFF CACHE BOOL "Use Frost animation pipeline" FORCE)
endforeach()
if(MSVC AND (NOT CMAKE_MSVC_RUNTIME_LIBRARY OR CMAKE_MSVC_RUNTIME_LIBRARY MATCHES "DLL"))
	set(ozz_build_msvc_rt_dll ON)
endif()
add_subdirectory(3rdparty/ozz-animation EXCLUDE_FROM_ALL)

add_library(animation include/animation/animation.h include/animation/plugin.h
	src/animation.cpp src/archive.h)
target_include_directories(animation PUBLIC include)
target_link_libraries(animation PUBLIC frost PRIVATE ozz_animation)
set_target_properties(animation PROPERTIES FOLDER "frost/plugins/animation")

include(CMakeDependentOption)
cmake_dependent_option(FROST_BUILD_TOOLS_SKELETONC "Build skeleton compiler." ON
	"FROST_BUILD_TOOLS;NOT CMAKE_CROSSCOMPILING" OFF)
cmake_dependent_option(FROST_BUILD_TOOLS_ANIMATIONC "Build animation compiler." ON
	"FROST_BUILD_TOOLS;NOT CMAKE_CROSSCOMPILING" OFF)
if(FROST_BUILD_TOOLS_SKELETONC OR FROST_BUILD_TOOLS_ANIMATIONC)
	add_subdirectory(tools)
endif()
