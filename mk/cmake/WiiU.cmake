# Pingus - Wii U packaging
#
# Builds pingus.rpx and pingus.wuhb (Aroma) with the game data embedded in
# the bundle's content (fs:/vol/content/data).

wut_create_rpx(pingus)

# argpp includes <sys/ioctl.h>, which the Wii U does not have.
target_include_directories(argpp SYSTEM PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/mk/wiiu/include")
# argpp sets CMAKE_POSITION_INDEPENDENT_CODE, and elf2rpl does not support
# the PIC relocations (R_PPC_PLTREL24, R_PPC_LOCAL24PC) that produces.
set_target_properties(argpp PROPERTIES POSITION_INDEPENDENT_CODE OFF)

set(PINGUS_WIIU_CONTENT_DIR "${CMAKE_CURRENT_BINARY_DIR}/wiiu-content")
set(PINGUS_WIIU_CONTENT_STAMP "${CMAKE_CURRENT_BINARY_DIR}/wiiu-content.stamp")
file(GLOB_RECURSE PINGUS_WIIU_DATA_FILES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/data/*")

add_custom_command(
  OUTPUT "${PINGUS_WIIU_CONTENT_STAMP}"
  COMMAND "${CMAKE_COMMAND}" -E rm -rf "${PINGUS_WIIU_CONTENT_DIR}"
  COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/data" "${PINGUS_WIIU_CONTENT_DIR}/data"
  COMMAND "${CMAKE_COMMAND}" -E touch "${PINGUS_WIIU_CONTENT_STAMP}"
  DEPENDS ${PINGUS_WIIU_DATA_FILES}
  COMMENT "Updating Wii U bundle content"
  VERBATIM)

get_target_property(PINGUS_WIIU_RPX pingus WUT_RPL)
add_custom_command(
  OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/pingus.wuhb"
  COMMAND "${WUT_WUHBTOOL_EXE}" "${PINGUS_WIIU_RPX}" "${CMAKE_CURRENT_BINARY_DIR}/pingus.wuhb"
          "--content=${PINGUS_WIIU_CONTENT_DIR}"
          --name "Pingus"
          --short-name "Pingus"
          --author "Pingus Team"
          "--icon=${CMAKE_CURRENT_SOURCE_DIR}/mk/wiiu/icon.png"
  DEPENDS pingus "${PINGUS_WIIU_CONTENT_STAMP}" "${CMAKE_CURRENT_SOURCE_DIR}/mk/wiiu/icon.png"
  COMMENT "Building pingus.wuhb"
  VERBATIM)
add_custom_target(pingus_wuhb ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/pingus.wuhb")

target_link_options(pingus PRIVATE -Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/pingus.map)
