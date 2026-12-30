cmake_minimum_required(VERSION 3.21)
project(stage LANGUAGES C CXX ASM)
find_package(Janus 0.1 REQUIRED)
set(AREAS JTUBKAEL CACHE STRING "IP.BIN area codes")
set(MEDIA "" CACHE PATH "folder made by tools/stage.py")
saturn_add_disc(stage SOURCES main.c stage.c ../slice/motion.c ../slice/snapshot.c ../common/pack.c ../common/disc.c ../common/music.c FILES ${MEDIA}/STAGE.PAK
    LOW_WORK_RAM IP_TITLE "KC STAGE" IP_AREAS ${AREAS})
target_compile_options(stage PRIVATE -O2)
