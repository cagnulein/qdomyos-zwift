# The settings page and the tiles page of the app under test, with its resources and the units compiled at build time
# (settings-qmlcache.pri): a page that qmlcachegen breaks (QTBUG-99545) does not open here either.
#   mkdir build && cd build && qmake ../tst/pages/pages.pro && make && QT_QPA_PLATFORM=offscreen ./pages
QT += qml quick quickcontrols2 qmltest widgets
CONFIG += c++17 console
CONFIG -= app_bundle
TEMPLATE = app
TARGET = pages

APP = $$PWD/../../src
INCLUDEPATH += $$APP
DEFINES += QUICK_TEST_SOURCE_DIR=\\\"$$PWD\\\"

SOURCES += main.cpp $$APP/currentsetup.cpp
HEADERS += $$APP/currentsetup.h

RESOURCES += $$APP/qml.qrc $$APP/icons.qrc host.qrc
include($$APP/settings-qmlcache.pri)
