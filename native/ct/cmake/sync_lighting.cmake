# sync_lighting.cmake: copy lighting TOML files from SRC to DST without clobbering
# newer in-game [SAVE] edits in the build directory.
file(GLOB_RECURSE _files RELATIVE "${SRC}" "${SRC}/*")
foreach(_rel IN LISTS _files)
  set(_src "${SRC}/${_rel}")
  set(_dst "${DST}/${_rel}")
  if(NOT IS_DIRECTORY "${_src}")
    if(NOT EXISTS "${_dst}" OR "${_src}" IS_NEWER_THAN "${_dst}")
      get_filename_component(_dir "${_dst}" DIRECTORY)
      file(MAKE_DIRECTORY "${_dir}")
      file(COPY_FILE "${_src}" "${_dst}" ONLY_IF_DIFFERENT)
    endif()
  endif()
endforeach()
