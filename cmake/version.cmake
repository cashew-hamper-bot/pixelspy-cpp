# Generate version.h with PIXELSPY_VERSION and git hash.
set(HASH "unknown")
if(GIT_EXECUTABLE)
  execute_process(COMMAND ${GIT_EXECUTABLE} -C ${SOURCE_DIR}
    rev-parse --short HEAD OUTPUT_VARIABLE HASH
    OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  execute_process(COMMAND ${GIT_EXECUTABLE} -C ${SOURCE_DIR}
    status --porcelain OUTPUT_VARIABLE DIRTY ERROR_QUIET)
  if(DIRTY)
    string(APPEND HASH "-dirty")
  endif()
endif()
file(WRITE ${OUTPUT}
"#pragma once\n#define PIXELSPY_VERSION \"${PIXELSPY_VERSION}\"\n#define PIXELSPY_GIT_HASH \"${HASH}\"\n")
