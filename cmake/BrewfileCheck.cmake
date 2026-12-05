# macOS: warn when a formula from the Brewfile is not installed.
#
# Missing libraries do not fail the build: features that need them are just
# left out (e.g. NetRocks without SMB/SFTP when samba/libssh are absent), and
# the red line about it is easy to miss. This prints one warning listing what
# is missing. -DBREWFILE_STRICT=ON turns it into an error.
#
# A formula counts as installed when <brew prefix>/opt/<name> exists: that
# also covers aliases (openssl -> openssl@3) and is instant, unlike
# `brew bundle check`, which also complains about outdated formulas.

option(BREWFILE_STRICT "Fail configuration if a Brewfile formula is not installed" OFF)

function(far2mac_check_brewfile)
	set(brewfile "${CMAKE_SOURCE_DIR}/Brewfile")
	if (NOT EXISTS "${brewfile}")
		return()
	endif()

	find_program(BREW_EXECUTABLE brew)
	if (NOT BREW_EXECUTABLE)
		message(WARNING "Homebrew not found: cannot check the Brewfile dependencies")
		return()
	endif()
	execute_process(COMMAND "${BREW_EXECUTABLE}" --prefix
		OUTPUT_VARIABLE brew_prefix OUTPUT_STRIP_TRAILING_WHITESPACE
		RESULT_VARIABLE rc ERROR_QUIET)
	if (NOT rc EQUAL 0 OR NOT brew_prefix)
		return()
	endif()

	file(STRINGS "${brewfile}" lines REGEX "^[ \t]*brew[ \t]+\"")
	set(missing)
	foreach(line ${lines})
		if (line MATCHES "brew[ \t]+\"([^\"]+)\"")
			set(name "${CMAKE_MATCH_1}")
			get_filename_component(short "${name}" NAME) # tap/name -> name
			if (NOT EXISTS "${brew_prefix}/opt/${short}")
				list(APPEND missing "${name}")
			endif()
		endif()
	endforeach()

	if (missing)
		list(JOIN missing " " missing_str)
		set(msg "Brewfile formulas not installed: ${missing_str}\n"
			"Features that need them are left out of the build. Install them with:\n"
			"  brew bundle --file=${brewfile}\n"
			"(-DBREWFILE_STRICT=ON makes this an error)")
		if (BREWFILE_STRICT)
			message(FATAL_ERROR ${msg})
		else()
			message(WARNING ${msg})
		endif()
	else()
		message(STATUS "Brewfile: all formulas installed")
	endif()
endfunction()

far2mac_check_brewfile()
