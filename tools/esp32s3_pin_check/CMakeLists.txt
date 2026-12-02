# ADR-007, gate 1: the ESP32-S3-Pico's pins checked before any firmware code (main/pin_check.c). An ESP-IDF project
# of its own, outside src/: built with ESP-IDF v6.1, `idf.py build`, written by `idf.py -p <port> flash`.
cmake_minimum_required(VERSION 3.22)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(esp32s3_pin_check)
