include(ExternalProject)

# 配置路径
set(PROCPS_SOURCE_DIR "${CMAKE_SOURCE_DIR}/extra/procps")
set(PROCPS_BINARY_DIR "${CMAKE_BINARY_DIR}/extra/procps")
set(PROCPS_LIB_PATH "${PROCPS_SOURCE_DIR}/proc/.libs/libprocps.a")

if(CMAKE_GENERATOR MATCHES "Makefiles")
  set(MAKE_COMMAND ${CMAKE_MAKE_PROGRAM})
else()
  set(MAKE_COMMAND make)
endif()

ExternalProject_Add(procps_bundled
  PREFIX ${PROCPS_BINARY_DIR}
  SOURCE_DIR ${PROCPS_SOURCE_DIR}
  BINARY_DIR ${PROCPS_BINARY_DIR}
  CONFIGURE_COMMAND
    echo ">>> CONFIGURING procps" &&
    ${PROCPS_SOURCE_DIR}/autogen.sh &&
    ${PROCPS_SOURCE_DIR}/configure --disable-shared --disable-pidof --disable-kill --prefix=${PROCPS_BINARY_DIR}
  BUILD_COMMAND
      echo ">>> BUILDING procps" &&
      ${MAKE_COMMAND} -j 10
  INSTALL_COMMAND
      echo ">>> INSTALL libgpg_error" &&
      ${MAKE_COMMAND} -j 10 install
)

add_library(procps STATIC IMPORTED GLOBAL)
set_target_properties(procps PROPERTIES
  IMPORTED_LOCATION "${PROCPS_LIB_PATH}"
  INTERFACE_INCLUDE_DIRECTORIES "${PROCPS_SOURCE_DIR}"
)

add_dependencies(procps procps_bundled)

message(STATUS "procps static library: ${PROCPS_LIB_PATH}")
message(STATUS "Include path: ${PROCPS_SOURCE_DIR}")
