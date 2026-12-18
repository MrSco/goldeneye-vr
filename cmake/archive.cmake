# Scope third-party options to the archive dependencies.
function(gevr_add_archive)
  set(BUILD_SHARED_LIBS OFF)
  set(BUILD_TESTING OFF)
  set(CMAKE_POSITION_INDEPENDENT_CODE ON)
  set(XZ_THREADS no CACHE STRING "" FORCE)
  foreach(feature NLS DOC TOOL_XZ TOOL_XZDEC TOOL_LZMADEC TOOL_LZMAINFO)
    set(XZ_${feature} OFF)
  endforeach()
  FetchContent_Declare(xz
    URL https://codeload.github.com/tukaani-project/xz/tar.gz/refs/tags/v5.8.5
    URL_HASH SHA256=bb8cd43164df8cc54ed3359a66a78e8805a1fed0d40c7bac04ba89fac837c4f1)
  FetchContent_MakeAvailable(xz)
  target_include_directories(liblzma INTERFACE "${xz_SOURCE_DIR}/src/liblzma/api")

  # Skip host library discovery. The in-tree libraries aren't available
  # to configure-time link probes, so supply their config.h flags directly.
  foreach(feature OPENSSL MD LIBB2 LZ4 LZMA ZSTD ZLIB BZip2 LIBXML2 BSDXML
          EXPAT WIN32_XMLLITE PCREPOSIX PCRE2POSIX LIBGCC CNG TAR CPIO CAT
          UNZIP XATTR ACL ICONV TEST INSTALL)
    set(ENABLE_${feature} OFF)
  endforeach()
  set(POSIX_REGEX_LIB "NONE" CACHE STRING "" FORCE)
  set(HAVE_LIBLZMA 1)
  set(HAVE_LZMA_H 1)
  set(HAVE_LIBZ 1)
  set(HAVE_ZLIB_H 1)
  # Match the feature macros libarchive uses in its Linux sources when
  # probing glibc's id_t and struct tm under the game's strict C mode.
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    string(APPEND CMAKE_C_FLAGS " -D_GNU_SOURCE")
  endif()
  FetchContent_Declare(libarchive
    URL https://codeload.github.com/libarchive/libarchive/tar.gz/refs/tags/v3.8.11
    URL_HASH SHA256=6e9560b2e0659ff688c5efb7717a68bb06b28ef65a69addcd6c424eaf9c319b1)
  FetchContent_MakeAvailable(libarchive)
  target_link_libraries(archive_static liblzma ZLIB::ZLIB)
  target_compile_definitions(archive_static INTERFACE LIBARCHIVE_STATIC GEVR_ARCHIVE=1)
endfunction()

gevr_add_archive()
