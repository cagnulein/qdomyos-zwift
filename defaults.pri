QT += gui bluetooth widgets xml positioning quick networkauth websockets texttospeech location multimedia sql
QTPLUGIN += qavfmediaplayer
QT+= charts

windows: QT += serialport

isEmpty(QMAKE_IOS_DEPLOYMENT_TARGET) {
    unix:!android: QT += serialport
}
unix:android: QT += androidextras gui-private

android: include(android_openssl/openssl.pri)

INCLUDEPATH += $$PWD/src/qmdnsengine/src/include

ANDROID_PACKAGE_SOURCE_DIR = $$PWD/src/android

# The standard Android CI job expects a make target for each supported ABI.
# Peloton APKs use the ARM64 console build.
QZ_ANDROID_CI_JOB = $$(GITHUB_JOB)
equals(QZ_ANDROID_CI_JOB, android-build) {
    ANDROID_ABIS = armeabi-v7a arm64-v8a x86 x86_64
} else {
    ANDROID_ABIS = arm64-v8a
}

#QMAKE_CXXFLAGS += -Werror=suggest-override
