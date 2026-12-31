cmake_minimum_required(VERSION 3.21)
project(showcase LANGUAGES C CXX ASM)
find_package(Janus 0.1 REQUIRED)
set(AREAS JTUBKAEL CACHE STRING "IP.BIN area codes")
saturn_add_disc(showcase SOURCES main.c
    IP_TITLE "MODE STUDY" IP_AREAS ${AREAS})
target_compile_options(showcase PRIVATE -O2)
