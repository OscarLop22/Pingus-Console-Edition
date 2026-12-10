# Minimal CMake build for the libsigc++ 2.x release tarball (which only ships
# autotools/meson files). Copied into the extracted source by build-deps.sh.
cmake_minimum_required(VERSION 3.13)
project(sigc++ VERSION 2.12.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 11)

set(SIGCXX_MAJOR_VERSION ${PROJECT_VERSION_MAJOR})
set(SIGCXX_MINOR_VERSION ${PROJECT_VERSION_MINOR})
set(SIGCXX_MICRO_VERSION ${PROJECT_VERSION_PATCH})

file(READ ${CMAKE_CURRENT_SOURCE_DIR}/sigc++config.h.in CONFIG_IN)
string(REPLACE "#undef SIGCXX_MAJOR_VERSION" "#define SIGCXX_MAJOR_VERSION ${SIGCXX_MAJOR_VERSION}" CONFIG_IN "${CONFIG_IN}")
string(REPLACE "#undef SIGCXX_MINOR_VERSION" "#define SIGCXX_MINOR_VERSION ${SIGCXX_MINOR_VERSION}" CONFIG_IN "${CONFIG_IN}")
string(REPLACE "#undef SIGCXX_MICRO_VERSION" "#define SIGCXX_MICRO_VERSION ${SIGCXX_MICRO_VERSION}" CONFIG_IN "${CONFIG_IN}")
string(REPLACE "# undef SIGC_GCC_TEMPLATE_SPECIALIZATION_OPERATOR_OVERLOAD" "# define SIGC_GCC_TEMPLATE_SPECIALIZATION_OPERATOR_OVERLOAD 1" CONFIG_IN "${CONFIG_IN}")
string(REPLACE "# undef SIGC_PRAGMA_PUSH_POP_MACRO" "# define SIGC_PRAGMA_PUSH_POP_MACRO 1" CONFIG_IN "${CONFIG_IN}")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/sigc++config.h "${CONFIG_IN}")

add_library(sigc-2.0 STATIC
  sigc++/connection.cc
  sigc++/signal_base.cc
  sigc++/trackable.cc
  sigc++/functors/slot_base.cc)
target_compile_definitions(sigc-2.0 PRIVATE SIGC_BUILD)
target_include_directories(sigc-2.0 PRIVATE
  ${CMAKE_CURRENT_BINARY_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}/untracked
  ${CMAKE_CURRENT_SOURCE_DIR})

install(TARGETS sigc-2.0 ARCHIVE DESTINATION lib)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/sigc++config.h DESTINATION lib/sigc++-2.0/include)
install(DIRECTORY sigc++/ untracked/sigc++/ DESTINATION include/sigc++-2.0/sigc++
  FILES_MATCHING PATTERN "*.h")

file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/sigc++-2.0.pc
"prefix=${CMAKE_INSTALL_PREFIX}
libdir=\${prefix}/lib
includedir=\${prefix}/include

Name: libsigc++
Description: Typesafe signal and callback system for C++
Version: ${PROJECT_VERSION}
Libs: -L\${libdir} -lsigc-2.0
Cflags: -I\${includedir}/sigc++-2.0 -I\${libdir}/sigc++-2.0/include
")
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/sigc++-2.0.pc DESTINATION lib/pkgconfig)
