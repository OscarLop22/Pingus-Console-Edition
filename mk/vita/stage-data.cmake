# Copies SRC (the game data) to DST for the VPK, leaving out files whose
# path is not plain ASCII: VitaShell's VPK installer fails on them with the
# unhelpful error 0xFFFFFFFF.
#
# cmake -DSRC=... -DDST=... -DSTAMP=... -P stage-data.cmake

file(REMOVE_RECURSE "${DST}")
file(GLOB_RECURSE files RELATIVE "${SRC}" "${SRC}/*")
set(count 0)
foreach(rel IN LISTS files)
  string(REGEX MATCH "[^ -~]" non_ascii "${rel}")
  if(non_ascii)
    message(STATUS "VPK: skipping file with a non-ASCII name: ${rel}")
  else()
    get_filename_component(dir "${DST}/${rel}" DIRECTORY)
    file(COPY "${SRC}/${rel}" DESTINATION "${dir}")
    math(EXPR count "${count} + 1")
  endif()
endforeach()
message(STATUS "VPK: staged ${count} data files")
file(TOUCH "${STAMP}")
