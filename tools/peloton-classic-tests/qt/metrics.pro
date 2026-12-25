QT = core positioning
CONFIG += console c++11
CONFIG -= app_bundle
TEMPLATE = app
TARGET = classic-qt-metrics-test
INCLUDEPATH += ../../../src
SOURCES += metrics_test.cpp ../../../src/metric.cpp ../../../src/qzsettings.cpp
