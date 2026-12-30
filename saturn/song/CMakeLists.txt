cmake_minimum_required(VERSION 3.21)
project(song LANGUAGES C CXX ASM)
find_package(Janus 0.1 REQUIRED)
set(AREAS JTUBKAEL CACHE STRING "IP.BIN area codes")
set(MEDIA "" CACHE PATH "folder made by tools/bank.py")
saturn_add_disc(song SOURCES main.c ../common/pack.c ../common/music.c FILES ${MEDIA}/SONG.PAK
    LOW_WORK_RAM IP_TITLE "KC SONGS" IP_AREAS ${AREAS})
target_compile_options(song PRIVATE -O2)
