# Dear ImGui is compiled directly into the plugin, using the sources bundled with bgfx.
set(DEAR_IMGUI_DIR "${BGFX_DIR}/3rdparty/dear-imgui")

file(GLOB_RECURSE IMGUI_SOURCES
	"${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
	"${CMAKE_CURRENT_SOURCE_DIR}/src/*.h"
	"${CMAKE_CURRENT_SOURCE_DIR}/include/*.h"
)
file(GLOB IMGUI_SHADERS CONFIGURE_DEPENDS
	"${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.h"
	"${CMAKE_CURRENT_SOURCE_DIR}/shaders/*.sc"
)

add_library(imgui
	${IMGUI_SOURCES}
	${IMGUI_SHADERS}
	${DEAR_IMGUI_DIR}/imgui.cpp
	${DEAR_IMGUI_DIR}/imgui_draw.cpp
	${DEAR_IMGUI_DIR}/imgui_tables.cpp
	${DEAR_IMGUI_DIR}/imgui_widgets.cpp
	${DEAR_IMGUI_DIR}/imgui_demo.cpp
)
target_link_libraries(imgui
	PUBLIC
		frost
		device
		graphics
		bgfx
		bx
	PRIVATE
		SDL3::SDL3
)
target_include_directories(imgui
	PUBLIC
		$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
		$<BUILD_INTERFACE:${DEAR_IMGUI_DIR}>
		$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
	PRIVATE
		${CMAKE_CURRENT_SOURCE_DIR}/shaders
		${BGFX_DIR}/examples/common/imgui
		${BGFX_DIR}/3rdparty
)
target_compile_definitions(imgui PUBLIC IMGUI_USER_CONFIG="imgui/config.h")
if(MSVC)
	target_compile_options(imgui PRIVATE /EHs-c-)
	target_compile_definitions(imgui PRIVATE _HAS_EXCEPTIONS=0)
endif()
set_target_properties(imgui PROPERTIES FOLDER "frost/plugins/imgui")
