cmake_minimum_required(VERSION 3.21)
project(play LANGUAGES C CXX ASM)
find_package(Janus 0.1 REQUIRED)
set(AREAS JTUBKAEL CACHE STRING "IP.BIN area codes")
set(MEDIA "" CACHE PATH "folder made by tools/play.py")
set(CODE "" CACHE FILEPATH "private C made by tools/m68c.py")
saturn_add_disc(play SOURCES main.c ../engine/game.c ../engine/video.c ../engine/picture.c ../engine/layer.c ../common/pack.c ../common/disc.c ../common/music.c ${CODE}
    FILES ${MEDIA}/PLAY.PAK ${MEDIA}/SPECIAL.PAK LOW_WORK_RAM IP_TITLE "KC PLAY" IP_AREAS ${AREAS})
target_include_directories(play PRIVATE . ../../tools)
target_compile_definitions(play PRIVATE PACK_HEAD=2u M68C_PAGES)
target_compile_options(play PRIVATE -O2 -w)
set_source_files_properties(${CODE} PROPERTIES COMPILE_OPTIONS -fno-lto)     # the blocks of the zones call its routines by name
