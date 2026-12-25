QT = core
CONFIG += console release c++11
CONFIG -= app_bundle debug_and_release
TEMPLATE = app
TARGET = windows_ocr_process_test
SOURCES += test_windows_ocr_process.cpp
DESTDIR = $$OUT_PWD/ocr-test-bin
