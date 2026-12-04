# Builds Lua plugins from the luafar2m subtree (github.com/shmuz/luafar2m)
# as part of the far2m build. The subtree itself is kept unmodified, so
# `git subtree pull --prefix=luafar2m luafar2m main --squash` stays conflict-free:
# everything far2m-specific (paths, macOS linking, sqlite lookup) lives here.

cmake_minimum_required (VERSION 3.13)
cmake_policy(SET CMP0079 NEW)   # target_link_libraries() on targets from subdirs

set(LF2M_ROOT "${CMAKE_SOURCE_DIR}/luafar2m")

# Variables the luafar2m plugin CMakeLists expect from its own top-level file
set(FARSOURCE "${CMAKE_SOURCE_DIR}")
set(LUA_SHARE "${FARSOURCE}/luafar/lua_share")
set(INSTALL_DIR "${INSTALL_DIR}/Plugins/luafar")

include_directories(${LIBLUA_INCLUDE_DIRS})
include_directories(${FARSOURCE}/WinPort)

add_executable (minilua ${LF2M_ROOT}/Plugins/_common/minilua.c)
target_link_libraries(minilua PRIVATE ${LIBLUA_LIBRARIES})

# macOS: the system sqlite lacks sqlite3_load_extension, and other copies
# (e.g. Mono's headers) may be picked up first: prefer Homebrew's sqlite.
if (${CMAKE_SYSTEM_NAME} MATCHES "Darwin" AND NOT DEFINED SQLITE3_INCLUDE_DIR)
    foreach(prefix /opt/homebrew/opt/sqlite /usr/local/opt/sqlite)
        if (EXISTS "${prefix}/include/sqlite3.h")
            set(SQLITE3_INCLUDE_DIR "${prefix}/include" CACHE PATH "")
            set(SQLITE3_LIBRARY "${prefix}/lib/libsqlite3.dylib" CACHE FILEPATH "")
            break()
        endif()
    endforeach()
endif()

function(AddLuaPlugin Name Active)
  string(TOUPPER ${Name} Var)
  if ((DEFINED ${Var} AND ${Var}) OR (NOT DEFINED ${Var} AND ${Active}))
      message(STATUS "${Var} lua plugin enabled")
      add_subdirectory(${LF2M_ROOT}/Plugins/${Name} ${CMAKE_CURRENT_BINARY_DIR}/${Name})
      if (${CMAKE_SYSTEM_NAME} MATCHES "Darwin")
          # luaplug.c needs luafar.so; WINPORT_* come from the far2m executable
          target_link_libraries(${Name} luafar)
          target_link_options(${Name} PRIVATE -Wl,-undefined,dynamic_lookup)
      endif()
      add_dependencies(${Name} minilua)
  else()
      message(STATUS "${ColorRed}${Var} lua plugin disabled, use -D${Var}=yes if you need it${ColorNormal}")
  endif()
endfunction()

AddLuaPlugin( filegen     1 )
AddLuaPlugin( highlight   1 )
AddLuaPlugin( lf4ed       1 )
AddLuaPlugin( lfhistory   1 )
AddLuaPlugin( lfsearch    1 )
AddLuaPlugin( lftmp       1 )
AddLuaPlugin( luapanel    1 )
AddLuaPlugin( macro2lua   0 )

set(CMAKE_MODULE_PATH ${LF2M_ROOT}/cmake/modules ${CMAKE_MODULE_PATH})
if (NOT DEFINED POLYGON OR POLYGON OR SQLARC)
    find_package(Sqlite3)
endif()
if (NOT DEFINED POLYGON OR POLYGON)
    if (SQLITE3_FOUND)
        AddLuaPlugin(polygon 1)
    else()
        message(STATUS "${ColorRed}POLYGON lua plugin disabled: sqlite3 not found (brew install sqlite)${ColorNormal}")
    endif()
endif()
if (SQLARC)
    if (SQLITE3_FOUND)
        AddLuaPlugin(sqlarc 1)
    else()
        message(STATUS "${ColorRed}SQLARC lua plugin disabled: sqlite3 not found${ColorNormal}")
    endif()
endif()
