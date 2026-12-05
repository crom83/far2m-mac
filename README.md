> [!IMPORTANT]
> **far2mac is FAR Manager for macOS**: a native windowed Mac app, `far2mac.app`, built on
> [far2m](https://github.com/shmuz/far2m). The project targets Macs only; Linux and BSD are not a
> goal here, please use the upstream projects below for them.
>
> Credits and lineage:
> - [**far2m**](https://github.com/shmuz/far2m) by shmuz — the base of this project: far2l with the
>   FAR3 macro system (LuaMacro) and extended FAR3-style plugin API;
> - [**far2l**](https://github.com/elfmz/far2l) by elfmz and contributors — the Linux/macOS port of FAR Manager v2 that far2m is forked from;
> - [**FAR Manager**](https://www.farmanager.com/) — the original file manager by Eugene Roshal and FAR Group.
>
> Made for the Mac:
> - **A real Mac app** (wxWidgets GUI backend, `brew install wxwidgets`): its own window, gets every
>   key combination directly from macOS, remembers its window size and position as soon as they
>   change. Keys missing on Mac keyboards come with Fn: Fn+↑/↓ = PgUp/PgDn, Fn+←/→ = Home/End,
>   Fn+Delete = Delete; Cmd works as Ctrl (Cmd+Fn+↓ = Ctrl+PgDn), except the usual Mac ones:
>   Cmd+N opens a new window, Cmd+Q quits, Cmd+H hides, Cmd+M minimizes.
> - **Finder integration**: open folders and files in far2mac from Finder: "Open in far2mac" in the
>   context menu (Services), "Open With" for folders, the Dock icon; drag files from Finder onto a
>   panel (copy or move) and from a panel out to Finder.
> - **Clipboard with files**: Cmd+C on a panel puts the files on the clipboard as well as their
>   names, so Finder can paste them; Cmd+V / Cmd+Option+V pastes files copied in Finder into the
>   panel (copy / move), once turned on in Options > Panel settings.
> - **Space** on an empty command line opens the current file in macOS **Quick Look**; the preview
>   follows the panel cursor, like in Finder. On plugin panels (NetRocks, archives) the file is
>   fetched into a temporary folder first, as for Ctrl+Q (files up to 128 MB).
> - **Finder tools** in the Files menu (F9): Show in Finder, Get Info and Send via AirDrop for the
>   selected files, Open in Terminal for the panel's folder; **Finder tags**: set them there, see
>   them as a colored mark before the name, live as they change in Finder.
> - **Find with Spotlight** (Finder tools): by file name, by name and contents or by Finder tag,
>   in the panel's folder or on the whole Mac; instant, results in a temporary panel.
> - **Copy (F5) the way Finder does it**: keeps Finder tags, comments and other extended
>   attributes, and makes an instant APFS clone on the same volume (on by default in a new
>   profile; the F5 dialog checkboxes turn them on in an existing one).
> - **Delete to Trash** the way Finder does it: fast, and Finder's Put Back works.
> - **Progress on the Dock icon** while copying, moving or deleting, and macOS notifications when a
>   long operation or command ends in the background (Options > Notifications settings).
> - **Location menu (Alt+F1/F2) as in Finder**: volumes Finder hides are left out, volume names
>   ("Macintosh HD") in the third column, Del ejects a volume like Finder's Eject.
> - **NetRocks made usable on the Mac** (network panels: SMB, SFTP, FTP, NFS, WebDAV, S3):
>   - **SMB servers found as Finder finds them**: an SMB site with an empty host lists the
>     servers of the network via Bonjour, so Macs and NASes show up (the old SMB1/NetBIOS
>     browsing misses most of them);
>   - entering a server **asks for login and password** when it needs them, instead of failing
>     with a directory error;
>   - **passwords in the macOS Keychain, shared with Finder**: a server Finder already knows
>     opens without asking; a password typed in NetRocks is saved there (a "Save in Keychain"
>     checkbox in the login dialog) and Finder uses it too;
>   - **bookmarks** of such servers and their folders work;
>   - Quick Look (Space) on NetRocks panels; Ctrl+Q quick view fetches only the start of a file,
>     so a folder of videos on a NAS doesn't stall far.
>
>   The protocols need their libraries from Homebrew (`brew bundle` installs everything from the
>   `Brewfile`); a protocol whose library is missing is left out of the build, and CMake now warns
>   about any missing Brewfile formula.
> - Lua plugins from [**luafar2m**](https://github.com/shmuz/luafar2m) by shmuz (lfsearch, lfhistory,
>   lf4ed, lftmp, luapanel, polygon, highlight, filegen) are built and bundled together with far2mac.
>   luafar2m lives unmodified in `luafar2m/` as a git subtree; the build glue is in
>   `plugins/luafar2m/CMakeLists.txt`. Disable with `-DLUAFAR2M=no`, single plugins with e.g.
>   `-DPOLYGON=no`. Polygon needs `brew install sqlite`. To update from upstream:
>   `git subtree pull --prefix=luafar2m https://github.com/shmuz/luafar2m.git main --squash`.
> - **FAR Manager 3 plugins**: plugins written for the FAR3 API on Windows build from their own
>   sources and run in far2mac through the `far3compat` adapter, which also covers the Win32/ATL
>   bits such plugins use (threads, COM ports, `CString`...). A plugin builds on its own
>   (`cmake -S far2mac -B build`, fetching the adapter) or with far2mac
>   (`-DFAR3_PLUGINS=<plugin dirs>`), into the personal plugins folder
>   `~/Library/Application Support/far2mac/Plugins`. Ported so far:
>   [farflipper](https://github.com/crom83/farflipper/blob/master/far2mac/README.md) (Flipper Zero file manager),
>   [FarDroid](https://github.com/crom83/FarDroid/blob/master/far2mac/README.md) (Android devices over adb).
>   See [far3compat/README.md](far3compat/README.md).
>
> Notes:
> - Settings, history and macros live in `~/.config/far2mac`, apart from an original far2m on the
>   same Mac (bundle id `io.github.crom83.far2mac`).
> - Running inside a terminal emulator is not a goal: the TTY backend stays only for automated
>   tests (`far2mac --tty lm:test`) and for use over SSH.
> - Local builds can be signed with your own certificate, so macOS keeps its privacy permissions
>   (Downloads, Desktop, Finder automation) across rebuilds:
>   `cmake -DMACOS_CODESIGN_IDENTITY="<SHA-1 from security find-identity -v -p codesigning>" ...`
> - **ArcLite** needs the 7-Zip library `7z.so`/`7z.dylib`, which is not bundled:
>   `brew install p7zip` provides `/opt/homebrew/lib/p7zip/7z.so`, where ArcLite finds it.
>
> The original far2m README follows below.

---

# far2m
A fork of far2l (https://github.com/elfmz/far2l)

Linux fork of FAR Manager v2 (http://farmanager.com/)

Works also on macOS and BSD (not tested on regular manner)

BETA VERSION.
**Use at your own risk!**

#### Included plug-ins
Advanced compare, Align block, ArcLite, Auto wrap, Calculator, Draw lines, EditCase,
Editor autocomplete, FarColorer, FileCase, HlfViewer, Incremental search,
Inside, LuaMacro, MultiArc, NetCfg, NetRocks, OpenWith, Python, SimpleIndent, TmpPanel.

#### Some project-related links
* Additional plugins and macros for far2m: [luafar2m](https://github.com/shmuz/luafar2m)
* [PPA builds](https://launchpad.net/~far2l-team/+archive/ubuntu/lua)
* [FAR2M File Manager — portable build](https://github.com/spvkgn/far2m-portable)
* [Portable far2m build script](https://github.com/sorcodiv/far2m-build)

#### License: GNU/GPLv2

### Used code from projects

* FAR for Windows and some of its plugins
* WINE
* ANSICON
* Portable UnRAR
* 7z ANSI-C Decoder
* utf-cpp by ww898

## Contributing, Hacking
#### Required dependencies

* libwxgtk3.0-gtk3-dev (or libwxgtk3.2-dev in newer distributions, or libwxgtk3.0-dev in older ones, optional - needed for GUI backend, not needed with -DUSEWX=no)
* libx11-dev (optional - needed for X11 extension that provides better UX for TTY backend wherever X11 is available)
* libxi-dev (optional - needed for X11/Xi extension that provides best UX for TTY backend wherever X11 Xi extension is available)
* libxml2-dev (optional - needed for Colorer plugin, not needed with -DCOLORER=no)
* libuchardet-dev
* libssh-dev (optional - needed for NetRocks/SFTP)
* libssl-dev (optional - needed for NetRocks/FTPS)
* libsmbclient-dev (optional - needed for NetRocks/SMB)
* libnfs-dev (optional - needed for NetRocks/NFS)
* libneon27-dev (or later, optional - needed for NetRocks/WebDAV)
* libarchive-dev (optional - needed for better archives support in multiarc)
* libicu-dev (optional - needed if used non-default ICU_MODE, see `-DICU_MODE` command line option)
* libluajit-5.1-dev
* uuid-dev
* cmake ( >= 3.5 )
* pkg-config
* g++
* git (needed for downloading source code)

#### Or simply on Debian/Ubuntu:
``` sh
apt-get install libwxgtk3.0-gtk3-dev libx11-dev libxi-dev libxml2-dev libuchardet-dev libssh-dev libssl-dev libsmbclient-dev libnfs-dev libneon27-dev libarchive-dev libluajit-5.1-dev uuid-dev cmake g++ git

```
In older distributives: use libwxgtk3.0-dev instead of libwxgtk3.0-gtk3-dev

#### Clone and Build
 * Clone current master `git clone https://github.com/shmuz/far2m`
 * Prepare build directory:
``` sh
mkdir -p far2m/_build
cd far2m/_build
```

 * Build:
_with make:_
``` sh
cmake -DUSEWX=yes -DCMAKE_BUILD_TYPE=Release ..
make -j$(nproc --all)
```
_or with ninja (you need **ninja-build** package installed)_
``` sh
cmake -DUSEWX=yes -DCMAKE_BUILD_TYPE=Release -G Ninja ..
ninja
```

 * If above commands finished without errors - you may also install far2m, _with make:_ `sudo make install` _or with ninja:_ `sudo ninja install`

 * Also its possible to create far2m_2.X.X_ARCH.deb or ...tar.gz packages in `_build` directory by running `cpack` command

##### Additional build configuration options:

To build without WX backend (console version only): change -DUSEWX=yes to -DUSEWX=no also in this case dont need to install libwxgtk\*-dev package

To force-disable TTY|X and TTY|Xi backends: add argument -DTTYX=no; to disable only TTY|Xi - add argument -DTTYXI=no

To eliminate libuchardet requirement to reduce far2m dependencies by cost of losing automatic charset detection functionality: add -DUSEUCD=no

By default far2m uses pre-generated "hardcoded" UNICODE characters properties. But this can be changed by specifying -DICU_MODE when configuring cmake:
 `-DICU_MODE=prebuilt` - is a described above default implementaion. Most dependency-less option.
 `-DICU_MODE=build` - re-generate characters properties during build by using libicu available on build system, but it still not required to be present on target.
 `-DICU_MODE=runtime` - obtain properties at runtime (that can be bit slower) using libicu that required to be present on target system.

To build with Python plugin: add argument `-DPYTHON=yes`
but you must have installed additional packages within yours system:
python3-dev,
python3-cffi

There're also options to toggle other plugins build in same way: ALIGN AUTOWRAP CALC COLORER COMPARE DRAWLINE EDITCASE EDITORCOMP FARFTP FILECASE INCSRCH INSIDE MULTIARC NETROCKS SIMPLEINDENT TMPPANEL

### Useful 3rd-party extras

 * Fork of Putty (Windows SSH client) with added far2l TTY extensions support (fluent keypresses, clipboard sharing etc): https://github.com/unxed/putty4far2l
 * Similar fork of Kitty: https://github.com/mihmig/KiTTY

## Notes on porting

I (elfmz) implemented/borrowed from WINE some commonly used WinAPI functions. They are all declared in WinPort/WinPort.h and corresponding defines can be found in WinPort/WinCompat.h (both are included by WinPort/windows.h). Note that this stuff may not be 1-to-1 to corresponding Win32 functionality also doesn't provide full-UNIX functionality, but it simplifies porting and can be considered as temporary scaffold.

However, only the main executable is linked statically to WinPort, although it also _exports_ WinPort functionality, so plugins use it without the neccessity to bring their own copies of this code. This is the reason that each plugin's binary should not statically link to WinPort.

While FAR internally is UTF16 (because WinPort contains UTF16-related stuff), native Linux wchar_t size is 4 bytes (rather than 2 bytes) so potentially Linux FAR may be fully UTF32-capable console interaction in the future, but while it uses Win32-style UTF16 functions it does not. However, programmers need to be aware that wchar_t is not 2 bytes long anymore.

Inspect all printf format strings: unlike Windows, in Linux both wide and multibyte printf-like functions have the same multibyte and wide specifiers. This means that %s is always multibyte while %ls is always wide. So, any %s used in wide-printf-s or %ws used in any printf should be replaced with %ls.

Update from 27aug: now it's possible by defining WINPORT_DIRECT to avoid renaming used Windows API and also to avoid changing format strings as swprintf will be intercepted by a compatibility wrapper.

## Plugin API

Plugins API based on FAR Manager v2 plus following changes:

### Added following entries to FarStandardFunctions:

* `int Execute(const wchar_t *CmdStr, unsigned int ExecFlags);`
...where ExecFlags - combination of values of EXECUTEFLAGS.
Executes given command line, if EF_HIDEOUT and EF_NOWAIT are not specified then command will be executed on far2l virtual terminal.

* `int ExecuteLibrary(const wchar_t *Library, const wchar_t *Symbol, const wchar_t *CmdStr, unsigned int ExecFlags)`
Executes given shared library symbol in separate process (process creation behaviour is the same as for Execute).
symbol function must be defined as: `int 'Symbol'(int argc, char *argv[])`

* `void DisplayNotification(const wchar_t *action, const wchar_t *object);`
Shows (depending on settings - always or if far2l in background) system shell-wide notification with given title and text.

* `int DispatchInterThreadCalls();`
far2l supports calling APIs from different threads by marshalling API calls from non-main threads into main one and dispatching them on main thread at certain known-safe points inside of dialog processing loops. DispatchInterThreadCalls() allows plugin to explicitely dispatch such calls and plugin must use it periodically in case it blocks main thread with some non-UI activity that may wait for other threads.

* `void BackgroundTask(const wchar_t *Info, BOOL Started);`
If plugin implements tasks running in background it may invoke this function to indicate about pending task in left-top corner.
Info is a short description of task or just its owner and must be same string when invoked with Started TRUE or FALSE.

### Added following commands into FILE_CONTROL_COMMANDS:
* `FCTL_GETPANELPLUGINHANDLE`
Can be used to interract with plugin that renders other panel.
`hPlugin` can be set to `PANEL_ACTIVE` or `PANEL_PASSIVE`.
`Param1` ignored.
`Param2` points to value of type `HANDLE`, call sets that value to handle of plugin that renders specified panel or `INVALID_HANDLE_VALUE`.

### Added following plugin-exported functions:
* `int MayExitFARW();`
far2l asks plugin if it can exit now. If plugin has some background tasks pending it may block exiting of far2l, however it highly recommended to give user choice using UI prompt.

### Added following dialog messages:
* `DM_GETCOLOR` - retrieves get current color attributes of selected dialog item
* `DM_SETCOLOR` - changes current color attributes of selected dialog item

## Known issues:
* Only valid translations are English, Russian and Ukrainian, all other languages require deep correction.
* Characters that occupy more than single cell or diacritic-like characters are rendered buggy, that means Chinese and Japanese texts are hardly readable in some cases.

## SAST Tools

[PVS-Studio](https://pvs-studio.com/en/pvs-studio/?utm_source=website&utm_medium=github&utm_campaign=open_source) - static analyzer for C, C++, C#, and Java code.
