# far3compat: build FAR Manager 3 plugins for far2m.
#
# far3compat_core  - static library: FAR3 PluginStartupInfo/FSF over far2m's.
# far3_add_plugin() - builds a FAR3 plugin as a far2m one (see below).

project(far3compat CXX)

set(FAR3COMPAT_DIR ${CMAKE_CURRENT_SOURCE_DIR} CACHE INTERNAL "")
# far2m's tree: also when a plugin builds far3compat on its own (standalone.cmake)
get_filename_component(FAR2M_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/.. ABSOLUTE)
set(FAR2M_ROOT ${FAR2M_ROOT} CACHE INTERNAL "")

# FAR3 plugins go to far2mac's personal plugins folder (Options > Plugins
# configuration > personal plugins path; this is its default on macOS), one
# folder per plugin. far2m finds them there like any other plugin.
set(FAR2MAC_USER_PLUGINS_DIR "$ENV{HOME}/Library/Application Support/far2mac/Plugins"
	CACHE PATH "Where far3_add_plugin() puts the plugins it builds")

add_library(far3compat_core STATIC
	src/startup.cpp
	src/panels.cpp
	src/dialogs.cpp
	src/settings.cpp
)
set_target_properties(far3compat_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_features(far3compat_core PUBLIC cxx_std_17)
target_compile_definitions(far3compat_core PUBLIC WINPORT_DIRECT UNICODE FAR_DONT_USE_INTERNALS)
target_include_directories(far3compat_core
	PUBLIC  ${CMAKE_CURRENT_SOURCE_DIR}/include
	        ${FAR2M_ROOT}/WinPort
	        ${FAR2M_ROOT}/utils/include
	PRIVATE ${FAR2M_ROOT}/far/far2sdk)
target_link_libraries(far3compat_core PUBLIC utils)

# far3_add_plugin(<name>
#     SOURCES <files...>             plugin sources (FAR3 API)
#     DEF <file.def>                 the plugin's Windows .def: its EXPORTS list
#                                    tells which far2m entry points to provide
#     [INCLUDES <dirs...>]           extra include dirs (searched after far3compat's
#                                    FAR3 SDK, so a bundled old plugin.hpp is shadowed)
#     [DEFINES <defs...>]
#     [LANG <files...>]              .lng/.hlf files to install next to the plugin
#     [LIBS <libs...>]
#     [OPTIONS <compiler flags...>]) e.g. -fdelayed-template-parsing for MSVC-style templates
#
# The result is built as ${FAR2MAC_USER_PLUGINS_DIR}/<name>/<name>.far-plug-wide.
function(far3_add_plugin NAME)
	cmake_parse_arguments(P "" "DEF" "SOURCES;INCLUDES;DEFINES;LANG;LIBS;OPTIONS" ${ARGN})

	file(STRINGS ${P_DEF} def_lines)
	set(have)
	foreach(l ${def_lines})
		string(STRIP "${l}" l)
		if (l MATCHES "^([A-Za-z_][A-Za-z0-9_]*W)$")
			list(APPEND have F3C_HAVE_${CMAKE_MATCH_1})
		endif()
	endforeach()

	add_library(${NAME} MODULE ${P_SOURCES} ${FAR3COMPAT_DIR}/src/exports.cpp)
	target_link_libraries(${NAME} PRIVATE far3compat_core ${P_LIBS})
	target_include_directories(${NAME} PRIVATE
		${FAR3COMPAT_DIR}/include ${FAR3COMPAT_DIR}/src ${FAR2M_ROOT}/far/far2sdk ${P_INCLUDES})
	target_compile_definitions(${NAME} PRIVATE ${have} ${P_DEFINES})
	# Every plugin source sees far3compat.h first (Win32 gaps, export renames).
	target_compile_options(${NAME} PRIVATE
		"SHELL:-include ${FAR3COMPAT_DIR}/include/far3compat.h"
		-fvisibility=hidden
		${P_OPTIONS})
	set_target_properties(${NAME} PROPERTIES
		LIBRARY_OUTPUT_DIRECTORY "${FAR2MAC_USER_PLUGINS_DIR}/${NAME}"
		PREFIX ""
		SUFFIX ".far-plug-wide")
	if (APPLE)
		target_link_options(${NAME} PRIVATE -undefined dynamic_lookup)
	endif()

	foreach(f ${P_LANG})
		get_filename_component(fn ${f} NAME)
		add_custom_command(TARGET ${NAME} POST_BUILD
			COMMAND ${CMAKE_COMMAND} -E copy_if_different ${f} "${FAR2MAC_USER_PLUGINS_DIR}/${NAME}/${fn}")
	endforeach()
endfunction()

# Far3Test: checks the adapter (far3compat/test/Far3Test). -DFAR3TEST=no to skip.
if (NOT DEFINED FAR3TEST OR FAR3TEST)
	add_subdirectory(test/Far3Test)
endif()
