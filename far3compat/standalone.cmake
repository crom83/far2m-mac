# far3compat: build a FAR3 plugin for far2mac without building far2m.
#
# A plugin's CMakeLists.txt includes this file from far2m-mac's sources when
# far3_add_plugin() is not defined yet (i.e. it is not built as a part of
# far2m with -DFAR3_PLUGINS). Only what a plugin links is built: utils and
# far3compat_core. The plugin finds WinPort and far2m's API in the running
# far2mac. See far3compat/README.md, "Building a plugin on its own".
#
#   cmake_minimum_required(VERSION 3.18)
#   project(myplugin C CXX)
#   if (NOT COMMAND far3_add_plugin)
#       include(<far2m-mac>/far3compat/standalone.cmake)
#   endif()
#   far3_add_plugin(myplugin ...)

if (COMMAND far3_add_plugin)
	return()
endif()

get_filename_component(_f3c_far2m ${CMAKE_CURRENT_LIST_DIR}/.. ABSOLUTE)

# what far2m's top-level CMakeLists.txt sets for its parts
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if (NOT CMAKE_BUILD_TYPE)
	set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -fPIC -Wno-unused-function -D_FILE_OFFSET_BITS=64")
set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wall -std=c99 -fPIC -Wno-unused-function -D_FILE_OFFSET_BITS=64")
set(CMAKE_CXX_FLAGS_RELEASE "-O2")
set(CMAKE_C_FLAGS_RELEASE "-O2")
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_C_VISIBILITY_PRESET hidden)

set(FAR3TEST NO)
add_subdirectory(${_f3c_far2m}/utils ${CMAKE_BINARY_DIR}/far2m/utils)
add_subdirectory(${_f3c_far2m}/far3compat ${CMAKE_BINARY_DIR}/far2m/far3compat)
