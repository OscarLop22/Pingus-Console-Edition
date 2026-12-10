# Pingus - PS Vita packaging
#
# Builds eboot.bin and pingus.vpk with the game data inside the VPK
# (app0:/data) and the LiveArea assets from mk/vita/sce_sys.

include("${VITASDK}/share/vita.cmake" REQUIRED)

set(PINGUS_VITA_TITLEID "PNGS00080" CACHE STRING "PS Vita title ID (XXXXYYYYY)")
set(PINGUS_VITA_VERSION "00.80" CACHE STRING "PS Vita APP_VER (##.##)")

# argpp includes <sys/ioctl.h>, which the PS Vita does not have.
target_include_directories(argpp SYSTEM PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/mk/vita/include")
# argpp sets CMAKE_POSITION_INDEPENDENT_CODE, and vita-elf-create does not
# support the GOT relocations (R_ARM_BASE_PREL, ...) that produces.
set_target_properties(argpp PROPERTIES POSITION_INDEPENDENT_CODE OFF)

target_link_options(pingus PRIVATE -Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/pingus.map)

# vitaGL (pulled in by SDL2's video driver) needs these, but sdl2.pc lists
# some of them before vitaGL; a static library only resolves symbols of
# the ones before it, so repeat vitaGL's dependencies at the very end of
# the link line.
set(CMAKE_CXX_STANDARD_LIBRARIES
  "${CMAKE_CXX_STANDARD_LIBRARIES} -lvitaGL -lvitashark -lSceShaccCgExt -lSceShaccCg_stub -lmathneon -lSceKernelDmacMgr_stub -lSceGxm_stub -ltaihen_stub -lSceAppMgr_stub")

vita_create_self(eboot.bin pingus)

add_custom_command(
  OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/pingus_param.sfo"
  COMMAND "${VITA_MKSFOEX}"
          -s "TITLE_ID=${PINGUS_VITA_TITLEID}"
          -s "APP_VER=${PINGUS_VITA_VERSION}"
          -d ATTRIBUTE2=12
          "Pingus"
          "${CMAKE_CURRENT_BINARY_DIR}/pingus_param.sfo"
  VERBATIM)

file(GLOB_RECURSE PINGUS_VITA_DATA_FILES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/data/*"
  "${CMAKE_CURRENT_SOURCE_DIR}/mk/vita/sce_sys/*")

set(PINGUS_VITA_DATA_DIR "${CMAKE_CURRENT_BINARY_DIR}/vita-data")
set(PINGUS_VITA_DATA_STAMP "${CMAKE_CURRENT_BINARY_DIR}/vita-data.stamp")
add_custom_command(
  OUTPUT "${PINGUS_VITA_DATA_STAMP}"
  COMMAND "${CMAKE_COMMAND}"
          "-DSRC=${CMAKE_CURRENT_SOURCE_DIR}/data"
          "-DDST=${PINGUS_VITA_DATA_DIR}"
          "-DSTAMP=${PINGUS_VITA_DATA_STAMP}"
          -P "${CMAKE_CURRENT_SOURCE_DIR}/mk/vita/stage-data.cmake"
  DEPENDS ${PINGUS_VITA_DATA_FILES} "${CMAKE_CURRENT_SOURCE_DIR}/mk/vita/stage-data.cmake"
  COMMENT "Staging the PS Vita game data"
  VERBATIM)

# vita-pack-vpk adds directories recursively.
add_custom_command(
  OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/pingus.vpk"
  COMMAND "${VITA_PACK_VPK}"
          -s "${CMAKE_CURRENT_BINARY_DIR}/pingus_param.sfo"
          -b "${CMAKE_CURRENT_BINARY_DIR}/eboot.bin"
          -a "${CMAKE_CURRENT_SOURCE_DIR}/mk/vita/sce_sys/icon0.png=sce_sys/icon0.png"
          -a "${CMAKE_CURRENT_SOURCE_DIR}/mk/vita/sce_sys/livearea=sce_sys/livearea"
          -a "${PINGUS_VITA_DATA_DIR}=data"
          "${CMAKE_CURRENT_BINARY_DIR}/pingus.vpk"
  DEPENDS eboot.bin
          "${CMAKE_CURRENT_BINARY_DIR}/eboot.bin"
          "${CMAKE_CURRENT_BINARY_DIR}/pingus_param.sfo"
          "${PINGUS_VITA_DATA_STAMP}"
          "${CMAKE_CURRENT_SOURCE_DIR}/mk/vita/sce_sys/icon0.png"
  COMMENT "Building pingus.vpk"
  VERBATIM)
add_custom_target(pingus_vpk ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/pingus.vpk")
