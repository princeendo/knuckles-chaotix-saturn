cmake_minimum_required(VERSION 3.21)
project(probe LANGUAGES C CXX ASM)
find_package(Janus 0.1 REQUIRED)
saturn_add_disc(probe SOURCES main.c IP_TITLE "KC HARDWARE PROBE")
