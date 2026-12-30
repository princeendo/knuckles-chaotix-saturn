cmake_minimum_required(VERSION 3.21)
project(slice LANGUAGES C CXX ASM)
find_package(Janus 0.1 REQUIRED)
set(AREAS JTUBKAEL CACHE STRING "IP.BIN area codes")
set(PACK "" CACHE FILEPATH "private SLICE.PAK")
saturn_add_disc(slice SOURCES main.c motion.c snapshot.c ../common/pack.c ../common/disc.c FILES ${PACK}
    LOW_WORK_RAM IP_TITLE "KC MOVEMENT SLICE" IP_AREAS ${AREAS})
target_compile_options(slice PRIVATE -O2)
