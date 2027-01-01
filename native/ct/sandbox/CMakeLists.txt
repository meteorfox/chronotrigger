# sandbox/CMakeLists.txt: standalone Battle Sandbox dev executable (`ct_sandbox`).
#
# Included optionally from native/ct/CMakeLists.txt when CT_BATTLE_SANDBOX=ON.
# Reuses the exact same game, engine, lighting, assets, and shaders as `ct`,
# swapping only src/system/main.c for sandbox/sandbox_main.c so upstream `ct`
# sources need zero sandbox-specific hooks.

set(sandbox_game_sources ${ordered_sources})
list(FILTER sandbox_game_sources EXCLUDE REGEX "/src/system/main[.]c$")

set(sandbox_entry "${CMAKE_CURRENT_SOURCE_DIR}/sandbox/sandbox_main.c")
set(sandbox_extra
  "${CMAKE_CURRENT_SOURCE_DIR}/sandbox/sandbox_battle.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/sandbox/sandbox_ui.c"
)

if(CMAKE_C_COMPILER_ID MATCHES "Clang" AND NOT WIN32)
  set_source_files_properties(${sandbox_entry} PROPERTIES
    COMPILE_OPTIONS "-DSTATE_GROUP=0;-include;${CMAKE_CURRENT_SOURCE_DIR}/src/system/state_section.h"
    OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/system/state_section.h)
  set(sandbox_sources ${sandbox_game_sources} ${sandbox_entry} ${sandbox_extra})
else()
  # Windows GCC links state by source order: NOT_STATE files first, entry in group 0.
  set(sandbox_sources ${sandbox_extra} ${sandbox_game_sources} ${sandbox_entry})
endif()

nshvc_game(ct_sandbox
  SOURCES ${sandbox_sources}
  ${game_assets}
  SHADERS shaders
  ICON ${game_icon}
  TITLE "Chrono Trigger - Battle Sandbox"
)

if(CT_LIGHTING)
  target_compile_definitions(ct_sandbox PRIVATE CT_LIGHTING)
  if(CT_LIGHTING_EDITOR)
    target_compile_definitions(ct_sandbox PRIVATE CT_LIGHTING_EDITOR)
  endif()
  add_custom_command(TARGET ct_sandbox POST_BUILD
    COMMAND ${CMAKE_COMMAND}
      "-DSRC=${CMAKE_CURRENT_SOURCE_DIR}/lighting"
      "-DDST=$<TARGET_FILE_DIR:ct_sandbox>/lighting"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/sync_lighting.cmake"
    COMMENT "Syncing lighting configuration files for ct_sandbox")
endif()

target_include_directories(ct_sandbox PRIVATE src sandbox)
target_compile_definitions(ct_sandbox PRIVATE ${state_definitions})
if(engine_filter)
  target_compile_definitions(ct_sandbox PRIVATE CT_FILTER)
endif()
target_compile_options(ct_sandbox PRIVATE -std=gnu11 -Wall -Wextra -fno-common)
