# Post-build step: write the raw flash image under a name that says whether
# it may be flashed.
#
# boot.c exports starlight_dfu_check_configured (uint32, in .rodata). It is 1
# only when board_config.h names a real Bass/Filter input, so the image can
# still enter the ST ROM DFU bootloader at plug-in. Otherwise the image is
# written as starlight-NO-DFU-DO-NOT-FLASH.bin, and starlight.bin is removed,
# so an image without a recovery path never carries the flashable name.
#
# Inputs (-D): ELF, NM, OBJDUMP, OBJCOPY, OUT_DIR.

set(flashable "${OUT_DIR}/starlight.bin")
set(blocked "${OUT_DIR}/starlight-NO-DFU-DO-NOT-FLASH.bin")
file(REMOVE "${flashable}" "${blocked}")

execute_process(COMMAND "${NM}" "${ELF}" OUTPUT_VARIABLE nm_out RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "name_image: nm failed on ${ELF}")
endif()
string(REGEX MATCH "([0-9a-fA-F]+) [RrDd] starlight_dfu_check_configured" m "${nm_out}")
if(NOT m)
  message(FATAL_ERROR "name_image: symbol starlight_dfu_check_configured not found in ${ELF}")
endif()
set(addr "${CMAKE_MATCH_1}")

# Read the 4 bytes at the symbol address.
math(EXPR start "0x${addr}" OUTPUT_FORMAT HEXADECIMAL)
math(EXPR stop "0x${addr} + 4" OUTPUT_FORMAT HEXADECIMAL)
execute_process(COMMAND "${OBJDUMP}" -s --start-address=${start} --stop-address=${stop} "${ELF}"
                OUTPUT_VARIABLE od_out RESULT_VARIABLE rc)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "name_image: objdump failed on ${ELF}")
endif()
string(REGEX MATCH "\n +[0-9a-fA-F]+ ([0-9a-fA-F]+)" m "${od_out}")
if(NOT m)
  message(FATAL_ERROR "name_image: could not read starlight_dfu_check_configured")
endif()
set(word "${CMAKE_MATCH_1}")

# Little-endian uint32 with value 1 reads as 01000000.
if(word STREQUAL "01000000")
  execute_process(COMMAND "${OBJCOPY}" -O binary "${ELF}" "${flashable}" RESULT_VARIABLE rc)
  message(STATUS "Wrote ${flashable} (DFU check configured)")
else()
  execute_process(COMMAND "${OBJCOPY}" -O binary "${ELF}" "${blocked}" RESULT_VARIABLE rc)
  message(STATUS "Wrote ${blocked}: Bass/Filter input not configured (plan P1). Do not flash.")
endif()
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "name_image: objcopy failed")
endif()
