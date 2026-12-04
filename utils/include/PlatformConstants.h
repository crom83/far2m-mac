#pragma once

#define APP_BASENAME "far2m"

// far2m-mac ships as far2mac.app: its own settings/caches (~/.config/far2mac),
// temp folder and window title, apart from an original far2m on the same Mac.
// APP_BASENAME stays: install layout (lib/far2m, share/far2m) and helper scripts.
#ifdef __APPLE__
# define APP_PROFILE_NAME "far2mac"
# define APP_TITLE "far2mac"
#else
# define APP_PROFILE_NAME APP_BASENAME
# define APP_TITLE APP_BASENAME
#endif

#ifdef _WIN32
# define GOOD_SLASH	'\\'
# define LGOOD_SLASH	L'\\'
# define WGOOD_SLASH	L"\\"
# define NATIVE_EOL		"\r\n"
# define NATIVE_EOLW		L"\r\n"
# define NATIVE_EOL2		"\r\0\n\0"
#else
# define GOOD_SLASH	'/'
# define LGOOD_SLASH	L'/'
# define WGOOD_SLASH	L"/"
# define NATIVE_EOL		"\n"
# define NATIVE_EOLW		L"\n"
# define NATIVE_EOL2		"\n\0"
#endif

#define DEVNULL		"/dev/null"
#define DEVNULLW	L"/dev/null"

