# Pingus - Nintendo 3DS packaging
#
# Builds pingus.3dsx with the game data embedded in RomFS (romfs:/data),
# plus pre-converted textures (.n3t, see tools/3ds/make-romfs.sh).

set(PINGUS_3DS_ROMFS_DIR "${CMAKE_CURRENT_BINARY_DIR}/romfs")
set(PINGUS_3DS_ROMFS_STAMP "${CMAKE_CURRENT_BINARY_DIR}/romfs.stamp")

# stb_image.h from SDL2_image's sources: the converter decodes exactly like
# SDL_image does on the 3DS.
set(PINGUS_3DS_STB_DIR "" CACHE PATH "Directory with SDL2_image's stb_image.h")
if(NOT PINGUS_3DS_STB_DIR)
  foreach(prefix ${CMAKE_PREFIX_PATH})
    if(EXISTS "${prefix}/src/SDL2_image/src/stb_image.h")
      set(PINGUS_3DS_STB_DIR "${prefix}/src/SDL2_image/src" CACHE PATH "" FORCE)
      break()
    endif()
  endforeach()
endif()
if(NOT PINGUS_3DS_STB_DIR)
  message(FATAL_ERROR "stb_image.h not found, set PINGUS_3DS_STB_DIR or run tools/3ds/build-deps.sh")
endif()

# Runs on every build; the stamp only changes when the RomFS content did
# (BYPRODUCTS + restat), so the 3dsx is only repacked then.
add_custom_target(pingus_romfs ALL
  COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/tools/3ds/make-romfs.sh"
          "${CMAKE_CURRENT_SOURCE_DIR}/data"
          "${PINGUS_3DS_ROMFS_DIR}"
          "${CMAKE_CURRENT_BINARY_DIR}/romfs-work"
          "${PINGUS_3DS_ROMFS_STAMP}"
          "${PINGUS_3DS_STB_DIR}"
  BYPRODUCTS "${PINGUS_3DS_ROMFS_STAMP}"
  COMMENT "Updating 3DS RomFS"
  VERBATIM)

ctr_generate_smdh(pingus.smdh
  NAME "Pingus"
  DESCRIPTION "A free Lemmings clone (${PROJECT_VERSION})"
  AUTHOR "Pingus Team"
  ICON "${CMAKE_CURRENT_SOURCE_DIR}/mk/3ds/icon.png")

# Not ctr_create_3dsx(): it can't depend on the RomFS content.
add_custom_command(
  OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/pingus.3dsx"
  COMMAND "${CTR_3DSXTOOL_EXE}" "$<TARGET_FILE:pingus>" "${CMAKE_CURRENT_BINARY_DIR}/pingus.3dsx"
          "--smdh=${CMAKE_CURRENT_BINARY_DIR}/pingus.smdh"
          "--romfs=${PINGUS_3DS_ROMFS_DIR}"
  DEPENDS pingus "${CMAKE_CURRENT_BINARY_DIR}/pingus.smdh" "${PINGUS_3DS_ROMFS_STAMP}"
  COMMENT "Building pingus.3dsx"
  VERBATIM)
add_custom_target(pingus_3dsx ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/pingus.3dsx")

target_link_options(pingus PRIVATE -Wl,-Map,${CMAKE_CURRENT_BINARY_DIR}/pingus.map)

# -----------------------------------------------------------------------------
# pingus.cia (installable with FBI): needs makerom and bannertool, which are
# not part of devkitPro. Banner: the menu logo and the "let's go" sound.

set(PINGUS_3DS_TOOLS_DIR "$ENV{HOME}/3ds-tools" CACHE PATH "Directory with makerom and bannertool")
find_program(PINGUS_MAKEROM makerom HINTS "${PINGUS_3DS_TOOLS_DIR}" "$ENV{DEVKITPRO}/tools/bin")
find_program(PINGUS_BANNERTOOL bannertool HINTS "${PINGUS_3DS_TOOLS_DIR}" "$ENV{DEVKITPRO}/tools/bin")

if(PINGUS_MAKEROM AND PINGUS_BANNERTOOL)
  set(PINGUS_3DS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/mk/3ds")

  add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/banner.bnr"
    COMMAND "${PINGUS_BANNERTOOL}" makebanner
            -i "${PINGUS_3DS_DIR}/banner.png"
            -a "${PINGUS_3DS_DIR}/banner.wav"
            -o "${CMAKE_CURRENT_BINARY_DIR}/banner.bnr"
    DEPENDS "${PINGUS_3DS_DIR}/banner.png" "${PINGUS_3DS_DIR}/banner.wav"
    COMMENT "Building the CIA banner"
    VERBATIM)

  add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/icon.icn"
    COMMAND "${PINGUS_BANNERTOOL}" makesmdh
            -s "Pingus"
            -l "A free Lemmings clone"
            -p "Pingus Team"
            -i "${PINGUS_3DS_DIR}/icon.png"
            -o "${CMAKE_CURRENT_BINARY_DIR}/icon.icn"
    DEPENDS "${PINGUS_3DS_DIR}/icon.png"
    COMMENT "Building the CIA icon"
    VERBATIM)

  add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/pingus.cia"
    COMMAND "${PINGUS_MAKEROM}" -f cia
            -o "${CMAKE_CURRENT_BINARY_DIR}/pingus.cia"
            -target t -exefslogo
            -elf "$<TARGET_FILE:pingus>"
            -rsf "${PINGUS_3DS_DIR}/pingus.rsf"
            -icon "${CMAKE_CURRENT_BINARY_DIR}/icon.icn"
            -banner "${CMAKE_CURRENT_BINARY_DIR}/banner.bnr"
            "-DAPP_ROMFS=${PINGUS_3DS_ROMFS_DIR}"
            -major ${PROJECT_VERSION_MAJOR} -minor ${PROJECT_VERSION_MINOR} -micro ${PROJECT_VERSION_PATCH}
    DEPENDS pingus "${PINGUS_3DS_DIR}/pingus.rsf"
            "${CMAKE_CURRENT_BINARY_DIR}/icon.icn" "${CMAKE_CURRENT_BINARY_DIR}/banner.bnr"
            "${PINGUS_3DS_ROMFS_STAMP}"
    COMMENT "Building pingus.cia"
    VERBATIM)
  add_custom_target(pingus_cia ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/pingus.cia")
else()
  message(STATUS "makerom/bannertool not found (PINGUS_3DS_TOOLS_DIR), not building pingus.cia")
endif()
