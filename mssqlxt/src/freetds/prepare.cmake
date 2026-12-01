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

# 2. No iconv, on every platform: FreeTDS's own converters (UTF-8, UTF-16,
#    UCS-2, ISO-8859-1, ASCII) are all mssqlxt asks for, since it always
#    talks UTF-8. Windows and Android (bionic has iconv only from API 28)
#    have none anyway, so every platform now runs the code the Linux tests
#    run, and nvarchar outside the BMP is tested on that path.
xt_replace(CMakeLists.txt
    "// iconv\n#define HAVE_ICONV 1\n#define ICONV_CONST\n"
    "// iconv: none (mssqlxt, src/freetds/prepare.cmake)\n"
    "the iconv define")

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
