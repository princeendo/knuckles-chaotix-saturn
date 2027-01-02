cmake_minimum_required(VERSION 3.21)
project(special LANGUAGES C CXX ASM)
find_package(Janus 0.1 REQUIRED)
set(AREAS JTUBKAEL CACHE STRING "IP.BIN area codes")
set(MEDIA "" CACHE PATH "folder made by tools/tunnel.py")
# The special stage's own program keeps its addresses, 0x6001000 to 0x603FFFF, so this one lies above it.
file(GLOB_RECURSE SCRIPT "$ENV{JANUS_ROOT}/sh2eb-elf/lib/ldscripts/janus.x")
file(READ "${SCRIPT}" TEXT)
string(REPLACE "___janus_program_start = 0x06004000;" "___janus_program_start = 0x06040000;" MOVED "${TEXT}")
if(MOVED STREQUAL TEXT)
    message(FATAL_ERROR "janus.x has another start")
endif()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/special.x" "${MOVED}")
saturn_add_disc(special SOURCES main.c planes.c ../common/pack.c ../common/disc.c ../common/music.c FILES ${MEDIA}/SPECIAL.PAK LOW_WORK_RAM
    LINKER_SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/special.x" IP_1ST_READ_ADDR 0x06040000
    IP_MASTER_STACK_ADDR 0x06100000 IP_MASTER_STACK_SIZE 0x4000 IP_TITLE "KC SPECIAL CHECK" IP_AREAS ${AREAS})
target_compile_options(special PRIVATE -O2)
