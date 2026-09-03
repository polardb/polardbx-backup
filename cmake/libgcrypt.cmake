# Copyright (c) 2013 Percona LLC and/or its affiliates
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; version 2 of the License.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program; if not, write to the Free Software
# Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA 

include(ExternalProject)

set(LIBGPG_ERROR_SOURCE_DIR "${CMAKE_SOURCE_DIR}/extra/libgcrypt/libgpg-error")
set(LIBGPG_ERROR_BINARY_DIR "${CMAKE_BINARY_DIR}/extra/libgcrypt/libgpg-error")
set(GPG_ERROR_LIB_PATH      "${LIBGPG_ERROR_SOURCE_DIR}/src/.libs/libgpg-error.a")

set(LIBGCRYPT_SOURCE_DIR    "${CMAKE_SOURCE_DIR}/extra/libgcrypt")
set(LIBGCRYPT_BINARY_DIR    "${CMAKE_BINARY_DIR}/extra/libgcrypt")
set(GCRYPT_LIB_PATH         "${LIBGCRYPT_SOURCE_DIR}/src/.libs/libgcrypt.a")

if(CMAKE_GENERATOR MATCHES "Makefiles")
  set(MAKE_COMMAND ${CMAKE_MAKE_PROGRAM})
else()
  set(MAKE_COMMAND make)
endif()

IF(MY_COMPILER_IS_GNU_OR_CLANG)
  STRING_APPEND(CMAKE_CXX_FLAGS " -Wno-deprecated-declarations")
ENDIF()

include_directories(
  ${LIBGCRYPT_SOURCE_DIR}/src
  ${LIBGPG_ERROR_SOURCE_DIR}/src
  ${CMAKE_SOURCE_DIR}
)

ExternalProject_Add(libgpg_error_bundled
  PREFIX ${LIBGPG_ERROR_BINARY_DIR}
  SOURCE_DIR ${LIBGPG_ERROR_SOURCE_DIR}
  BINARY_DIR ${LIBGPG_ERROR_BINARY_DIR}
  CONFIGURE_COMMAND
    echo ">>> CONFIGURING libgpg_error" &&
    ${LIBGPG_ERROR_SOURCE_DIR}/autogen.sh &&
    ${LIBGPG_ERROR_SOURCE_DIR}/configure --enable-maintainer-mode --disable-shared --enable-static --prefix=${LIBGPG_ERROR_BINARY_DIR}
  BUILD_COMMAND
    echo ">>> BUILDING libgpg_error" &&
    ${MAKE_COMMAND} -j 10
  INSTALL_COMMAND
    echo ">>> INSTALL libgpg_error" &&
    ${MAKE_COMMAND} -j 10 install
  BUILD_IN_SOURCE 0
)

ExternalProject_Add(libgcrypt_bundled
  PREFIX ${LIBGCRYPT_BINARY_DIR}
  SOURCE_DIR ${LIBGCRYPT_SOURCE_DIR}
  BINARY_DIR ${LIBGCRYPT_BINARY_DIR}
  CONFIGURE_COMMAND
    echo ">>> CONFIGURING libgcrypt" &&
    ${LIBGCRYPT_SOURCE_DIR}/autogen.sh &&
    ${LIBGCRYPT_SOURCE_DIR}/configure --enable-maintainer-mode --disable-shared --enable-static --prefix=${LIBGCRYPT_BINARY_DIR}  --with-gpg-error-prefix=${LIBGPG_ERROR_SOURCE_DIR}
  BUILD_COMMAND
      echo ">>> BUILDING libgcrypt" &&
      ${MAKE_COMMAND} -j 10
  INSTALL_COMMAND
    echo ">>> INSTALL libgcrypt" &&
    ${MAKE_COMMAND} -j 10 install
  BUILD_IN_SOURCE 0
  DEPENDS libgpg_error_bundled
)

add_library(libgpg-error STATIC IMPORTED GLOBAL)
set_target_properties(libgpg-error PROPERTIES
  IMPORTED_LOCATION "${GPG_ERROR_LIB_PATH}"
  INTERFACE_INCLUDE_DIRECTORIES "${LIBGPG_ERROR_BINARY_DIR}/src"
)

add_library(libgcrypt STATIC IMPORTED GLOBAL)
set_target_properties(libgcrypt PROPERTIES
  IMPORTED_LOCATION "${GCRYPT_LIB_PATH}"
  INTERFACE_LINK_LIBRARIES libgpg-error
  INTERFACE_INCLUDE_DIRECTORIES "${LIBGCRYPT_BINARY_DIR}/src"
)

add_dependencies(libgcrypt libgpg_error_bundled)
add_dependencies(libgcrypt libgcrypt_bundled)

message(STATUS "libgpg-error static library: ${GPG_ERROR_LIB_PATH}")
message(STATUS "Include path: ${LIBGPG_ERROR_BINARY_DIR}")
message(STATUS "libgcrypt static library: ${GCRYPT_LIB_PATH}")
message(STATUS "Include path: ${LIBGCRYPT_BINARY_DIR}")
