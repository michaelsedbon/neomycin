# CMake build system for CMatrix

cmake_minimum_required(VERSION 3.10)

project(DNAMatrix LANGUAGES C)
set(VERSION "2.0-dna1")

include(GNUInstallDirs)

# These are relative to CMAKE_INSTALL_PREFIX
# which by default is "/usr/local"
set(CONSOLE_FONTS_DIRS "share/consolefonts" "lib/kbd/consolefonts")
set(X_FONTS_DIRS "lib/X11/fonts/misc" "X11R6/lib/X11/fonts/misc" "share/fonts/X11/misc")

set(MKFONTDIR "/usr/bin/mkfontdir")

message(STATUS "Looking for include file config.h")
if(NOT EXISTS "${CMAKE_SOURCE_DIR}/config.h")
    add_definitions(-DEXCLUDE_CONFIG_H)
    message(STATUS "Looking for include file config.h - missing")
else()
    message(STATUS "Looking for include file config.h - found")
endif()

# configure_file(config.h.in config.h)

add_definitions(-DVERSION="${VERSION}")
if	(NOT WIN32)
	add_definitions(-DUSE_TIOCSTI)
endif	()

include(CheckIncludeFiles)
check_include_files("sys/ioctl.h" HAVE_SYS_IOCTL_H)
if	(HAVE_SYS_IOCTL_H)
	add_definitions(-DHAVE_SYS_IOCTL_H)
endif	()
check_include_files("unistd.h" HAVE_UNISTD_H)
if	(HAVE_UNISTD_H)
	add_definitions(-DHAVE_UNISTD_H)
endif	()
check_include_files("termios.h" HAVE_TERMIOS_H)
if	(HAVE_TERMIOS_H)
	add_definitions(-DHAVE_TERMIOS_H)
endif	()
check_include_files("termio.h" HAVE_TERMIO_H)
if	(HAVE_TERMIO_H)
	add_definitions(-DHAVE_TERMIO_H)
endif	()
check_include_files("getopt.h" HAVE_GETOPT_H)
if	(HAVE_GETOPT_H)
	add_definitions(-DHAVE_GETOPT_H)
endif	()

Set(CURSES_NEED_NCURSES TRUE)
Set(CURSES_NEED_WIDE TRUE)
find_package(Curses)

# FindCurses is unreliable about the header, in two different ways, and the
# failure only shows up on the platform you are not using:
#   * CMake 4 dropped the singular CURSES_INCLUDE_DIR this used to read.
#   * On macOS it finds libcurses but reports no include path at all, and on
#     MSYS2 the wide headers live in include/ncursesw, so neither platform
#     gets a -I from find_package alone. Linux never noticed, because
#     ncurses.h is in /usr/include and needs no -I.
# So look for the header directly and use whatever turns up.
find_path(DNAMATRIX_CURSES_INCLUDE_DIR ncurses.h
          PATH_SUFFIXES ncursesw ncurses)
include_directories(${CURSES_INCLUDE_DIRS} ${CURSES_INCLUDE_DIR}
                    ${DNAMATRIX_CURSES_INCLUDE_DIR})

if     (NOT CURSES_LIBRARIES)
	find_library(DNAMATRIX_CURSES_LIB NAMES ncursesw ncurses curses)
	set(CURSES_LIBRARIES ${DNAMATRIX_CURSES_LIB})
endif  ()

if     (NOT CURSES_LIBRARIES)
	message(FATAL_ERROR
		"No curses library found. Install a wide-character ncurses: "
		"libncursesw5-dev (Debian/Ubuntu), ncurses-devel (Fedora), "
		"brew install ncurses (macOS), or "
		"mingw-w64-ucrt-x86_64-ncurses (MSYS2).")
endif  ()

add_definitions(-DHAVE_NCURSES_H)

include(CheckSymbolExists)
list(APPEND CMAKE_REQUIRED_LIBRARIES ncurses)
check_symbol_exists(use_default_colors "ncurses.h" HAVE_USE_DEFAULT_COLORS)
if (HAVE_USE_DEFAULT_COLORS)
    add_definitions(-DHAVE_USE_DEFAULT_COLORS)
endif()

# Same checks as configure.ac. Without them a CMake build never calls
# resizeterm() on SIGWINCH, and -l always stops with "Unable to use both".
check_symbol_exists(resizeterm "ncurses.h" HAVE_RESIZETERM)
if (HAVE_RESIZETERM)
    add_definitions(-DHAVE_RESIZETERM)
endif()
check_symbol_exists(wresize "ncurses.h" HAVE_WRESIZE)
if (HAVE_WRESIZE)
    add_definitions(-DHAVE_WRESIZE)
endif()

# consolechars wins over setfont, as in configure.ac. cmatrix.c only tests
# whether these are defined, so the path itself is not passed on.
find_program(CONSOLECHARS consolechars HINTS /usr/sbin /sbin)
find_program(SETFONT setfont HINTS /usr/sbin /sbin)
if (CONSOLECHARS)
    message(STATUS "Console font tool: ${CONSOLECHARS}")
    add_definitions(-DHAVE_CONSOLECHARS)
elseif (SETFONT)
    message(STATUS "Console font tool: ${SETFONT}")
    add_definitions(-DHAVE_SETFONT)
else()
    message(STATUS "Console font tool: neither consolechars nor setfont found, -l will not work")
endif()

add_executable(dnamatrix cmatrix.c)

target_link_libraries(dnamatrix ${CURSES_LIBRARIES})

install(TARGETS dnamatrix DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES cmatrix.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)

# The X11 (xscreensaver) and Wayland (swayidle) screen saver wrappers.
if     (UNIX AND NOT APPLE)
	install(PROGRAMS
		"${CMAKE_SOURCE_DIR}/linux/dnamatrix-xscreensaver"
		"${CMAKE_SOURCE_DIR}/linux/dnamatrix-wayland"
		DESTINATION ${CMAKE_INSTALL_BINDIR})
endif  ()

if     (UNIX)
	foreach    (CONSOLE_FONTS_DIR ${CONSOLE_FONTS_DIRS})
		if     (IS_DIRECTORY "${CMAKE_INSTALL_PREFIX}/${CONSOLE_FONTS_DIR}")
			message(STATUS "Installing matrix console fonts to ${CMAKE_INSTALL_PREFIX}/${CONSOLE_FONTS_DIR}")
			install(FILES
				"${CMAKE_SOURCE_DIR}/matrix.fnt"
				"${CMAKE_SOURCE_DIR}/matrix.psf.gz"
				DESTINATION "${CONSOLE_FONTS_DIR}")
		endif  ()
	endforeach ()
	foreach    (X_FONTS_DIR ${X_FONTS_DIRS})
		if     (IS_DIRECTORY "${CMAKE_INSTALL_PREFIX}/${X_FONTS_DIR}")
			message(STATUS "Installing matrix X window fonts to ${CMAKE_INSTALL_PREFIX}/${X_FONTS_DIR}")
			install(FILES
				"${CMAKE_SOURCE_DIR}/mtx.pcf"
				DESTINATION "${X_FONTS_DIR}")
			install(CODE
				"message(STATUS \"Running mkfontdir ${CMAKE_INSTALL_PREFIX}/${X_FONTS_DIR} ...\")")
			install(CODE
				"execute_process(COMMAND \"${MKFONTDIR}\" \"${CMAKE_INSTALL_PREFIX}/${X_FONTS_DIR}\")")
			install(CODE
				"message(STATUS \"If this is the first time you have installed CMatrix you will probably have to restart X window in order to use the mtx.pcf font.\")")
		endif  ()
	endforeach ()
endif  ()
