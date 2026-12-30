cmake_minimum_required(VERSION 3.21)
project(scene LANGUAGES C CXX ASM)
find_package(Janus 0.1 REQUIRED)
set(AREAS JTUBKAEL CACHE STRING "IP.BIN area codes")
set(MEDIA "" CACHE PATH "folder made by tools/scene.py")
saturn_add_disc(scene SOURCES main.c ../common/pack.c FILES ${MEDIA}/SCENE.PAK
    LOW_WORK_RAM IP_TITLE "KC SCENE CHECK" IP_AREAS ${AREAS})
target_compile_options(scene PRIVATE -O2)
