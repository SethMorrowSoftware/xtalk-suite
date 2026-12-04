# Prepares the pinned FreeTDS checkout for mssqlxt's build. Run by
# CMakeLists.txt as ExternalProject's PATCH_COMMAND, in the source folder:
#   cmake -DGENERATED=<this folder>/generated -P prepare.cmake
#
# Each edit names the exact text it replaces and FAILS if that text is not
# there, so a FreeTDS bump that moved it stops here instead of building
# something else. Every edit is plain CMake, so no platform needs git, patch,
# Perl or gperf to build FreeTDS.

function(xt_replace file old new why)
    file(READ "${file}" text)
    string(FIND "${text}" "${old}" at)
    if(at EQUAL -1)
        message(FATAL_ERROR "mssqlxt: ${file} no longer holds the text to replace (${why}); "
                            "re-read src/freetds/prepare.cmake against the new FreeTDS")
    endif()
    string(REPLACE "${old}" "${new}" text "${text}")
    file(WRITE "${file}" "${text}")
endfunction()

# 1. No Kerberos. FreeTDS's CMake links gssapi_krb5 on every Unix whether
#    Kerberos is enabled or not; mssqlxt logs in with SQL Server logins only,
#    and a library that needed libgssapi_krb5.so would not load where it is
#    not installed (most desktops, every Android device).
#    The dynamic loader's library takes its place: a static OpenSSL needs it.
xt_replace(CMakeLists.txt
    "set(lib_NETWORK gssapi_krb5)"
    "set(lib_NETWORK \${CMAKE_DL_LIBS})"
    "the Kerberos link")

# 2. A REAL iconv on every platform. SQL Server sends char, varchar and
#    text in the code page of each column's collation (1250, 1251, 932, 936,
#    850, ...), whatever the client's charset; FreeTDS's own fallback
#    converter knows only ISO-8859-1, ASCII, CP1252 and the Unicode forms,
#    and read every other code page as ISO-8859-1, silently (the 2026-12-01
#    audit, finding 2: 'Privet' in Cyrillic came back as Latin-1 mojibake,
#    and written back it was lost). So FreeTDS keeps the HAVE_ICONV its
#    CMake writes outside Windows, and links:
#      - Linux: glibc's iconv (in libc; its code pages are gconv modules
#        every glibc system has);
#      - macOS: the system's libiconv.dylib (CMake's FindIconv);
#      - Android: GNU libiconv, built static by mssqlxt's CMake (bionic has
#        iconv only from API 28) and handed down as Iconv_INCLUDE_DIR and
#        Iconv_LIBRARY; inside the LGPL freetds.so, never the MIT shim;
#      - Windows: win-iconv (public domain, the Win32 code page API),
#        fetched pinned by mssqlxt's CMake (-DWINICONV) and compiled into
#        FreeTDS's replacements library.
xt_replace(CMakeLists.txt
    "set(lib_BASE \${lib_RT} \${CMAKE_THREAD_LIBS_INIT})\n"
    "set(lib_BASE \${lib_RT} \${CMAKE_THREAD_LIBS_INIT})\n# iconv: mssqlxt, src/freetds/prepare.cmake edit 2\nif(WIN32)\n	include_directories(BEFORE \"\${CMAKE_SOURCE_DIR}/win-iconv\")\n	config_write(\"#define HAVE_ICONV 1\\n\\n\")\n	config_write(\"#define ICONV_CONST const\\n\\n\")\nelse()\n	find_package(Iconv REQUIRED)\n	if(NOT Iconv_IS_BUILT_IN)\n		include_directories(BEFORE \${Iconv_INCLUDE_DIRS})\n		set(lib_BASE \${lib_BASE} \${Iconv_LIBRARIES})\n	endif()\nendif()\n"
    "the iconv link")
xt_replace(src/replacements/CMakeLists.txt
    "add_library(replacements STATIC\n	iconv.c\n"
    "if(WIN32)\n	list(APPEND add_SRCS \"\${CMAKE_SOURCE_DIR}/win-iconv/win_iconv.c\")\nendif()\nadd_library(replacements STATIC\n	iconv.c\n"
    "win-iconv in the replacements")
if(WINICONV)
    file(COPY "${WINICONV}/win_iconv.c" "${WINICONV}/iconv.h" DESTINATION win-iconv)
endif()

# 3. TLS is not optional. A FreeTDS built without it cannot log in to a
#    server that requires encryption, and mssqlxt's default is to require it.
#    A static OpenSSL also needs the dynamic loader and threads for the
#    feature checks to link (the WIN32 branch already adds its own).
xt_replace(CMakeLists.txt
    "	find_package(OpenSSL)\n"
    "	find_package(OpenSSL REQUIRED)\n"
    "OpenSSL required")
xt_replace(CMakeLists.txt
    "	if(WIN32)\n		list(APPEND CMAKE_REQUIRED_LIBRARIES crypt32 ws2_32)\n	endif(WIN32)\n"
    "	if(WIN32)\n		list(APPEND CMAKE_REQUIRED_LIBRARIES crypt32 ws2_32)\n	else()\n		list(APPEND CMAKE_REQUIRED_LIBRARIES \${CMAKE_DL_LIBS} -pthread)\n	endif(WIN32)\n"
    "static OpenSSL feature checks")

# 4. The five headers FreeTDS generates with Perl and gperf, generated once
#    from this commit (src/freetds/generated/; tools/check-pins.py makes them
#    again where Perl and gperf exist and compares). With them in the source
#    tree, FreeTDS's CMake takes its no-generator branch.
foreach(h tds_willconvert.h num_limits.h tds_types.h)
    file(COPY "${GENERATED}/${h}" DESTINATION src/tds)
endforeach()
foreach(h encodings.h charset_lookup.h)
    file(COPY "${GENERATED}/${h}" DESTINATION include/freetds)
endforeach()
