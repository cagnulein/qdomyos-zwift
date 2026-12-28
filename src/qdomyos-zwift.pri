include(../defaults.pri)
QT += bluetooth widgets xml positioning quick networkauth websockets texttospeech location multimedia
QTPLUGIN += qavfmediaplayer
QT+= charts core-private sql concurrent
# Android: Qt's accessibility functions for Java run on the Qt thread (main.cpp, androidAccessibility)
android: QT += gui-private

qtHaveModule(httpserver) {
    QT += httpserver
    DEFINES += Q_HTTPSERVER
    SOURCES += webserverinfosender.cpp
    HEADERS += webserverinfosender.h

    # android and iOS are using ChartJS
    unix:android: {
        QT+= webview
        DEFINES += CHARTJS
    }
    ios: {
        QT+= webview
        DEFINES += CHARTJS
    }
#	 win32: {
#	     DEFINES += CHARTJS
#		}
}

# Native iOS mail composer (also compiled with IO_UNDER_QT).
ios: {
    OBJECTIVE_SOURCES += ios/support_email.mm
    LIBS += -framework MessageUI
}

CONFIG += c++17 console app_bundle optimize_full ltcg

# Embed the checkout and UTC time when qmake configures the build.
QZ_BUILD_COMMIT = $$system(git -C $$system_quote($$PWD) rev-parse --short=12 HEAD 2>$$QMAKE_SYSTEM_NULL_DEVICE)
equals(QMAKE_HOST.os, Windows) {
    QZ_BUILD_UTC = $$system(powershell -NoProfile -Command $$system_quote("[DateTime]::UtcNow.ToString('yyyy-MM-dd HH:mm:ss')"))
} else {
    QZ_BUILD_UTC = $$system(date -u $$system_quote("+%Y-%m-%d %H:%M:%S"))
}
QZ_BUILD_INFO = "$${LITERAL_HASH}define QZ_BUILD_COMMIT \"$${QZ_BUILD_COMMIT}\""
QZ_BUILD_INFO += "$${LITERAL_HASH}define QZ_BUILD_UTC \"$${QZ_BUILD_UTC}\""
!write_file($$OUT_PWD/qz_build_info.h, QZ_BUILD_INFO): error(Cannot write qz_build_info.h)
INCLUDEPATH += $$OUT_PWD

CONFIG += qmltypes

#win32: CONFIG += webengine
#unix:!android: CONFIG += webengine

win32:DEFINES += _ITERATOR_DEBUG_LEVEL=0
win32:!mingw:LIBS += -llibprotobuf -llibprotoc -labseil_dll -llibprotobuf-lite -ldbghelp -L$$PWD 

QML_IMPORT_NAME = org.cagnulein.qdomyoszwift
QML_IMPORT_MAJOR_VERSION = 1
# Additional import path used to resolve QML modules in Qt Creator's code model
QML_IMPORT_PATH =

# Additional import path used to resolve QML modules just for Qt Quick Designer
QML_DESIGNER_IMPORT_PATH =

win32:QMAKE_LFLAGS_DEBUG += -static-libstdc++ -static-libgcc -llibcrypto-1_1-x64 -llibssl-1_1-x64 -L$$PWD/../windows_openssl
win32:QMAKE_LFLAGS_RELEASE += -static-libstdc++ -static-libgcc -llibcrypto-1_1-x64 -llibssl-1_1-x64 -L$$PWD/../windows_openssl

QMAKE_LFLAGS_RELEASE += -s
QMAKE_CXXFLAGS += -fno-sized-deallocation
mingw: QMAKE_CXXFLAGS += -Wa,-mbig-obj
msvc {
   win32:QMAKE_CXXFLAGS_DEBUG += /RTC1
}
unix:android: {
    CONFIG -= optimize_size
    QMAKE_CFLAGS_OPTIMIZE_FULL -= -Oz
    QMAKE_CFLAGS_OPTIMIZE_FULL += -O3
}
macx: CONFIG += debug
mingw: CONFIG += debug
msvc {
    # a release build that keeps what a bug report needs: the .pdb, file and function names in the log, the asserts of Qt
    CONFIG += force_debug_info
    # no ltcg: with the .pdb and the defines below, lib.exe and link.exe of MSVC 14.29 crash (C1001, LNK1000)
    CONFIG -= ltcg
    DEFINES += QT_MESSAGELOGCONTEXT QT_FORCE_ASSERTS
}
macx: CONFIG += static
macx {
    QMAKE_INFO_PLIST = macx/Info.plist
}
INCLUDEPATH += qmdnsengine/src/include

# The following define makes your compiler emit warnings if you use
# any Qt feature that has been marked deprecated (the exact warnings
# depend on your compiler). Please consult the documentation of the
# deprecated API in order to know how to port your code away from it.
DEFINES += QT_DEPRECATED_WARNINGS IO_UNDER_QT SMTP_BUILD NOMINMAX


# You can also make your code fail to compile if it uses deprecated APIs.
# In order to do so, uncomment the following line.
# You can also select to disable deprecated APIs only up to a certain version of Qt.
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0


# include(../qtzeroconf/qtzeroconf.pri)

SOURCES += \
    $$PWD/characteristics/characteristicnotifier0002.cpp \
    $$PWD/characteristics/characteristicnotifier0004.cpp \
    $$PWD/characteristics/characteristicwriteprocessor0003.cpp \
    $$PWD/devices/android_antbike/android_antbike.cpp \
    $$PWD/androidqlog.cpp \
    $$PWD/devices/antbike/antbike.cpp \
    $$PWD/devices/coresensor/coresensor.cpp \
    $$PWD/devices/crossrope/crossrope.cpp \
    $$PWD/devices/cycleopsphantombike/cycleopsphantombike.cpp \
    $$PWD/devices/deeruntreadmill/deerruntreadmill.cpp \
    $$PWD/devices/elitesquarecontroller/elitesquarecontroller.cpp \
    $$PWD/devices/focustreadmill/focustreadmill.cpp \
    $$PWD/devices/jumprope.cpp \
    $$PWD/devices/kineticinroadbike/SmartControl.cpp \
    $$PWD/devices/kineticinroadbike/kineticinroadbike.cpp \
    $$PWD/devices/lifespanbike/lifespanbike.cpp \
    $$PWD/devices/lifespantreadmill/lifespantreadmill.cpp \
    $$PWD/devices/moxy5sensor/moxy5sensor.cpp \
    $$PWD/devices/nordictrackifitadbelliptical/nordictrackifitadbelliptical.cpp \
    $$PWD/devices/nordictrackifitadbrower/nordictrackifitadbrower.cpp \
    $$PWD/devices/pitpatbike/pitpatbike.cpp \
    $$PWD/devices/speraxtreadmill/speraxtreadmill.cpp \
    $$PWD/devices/sportsplusrower/sportsplusrower.cpp \
    $$PWD/devices/sportstechrower/sportstechrower.cpp \
    $$PWD/devices/sportstechelliptical/sportstechelliptical.cpp \
    $$PWD/devices/cycplusbc2controller/cycplusbc2controller.cpp \
    $$PWD/devices/sramAXSController/sramAXSController.cpp \
    $$PWD/devices/shimanoDi2Controller/shimanoDi2Controller.cpp \
    $$PWD/devices/thinkridercontroller/thinkridercontroller.cpp \
    $$PWD/devices/stairclimber.cpp \
    $$PWD/devices/echelonstairclimber/echelonstairclimber.cpp \
    $$PWD/devices/sunnyfitstepper/sunnyfitstepper.cpp \
    $$PWD/devices/technogymbike/technogymbike.cpp \
    $$PWD/devices/trixterxdreambike/activationmonitor.cpp \
    $$PWD/devices/trixterxdreambike/trixterxdreambike.cpp \
    $$PWD/devices/trixterxdreambike/trixterxdreamclient.cpp \
    $$PWD/devices/trixterxdreambike/trixterxdreamserial.cpp \
    $$PWD/devices/trixterxdreambike/trixterxdreamsettings.cpp \
    $$PWD/devices/trxappgateusbelliptical/trxappgateusbelliptical.cpp \
    $$PWD/fitdatabaseprocessor.cpp \
    $$PWD/devices/trxappgateusbrower/trxappgateusbrower.cpp \
    $$PWD/logwriter.cpp \
    $$PWD/fitbackupwriter.cpp \
    $$PWD/workoutsnapshot.cpp \
    $$PWD/currentsetup.cpp \
    $$PWD/filesearcher.cpp \
    $$PWD/mqtt/qmqttauthenticationproperties.cpp \
    $$PWD/mqtt/qmqttclient.cpp \
    $$PWD/mqtt/qmqttconnection.cpp \
    $$PWD/mqtt/qmqttconnectionproperties.cpp \
    $$PWD/mqtt/qmqttcontrolpacket.cpp \
    $$PWD/mqtt/qmqttmessage.cpp \
    $$PWD/mqtt/qmqttpublishproperties.cpp \
    $$PWD/mqtt/qmqttsubscription.cpp \
    $$PWD/mqtt/qmqttsubscriptionproperties.cpp \
    $$PWD/mqtt/qmqtttopicfilter.cpp \
    $$PWD/mqtt/qmqtttopicname.cpp \
    $$PWD/mqtt/qmqtttype.cpp \
    $$PWD/osc.cpp \
    $$PWD/workoutloaderworker.cpp \
    $$PWD/workoutmodel.cpp \
QTelnet.cpp \
devices/bkoolbike/bkoolbike.cpp \
devices/csafe/csafe.cpp \
devices/csafe/csaferunner.cpp \
devices/csafe/csafeutility.cpp \
devices/csafe/serialhandler.cpp \
devices/csafe/serialport.cpp \
devices/csafe/netserial.cpp \
devices/csafe/kalmanfilter.cpp \
devices/csafeelliptical/csafeelliptical.cpp \
devices/csaferower/csaferower.cpp \
devices/eliteariafan/eliteariafan.cpp \
devices/fakerower/fakerower.cpp \
devices/proformtelnetbike/proformtelnetbike.cpp \
virtualdevices/virtualdevice.cpp \
androidactivityresultreceiver.cpp \
androidadblog.cpp \
devices/apexbike/apexbike.cpp \
devices/volavabike/volavabike.cpp \
handleurl.cpp \
devices/iconceptelliptical/iconceptelliptical.cpp \
localipaddress.cpp \
devices/pelotonbike/pelotonbike.cpp \
devices/schwinn170bike/schwinn170bike.cpp \
devices/wahookickrheadwind/wahookickrheadwind.cpp \
windows_zwift_workout_paddleocr_thread.cpp \
devices/ypooelliptical/ypooelliptical.cpp \
devices/ziprotreadmill/ziprotreadmill.cpp \
zwift_play/zwiftclickremote.cpp \
devices/computrainerbike/Computrainer.cpp \
devices/kettlerusbbike/KettlerUSB.cpp \
devices/daumbike/DaumUSB.cpp \
devices/freebeatbike/FreebeatUSB.cpp \
devices/freebeatboombike/freebeatboombike.cpp \
PathController.cpp \
characteristics/characteristicnotifier2a53.cpp \
characteristics/characteristicnotifier2a5b.cpp \
characteristics/characteristicnotifier2acc.cpp \
characteristics/characteristicnotifier2acd.cpp \
characteristics/characteristicnotifier2ad9.cpp \
characteristics/characteristicwriteprocessor.cpp \
characteristics/characteristicwriteprocessore005.cpp \
devices/computrainerbike/computrainerbike.cpp \
devices/volavausbbike/volavausbbike.cpp \
devices/kettlerusbbike/kettlerusbbike.cpp \
devices/daumbike/daumbike.cpp \
devices/freebeatbike/freebeatbike.cpp \
devices/fakeelliptical/fakeelliptical.cpp \
devices/faketreadmill/faketreadmill.cpp \
devices/lifefitnesstreadmill/lifefitnessworkout.cpp \
devices/lifefitnesstreadmill/lifefitnesstreadmill.cpp \
devices/mepanelbike/mepanelbike.cpp \
devices/nautilusbike/nautilusbike.cpp \
devices/nordictrackelliptical/nordictrackelliptical.cpp \
devices/nordictrackifitadbbike/nordictrackifitadbbike.cpp \
devices/nordictrackifitadbtreadmill/nordictrackifitadbtreadmill.cpp \
devices/octaneelliptical/octaneelliptical.cpp \
devices/octanetreadmill/octanetreadmill.cpp \
devices/proformellipticaltrainer/proformellipticaltrainer.cpp \
devices/proformrower/proformrower.cpp \
devices/proformwifibike/proformwifibike.cpp \
devices/proformwifitreadmill/proformwifitreadmill.cpp \
qmdnsengine/src/src/abstractserver.cpp \
qmdnsengine/src/src/bitmap.cpp \
qmdnsengine/src/src/browser.cpp \
qmdnsengine/src/src/cache.cpp \
qmdnsengine/src/src/dns.cpp \
qmdnsengine/src/src/hostname.cpp \
qmdnsengine/src/src/mdns.cpp \
qmdnsengine/src/src/message.cpp \
qmdnsengine/src/src/prober.cpp \
qmdnsengine/src/src/provider.cpp \
qmdnsengine/src/src/query.cpp \
qmdnsengine/src/src/record.cpp \
qmdnsengine/src/src/resolver.cpp \
qmdnsengine/src/src/server.cpp \
qmdnsengine/src/src/service.cpp \
devices/activiotreadmill/activiotreadmill.cpp \
devices/bhfitnesselliptical/bhfitnesselliptical.cpp \
devices/bike.cpp \
devices/bluetooth.cpp \
devices/bluetoothdevice.cpp \
devices/deviceregistry.cpp \
characteristics/characteristicnotifier2a37.cpp \
characteristics/characteristicnotifier2a63.cpp \
characteristics/characteristicnotifier2ad2.cpp \
characteristics/characteristicwriteprocessor2ad9.cpp \
devices/bowflext216treadmill/bowflext216treadmill.cpp \
devices/bowflextreadmill/bowflextreadmill.cpp \
devices/chronobike/chronobike.cpp \
devices/concept2skierg/concept2skierg.cpp \
devices/cscbike/cscbike.cpp \
devices/dircon/dircondiscovery.cpp \
devices/dircon/dirconmanager.cpp \
devices/dircon/dirconpacket.cpp \
devices/dircon/dirconprocessor.cpp \
devices/dircon/wahoodirconbike.cpp \
devices/dircon/wahoodircontreadmill.cpp \
devices/domyoselliptical/domyoselliptical.cpp \
devices/domyosrower/domyosrower.cpp \
devices/domyostreadmill/domyostreadmill.cpp \
devices/echelonconnectsport/echelonunlock.cpp \
devices/echelonconnectsport/echelonconnectsport.cpp \
devices/echelonrower/echelonrower.cpp \
devices/echelonstride/echelonstride.cpp \
devices/eliterizer/eliterizer.cpp \
devices/elitesterzosmart/elitesterzosmart.cpp \
devices/elliptical.cpp \
devices/eslinkertreadmill/eslinkertreadmill.cpp \
devices/fakebike/fakebike.cpp \
filedownloader.cpp \
devices/fitmetria_fanfit/fitmetria_fanfit.cpp \
devices/fitplusbike/fitplusbike.cpp \
devices/fitplusrower/fitplusrower.cpp \
devices/fitshowrower/fitshowrower.cpp \
devices/fitshowtreadmill/fitshowtreadmill.cpp \
fit-sdk/fit.cpp \
fit-sdk/fit_accumulated_field.cpp \
fit-sdk/fit_accumulator.cpp \
fit-sdk/fit_buffer_encode.cpp \
fit-sdk/fit_buffered_mesg_broadcaster.cpp \
fit-sdk/fit_buffered_record_mesg_broadcaster.cpp \
fit-sdk/fit_crc.cpp \
fit-sdk/fit_date_time.cpp \
fit-sdk/fit_decode.cpp \
fit-sdk/fit_developer_field.cpp \
fit-sdk/fit_developer_field_definition.cpp \
fit-sdk/fit_developer_field_description.cpp \
fit-sdk/fit_encode.cpp \
fit-sdk/fit_factory.cpp \
fit-sdk/fit_field.cpp \
fit-sdk/fit_field_base.cpp \
fit-sdk/fit_field_definition.cpp \
fit-sdk/fit_mesg.cpp \
fit-sdk/fit_mesg_broadcaster.cpp \
fit-sdk/fit_mesg_definition.cpp \
fit-sdk/fit_mesg_with_event_broadcaster.cpp \
fit-sdk/fit_profile.cpp \
fit-sdk/fit_protocol_validator.cpp \
fit-sdk/fit_unicode.cpp \
devices/flywheelbike/flywheelbike.cpp \
devices/ftmsbike/ftmsbike.cpp \
devices/ftmsrower/ftmsrower.cpp \
gpx.cpp \
devices/heartratebelt/heartratebelt.cpp \
homefitnessbuddy.cpp \
homeform.cpp \
mywhooshlink.cpp \
garminconnect.cpp \
devices/horizongr7bike/horizongr7bike.cpp \
devices/horizontreadmill/horizontreadmill.cpp \
devices/ypootreadmill/ypootreadmill.cpp \
devices/iconceptbike/iconceptbike.cpp \
devices/kettlerclassicbike/kettlerclassicbike.cpp \
devices/kettlercoachrower/kettlercoachrower.cpp \
devices/kettlerclassicbike/kettlerclassicprotocol.cpp \
devices/kettlerrun7treadmill/kettlerrun7treadmill.cpp \
devices/inspirebike/inspirebike.cpp \
keepawakehelper.cpp \
devices/keepbike/keepbike.cpp \
devices/kingsmithr1protreadmill/kingsmithr1protreadmill.cpp \
devices/kingsmithr2treadmill/kingsmithr2treadmill.cpp \
main.cpp \
devices/mcfbike/mcfbike.cpp \
metric.cpp \
devices/nautiluselliptical/nautiluselliptical.cpp \
devices/nautilustreadmill/nautilustreadmill.cpp \
devices/npecablebike/npecablebike.cpp \
devices/pafersbike/pafersbike.cpp \
devices/pafersrower/pafersrower.cpp \
devices/paferstreadmill/paferstreadmill.cpp \
peloton.cpp \
powerzonepack.cpp \
devices/proformbike/proformbike.cpp \
devices/proformelliptical/proformelliptical.cpp \
devices/proformtreadmill/proformtreadmill.cpp \
devices/proformtreadmill/proformtreadmillgeneric.cpp \
qfit.cpp \
qzsettings.cpp \
devices/renphobike/renphobike.cpp \
devices/rower.cpp \
devices/schwinnic4bike/schwinnic4bike.cpp \
screencapture.cpp \
sessionline.cpp \
devices/shuaa5treadmill/shuaa5treadmill.cpp \
signalhandler.cpp \
simplecrypt.cpp \
devices/skandikawiribike/skandikawiribike.cpp \
devices/smartrowrower/smartrowrower.cpp \
devices/smartspin2k/smartspin2k.cpp \
devices/waterrowerusb/waterrowerusb.cpp \
smtpclient/src/emailaddress.cpp \
smtpclient/src/mimeattachment.cpp \
smtpclient/src/mimecontentformatter.cpp \
smtpclient/src/mimefile.cpp \
smtpclient/src/mimehtml.cpp \
smtpclient/src/mimeinlinefile.cpp \
smtpclient/src/mimemessage.cpp \
smtpclient/src/mimemultipart.cpp \
smtpclient/src/mimepart.cpp \
smtpclient/src/mimetext.cpp \
smtpclient/src/quotedprintable.cpp \
smtpclient/src/smtpclient.cpp \
devices/snodebike/snodebike.cpp \
devices/solebike/solebike.cpp \
devices/soleelliptical/soleelliptical.cpp \
devices/solef80treadmill/solef80treadmill.cpp \
devices/spirittreadmill/spirittreadmill.cpp \
devices/sportsplusbike/sportsplusbike.cpp \
devices/sportstechbike/sportstechbike.cpp \
devices/strydrunpowersensor/strydrunpowersensor.cpp \
devices/tacxneo2/tacxneo2.cpp \
tcpclientinfosender.cpp \
devices/technogymmyruntreadmill/technogymmyruntreadmill.cpp \
devices/technogymmyruntreadmillrfcomm/technogymmyruntreadmillrfcomm.cpp \
templateinfosender.cpp \
templateinfosenderbuilder.cpp \
webtranslation.cpp \
devices/stagesbike/stagesbike.cpp \
devices/kettlerracersbike/kettlerracersbike.cpp \
devices/kettlerracersbike/kettlerhandshake.cpp \
devices/kettlerc12bike/kettlerc12bike.cpp \
devices/toorxtreadmill/toorxtreadmill.cpp \
devices/iconsolebike/iconsolebike.cpp \
devices/treadmill.cpp \
devices/truetreadmill/truetreadmill.cpp \
devices/trxappgateusbbike/trxappgateusbbike.cpp \
devices/ultrasportbike/ultrasportbike.cpp \
devices/xcxbike/xcxbike.cpp \
virtualdevices/virtualrower.cpp \
devices/wahookickrsnapbike/wahookickrsnapbike.cpp \
devices/wahookickruntreadmill/wahookickruntreadmill.cpp \
devices/yesoulbike/yesoulbike.cpp \
devices/trixterxdreambike/qserialdatasource.cpp \
devices/trixterxdreambike/serialdatasource.cpp \
trainprogram.cpp \
devices/trxappgateusbtreadmill/trxappgateusbtreadmill.cpp \
virtualdevices/virtualbike.cpp \
virtualdevices/virtualtreadmill.cpp \
devices/m3ibike/m3ibike.cpp \
devices/domyosbike/domyosbike.cpp \
scanrecordresult.cpp \
windows_zwift_incline_paddleocr_thread.cpp \
workoutimport.cpp \
zwiftworkout.cpp
   
macx: SOURCES += macos/lockscreen.mm
!ios: SOURCES += mainwindow.cpp charts.cpp

#zwift api
msvc {
    SOURCES += zwift-api/zwift_messages.pb.cc
}

# Default rules for deployment.
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target

INCLUDEPATH += fit-sdk/ devices/

HEADERS += \
    $$PWD/requiredspeedgoal.h \
    $$PWD/EventHandler.h \
    $$PWD/characteristics/characteristicnotifier0002.h \
    $$PWD/characteristics/characteristicnotifier0004.h \
    $$PWD/characteristics/characteristicwriteprocessor0003.h \
    $$PWD/OAuth2.h \
    $$PWD/devices/android_antbike/android_antbike.h \
    $$PWD/devices/antbike/antbike.h \
    $$PWD/devices/coresensor/coresensor.h \
    $$PWD/devices/crossrope/crossrope.h \
    $$PWD/devices/cycleopsphantombike/cycleopsphantombike.h \
    $$PWD/devices/deeruntreadmill/deerruntreadmill.h \
    $$PWD/devices/echelonstairclimber/echelonstairclimber.h \
    $$PWD/devices/sunnyfitstepper/sunnyfitstepper.h \
    $$PWD/devices/elitesquarecontroller/elitesquarecontroller.h \
    $$PWD/devices/focustreadmill/focustreadmill.h \
    $$PWD/devices/jumprope.h \
    $$PWD/devices/kineticinroadbike/SmartControl.h \
    $$PWD/devices/kineticinroadbike/kineticinroadbike.h \
    $$PWD/devices/lifespanbike/lifespanbike.h \
    $$PWD/devices/lifespantreadmill/lifespantreadmill.h \
    $$PWD/devices/moxy5sensor/moxy5sensor.h \
    $$PWD/devices/nordictrackifitadbelliptical/nordictrackifitadbelliptical.h \
    $$PWD/devices/nordictrackifitadbrower/nordictrackifitadbrower.h \
    $$PWD/devices/pitpatbike/pitpatbike.h \
    $$PWD/devices/speraxtreadmill/speraxtreadmill.h \
    $$PWD/devices/sportsplusrower/sportsplusrower.h \
    $$PWD/devices/sportstechrower/sportstechrower.h \
    $$PWD/devices/sportstechelliptical/sportstechelliptical.h \
    $$PWD/devices/cycplusbc2controller/cycplusbc2controller.h \
    $$PWD/devices/sramAXSController/sramAXSController.h \
    $$PWD/devices/shimanoDi2Controller/shimanoDi2Controller.h \
    $$PWD/devices/shimanoDi2Controller/di2DflyParser.h \
    $$PWD/devices/thinkridercontroller/thinkridercontroller.h \
    $$PWD/devices/stairclimber.h \
    $$PWD/devices/technogymbike/technogymbike.h \
    $$PWD/devices/trixterxdreambike/activationmonitor.h \
    $$PWD/devices/trixterxdreambike/trixterxdreambike.h \
    $$PWD/devices/trixterxdreambike/trixterxdreamclient.h \
    $$PWD/devices/trixterxdreambike/trixterxdreamserial.h \
    $$PWD/devices/trixterxdreambike/trixterxdreamsettings.h \
    $$PWD/devices/trxappgateusbelliptical/trxappgateusbelliptical.h \
    $$PWD/devices/trxappgateusbrower/trxappgateusbrower.h \
    $$PWD/ergtable.h \
    $$PWD/fitdatabaseprocessor.h \
    $$PWD/inclinationresistancetable.h \
    $$PWD/logwriter.h \
    $$PWD/fitbackupwriter.h \
    $$PWD/workoutsnapshot.h \
    $$PWD/currentsetup.h \
    $$PWD/filesearcher.h \
    $$PWD/osc.h \
    $$PWD/oscpp/client.hpp \
    $$PWD/oscpp/detail/endian.hpp \
    $$PWD/oscpp/detail/host.hpp \
    $$PWD/oscpp/detail/stream.hpp \
    $$PWD/oscpp/error.hpp \
    $$PWD/oscpp/print.hpp \
    $$PWD/oscpp/server.hpp \
    $$PWD/oscpp/types.hpp \
    $$PWD/oscpp/util.hpp \
    $$PWD/mqtt/qmqttauthenticationproperties.h \
    $$PWD/mqtt/qmqttclient.h \
    $$PWD/mqtt/qmqttclient_p.h \
    $$PWD/mqtt/qmqttconnection_p.h \
    $$PWD/mqtt/qmqttconnectionproperties.h \
    $$PWD/mqtt/qmqttconnectionproperties_p.h \
    $$PWD/mqtt/qmqttcontrolpacket_p.h \
    $$PWD/mqtt/qmqttglobal.h \
    $$PWD/mqtt/qmqttmessage.h \
    $$PWD/mqtt/qmqttmessage_p.h \
    $$PWD/mqtt/qmqttpublishproperties.h \
    $$PWD/mqtt/qmqttpublishproperties_p.h \
    $$PWD/mqtt/qmqttsubscription.h \
    $$PWD/mqtt/qmqttsubscription_p.h \
    $$PWD/mqtt/qmqttsubscriptionproperties.h \
    $$PWD/mqtt/qmqtttopicfilter.h \
    $$PWD/mqtt/qmqtttopicname.h \
    $$PWD/mqtt/qmqtttype.h \
    $$PWD/treadmillErgTable.h \
    $$PWD/rouvygearing.h \
    $$PWD/wheelcircumference.h \
    $$PWD/workoutloaderworker.h \
    $$PWD/workoutmodel.h \
QTelnet.h \
devices/bkoolbike/bkoolbike.h \
devices/csafe/csafe.h \
devices/csafe/csaferunner.h \
devices/csafe/csafeutility.h \
devices/csafe/serialhandler.h \
devices/csafe/serialport.h \
devices/csafe/netserial.h \
devices/csafe/kalmanfilter.h \
devices/csafeelliptical/csafeelliptical.h \
devices/csaferower/csaferower.h \
devices/eliteariafan/eliteariafan.h \
devices/proformtelnetbike/proformtelnetbike.h \
windows_zwift_workout_paddleocr_thread.h \
devices/fakerower/fakerower.h \
zwift-api/PlayerStateWrapper.h \
zwift-api/zwift_client_auth.h \
zwift_play/abstractZapDevice.h \
zwift_play/zapBleUuids.h \
zwift_play/zapConstants.h \
zwift_play/zwiftPlayDevice.h \
zwift_play/zwiftclickremote.h \
virtualdevices/virtualdevice.h \
androidactivityresultreceiver.h \
androidadblog.h \
devices/apexbike/apexbike.h \
devices/volavabike/volavabike.h \
devices/discoveryoptions.h \
handleurl.h \
devices/iconceptelliptical/iconceptelliptical.h \
localipaddress.h \
devices/pelotonbike/pelotonbike.h \
devices/schwinn170bike/schwinn170bike.h \
devices/wahookickrheadwind/wahookickrheadwind.h \
devices/ypooelliptical/ypooelliptical.h \
devices/ziprotreadmill/ziprotreadmill.h \
devices/computrainerbike/Computrainer.h \
devices/trixterxdreambike/qserialdatasource.h \
devices/trixterxdreambike/serialdatasource.h \
devices/kettlerusbbike/KettlerUSB.h \
devices/daumbike/DaumUSB.h \
devices/freebeatbike/FreebeatUSB.h \
PathController.h \
characteristics/characteristicnotifier2a53.h \
characteristics/characteristicnotifier2a5b.h \
characteristics/characteristicnotifier2acc.h \
characteristics/characteristicnotifier2acd.h \
characteristics/characteristicnotifier2ad9.h \
characteristics/characteristicwriteprocessore005.h \
devices/computrainerbike/computrainerbike.h \
devices/volavausbbike/volavausbbike.h \
devices/volavausbbike/volavaprotocol.h \
devices/volavausbbike/volavapower.h \
devices/kettlerusbbike/kettlerusbbike.h \
devices/daumbike/daumbike.h \
devices/freebeatbike/freebeatbike.h \
devices/freebeatboombike/freebeatboombike.h \
definitions.h \
devices/fakeelliptical/fakeelliptical.h \
devices/faketreadmill/faketreadmill.h \
devices/lifefitnesstreadmill/lifefitnessworkout.h \
devices/lifefitnesstreadmill/lifefitnesstreadmill.h \
devices/mepanelbike/mepanelbike.h \
devices/nautilusbike/nautilusbike.h \
devices/nordictrackelliptical/nordictrackelliptical.h \
devices/nordictrackifitadbbike/nordictrackifitadbbike.h \
devices/nordictrackifitadbtreadmill/nordictrackifitadbtreadmill.h \
devices/octaneelliptical/octaneelliptical.h \
devices/octanetreadmill/octanetreadmill.h \
devices/proformellipticaltrainer/proformellipticaltrainer.h \
devices/proformrower/proformrower.h \
devices/proformwifibike/proformwifibike.h \
devices/proformwifitreadmill/proformwifitreadmill.h \
qmdnsengine/src/include/qmdnsengine/abstractserver.h \
qmdnsengine/src/include/qmdnsengine/bitmap.h \
qmdnsengine/src/include/qmdnsengine/browser.h \
qmdnsengine/src/include/qmdnsengine/cache.h \
qmdnsengine/src/include/qmdnsengine/dns.h \
qmdnsengine/src/include/qmdnsengine/hostname.h \
qmdnsengine/src/include/qmdnsengine/mdns.h \
qmdnsengine/src/include/qmdnsengine/message.h \
qmdnsengine/src/include/qmdnsengine/prober.h \
qmdnsengine/src/include/qmdnsengine/provider.h \
qmdnsengine/src/include/qmdnsengine/query.h \
qmdnsengine/src/include/qmdnsengine/record.h \
qmdnsengine/src/include/qmdnsengine/resolver.h \
qmdnsengine/src/include/qmdnsengine/server.h \
qmdnsengine/src/include/qmdnsengine/service.h \
qmdnsengine/src/src/bitmap_p.h \
qmdnsengine/src/src/browser_p.h \
qmdnsengine/src/src/cache_p.h \
qmdnsengine/src/src/hostname_p.h \
qmdnsengine/src/src/message_p.h \
qmdnsengine/src/src/prober_p.h \
qmdnsengine/src/src/provider_p.h \
qmdnsengine/src/src/query_p.h \
qmdnsengine/src/src/record_p.h \
qmdnsengine/src/src/resolver_p.h \
qmdnsengine/src/src/server_p.h \
qmdnsengine/src/src/service_p.h \
devices/activiotreadmill/activiotreadmill.h \
devices/bhfitnesselliptical/bhfitnesselliptical.h \
devices/bike.h \
devices/bluetooth.h \
devices/bluetoothdevice.h \
devices/deviceregistry.h \
characteristics/characteristicnotifier.h \
characteristics/characteristicnotifier2a37.h \
characteristics/characteristicnotifier2a63.h \
characteristics/characteristicnotifier2ad2.h \
characteristics/characteristicwriteprocessor.h \
characteristics/characteristicwriteprocessor2ad9.h \
devices/bowflext216treadmill/bowflext216treadmill.h \
devices/bowflextreadmill/bowflextreadmill.h \
devices/chronobike/chronobike.h \
devices/concept2skierg/concept2skierg.h \
devices/cscbike/cscbike.h \
devices/dircon/dircondiscovery.h \
devices/dircon/dirconmanager.h \
devices/dircon/dirconpacket.h \
devices/dircon/dirconprocessor.h \
devices/dircon/wahoodirconbike.h \
devices/dircon/wahoodircontreadmill.h \
devices/domyoselliptical/domyoselliptical.h \
devices/domyosrower/domyosrower.h \
devices/domyostreadmill/domyostreadmill.h \
devices/echelonconnectsport/echelonunlock.h \
devices/echelonconnectsport/echelonconnectsport.h \
devices/echelonrower/echelonrower.h \
devices/echelonstride/echelonstride.h \
devices/eliterizer/eliterizer.h \
devices/elitesterzosmart/elitesterzosmart.h \
devices/elliptical.h \
devices/eslinkertreadmill/eslinkertreadmill.h \
devices/fakebike/fakebike.h \
filedownloader.h \
devices/fitmetria_fanfit/fitmetria_fanfit.h \
devices/fitplusbike/fitplusbike.h \
devices/fitplusrower/fitplusrower.h \
devices/fitshowrower/fitshowrower.h \
devices/ftmsrower/ftmsrower.h \
homefitnessbuddy.h \
devices/horizongr7bike/horizongr7bike.h \
devices/iconceptbike/iconceptbike.h \
devices/kettlerclassicbike/kettlerclassicbike.h \
devices/kettlercoachrower/kettlercoachrower.h \
devices/kettlerclassicbike/kettlerclassicprotocol.h \
devices/kettlerrun7treadmill/kettlerrun7treadmill.h \
devices/keepbike/keepbike.h \
devices/kingsmithr1protreadmill/kingsmithr1protreadmill.h \
devices/kingsmithr2treadmill/kingsmithr2treadmill.h \
devices/m3ibike/m3ibike.h \
devices/fitshowtreadmill/fitshowtreadmill.h \
fit-sdk/FitDecode.h \
fit-sdk/FitDeveloperField.h \
fit-sdk/FitEncode.h \
fit-sdk/FitField.h \
fit-sdk/FitFieldDefinition.h \
fit-sdk/FitMesg.h \
fit-sdk/FitMesgDefinition.h \
fit-sdk/fit.hpp \
fit-sdk/fit_accelerometer_data_mesg.hpp \
fit-sdk/fit_accelerometer_data_mesg_listener.hpp \
fit-sdk/fit_accumulated_field.hpp \
fit-sdk/fit_accumulator.hpp \
fit-sdk/fit_activity_mesg.hpp \
fit-sdk/fit_activity_mesg_listener.hpp \
fit-sdk/fit_ant_channel_id_mesg.hpp \
fit-sdk/fit_ant_channel_id_mesg_listener.hpp \
fit-sdk/fit_ant_rx_mesg.hpp \
fit-sdk/fit_ant_rx_mesg_listener.hpp \
fit-sdk/fit_ant_tx_mesg.hpp \
fit-sdk/fit_ant_tx_mesg_listener.hpp \
fit-sdk/fit_aviation_attitude_mesg.hpp \
fit-sdk/fit_aviation_attitude_mesg_listener.hpp \
fit-sdk/fit_barometer_data_mesg.hpp \
fit-sdk/fit_barometer_data_mesg_listener.hpp \
fit-sdk/fit_bike_profile_mesg.hpp \
fit-sdk/fit_bike_profile_mesg_listener.hpp \
fit-sdk/fit_blood_pressure_mesg.hpp \
fit-sdk/fit_blood_pressure_mesg_listener.hpp \
fit-sdk/fit_buffer_encode.hpp \
fit-sdk/fit_buffered_mesg_broadcaster.hpp \
fit-sdk/fit_buffered_record_mesg.hpp \
fit-sdk/fit_buffered_record_mesg_broadcaster.hpp \
fit-sdk/fit_buffered_record_mesg_listener.hpp \
fit-sdk/fit_cadence_zone_mesg.hpp \
fit-sdk/fit_cadence_zone_mesg_listener.hpp \
fit-sdk/fit_camera_event_mesg.hpp \
fit-sdk/fit_camera_event_mesg_listener.hpp \
fit-sdk/fit_capabilities_mesg.hpp \
fit-sdk/fit_capabilities_mesg_listener.hpp \
fit-sdk/fit_climb_pro_mesg.hpp \
fit-sdk/fit_climb_pro_mesg_listener.hpp \
fit-sdk/fit_config.hpp \
fit-sdk/fit_connectivity_mesg.hpp \
fit-sdk/fit_connectivity_mesg_listener.hpp \
fit-sdk/fit_course_mesg.hpp \
fit-sdk/fit_course_mesg_listener.hpp \
fit-sdk/fit_course_point_mesg.hpp \
fit-sdk/fit_course_point_mesg_listener.hpp \
fit-sdk/fit_crc.hpp \
fit-sdk/fit_date_time.hpp \
fit-sdk/fit_decode.hpp \
fit-sdk/fit_developer_data_id_mesg.hpp \
fit-sdk/fit_developer_data_id_mesg_listener.hpp \
fit-sdk/fit_developer_field.hpp \
fit-sdk/fit_developer_field_definition.hpp \
fit-sdk/fit_developer_field_description.hpp \
fit-sdk/fit_developer_field_description_listener.hpp \
fit-sdk/fit_device_info_mesg.hpp \
fit-sdk/fit_device_info_mesg_listener.hpp \
fit-sdk/fit_device_settings_mesg.hpp \
fit-sdk/fit_device_settings_mesg_listener.hpp \
fit-sdk/fit_dive_alarm_mesg.hpp \
fit-sdk/fit_dive_alarm_mesg_listener.hpp \
fit-sdk/fit_dive_gas_mesg.hpp \
fit-sdk/fit_dive_gas_mesg_listener.hpp \
fit-sdk/fit_dive_settings_mesg.hpp \
fit-sdk/fit_dive_settings_mesg_listener.hpp \
fit-sdk/fit_dive_summary_mesg.hpp \
fit-sdk/fit_dive_summary_mesg_listener.hpp \
fit-sdk/fit_encode.hpp \
fit-sdk/fit_event_mesg.hpp \
fit-sdk/fit_event_mesg_listener.hpp \
fit-sdk/fit_exd_data_concept_configuration_mesg.hpp \
fit-sdk/fit_exd_data_concept_configuration_mesg_listener.hpp \
fit-sdk/fit_exd_data_field_configuration_mesg.hpp \
fit-sdk/fit_exd_data_field_configuration_mesg_listener.hpp \
fit-sdk/fit_exd_screen_configuration_mesg.hpp \
fit-sdk/fit_exd_screen_configuration_mesg_listener.hpp \
fit-sdk/fit_exercise_title_mesg.hpp \
fit-sdk/fit_exercise_title_mesg_listener.hpp \
fit-sdk/fit_factory.hpp \
fit-sdk/fit_field.hpp \
fit-sdk/fit_field_base.hpp \
fit-sdk/fit_field_capabilities_mesg.hpp \
fit-sdk/fit_field_capabilities_mesg_listener.hpp \
fit-sdk/fit_field_definition.hpp \
fit-sdk/fit_field_description_mesg.hpp \
fit-sdk/fit_field_description_mesg_listener.hpp \
fit-sdk/fit_file_capabilities_mesg.hpp \
fit-sdk/fit_file_capabilities_mesg_listener.hpp \
fit-sdk/fit_file_creator_mesg.hpp \
fit-sdk/fit_file_creator_mesg_listener.hpp \
fit-sdk/fit_file_id_mesg.hpp \
fit-sdk/fit_file_id_mesg_listener.hpp \
fit-sdk/fit_goal_mesg.hpp \
fit-sdk/fit_goal_mesg_listener.hpp \
fit-sdk/fit_gps_metadata_mesg.hpp \
fit-sdk/fit_gps_metadata_mesg_listener.hpp \
fit-sdk/fit_gyroscope_data_mesg.hpp \
fit-sdk/fit_gyroscope_data_mesg_listener.hpp \
fit-sdk/fit_hr_mesg.hpp \
fit-sdk/fit_hr_mesg_listener.hpp \
fit-sdk/fit_hr_zone_mesg.hpp \
fit-sdk/fit_hr_zone_mesg_listener.hpp \
fit-sdk/fit_hrm_profile_mesg.hpp \
fit-sdk/fit_hrm_profile_mesg_listener.hpp \
fit-sdk/fit_hrv_mesg.hpp \
fit-sdk/fit_hrv_mesg_listener.hpp \
fit-sdk/fit_jump_mesg.hpp \
fit-sdk/fit_jump_mesg_listener.hpp \
fit-sdk/fit_lap_mesg.hpp \
fit-sdk/fit_lap_mesg_listener.hpp \
fit-sdk/fit_length_mesg.hpp \
fit-sdk/fit_length_mesg_listener.hpp \
fit-sdk/fit_magnetometer_data_mesg.hpp \
fit-sdk/fit_magnetometer_data_mesg_listener.hpp \
fit-sdk/fit_memo_glob_mesg.hpp \
fit-sdk/fit_memo_glob_mesg_listener.hpp \
fit-sdk/fit_mesg.hpp \
fit-sdk/fit_mesg_broadcast_plugin.hpp \
fit-sdk/fit_mesg_broadcaster.hpp \
fit-sdk/fit_mesg_capabilities_mesg.hpp \
fit-sdk/fit_mesg_capabilities_mesg_listener.hpp \
fit-sdk/fit_mesg_definition.hpp \
fit-sdk/fit_mesg_definition_listener.hpp \
fit-sdk/fit_mesg_listener.hpp \
fit-sdk/fit_mesg_with_event.hpp \
fit-sdk/fit_mesg_with_event_broadcaster.hpp \
fit-sdk/fit_mesg_with_event_listener.hpp \
fit-sdk/fit_met_zone_mesg.hpp \
fit-sdk/fit_met_zone_mesg_listener.hpp \
fit-sdk/fit_monitoring_info_mesg.hpp \
fit-sdk/fit_monitoring_info_mesg_listener.hpp \
fit-sdk/fit_monitoring_mesg.hpp \
fit-sdk/fit_monitoring_mesg_listener.hpp \
fit-sdk/fit_nmea_sentence_mesg.hpp \
fit-sdk/fit_nmea_sentence_mesg_listener.hpp \
fit-sdk/fit_obdii_data_mesg.hpp \
fit-sdk/fit_obdii_data_mesg_listener.hpp \
fit-sdk/fit_ohr_settings_mesg.hpp \
fit-sdk/fit_ohr_settings_mesg_listener.hpp \
fit-sdk/fit_one_d_sensor_calibration_mesg.hpp \
fit-sdk/fit_one_d_sensor_calibration_mesg_listener.hpp \
fit-sdk/fit_pad_mesg.hpp \
fit-sdk/fit_pad_mesg_listener.hpp \
fit-sdk/fit_power_zone_mesg.hpp \
fit-sdk/fit_power_zone_mesg_listener.hpp \
fit-sdk/fit_profile.hpp \
fit-sdk/fit_protocol_validator.hpp \
fit-sdk/fit_record_mesg.hpp \
fit-sdk/fit_record_mesg_listener.hpp \
fit-sdk/fit_runtime_exception.hpp \
fit-sdk/fit_schedule_mesg.hpp \
fit-sdk/fit_schedule_mesg_listener.hpp \
fit-sdk/fit_sdm_profile_mesg.hpp \
fit-sdk/fit_sdm_profile_mesg_listener.hpp \
fit-sdk/fit_segment_file_mesg.hpp \
fit-sdk/fit_segment_file_mesg_listener.hpp \
fit-sdk/fit_segment_id_mesg.hpp \
fit-sdk/fit_segment_id_mesg_listener.hpp \
fit-sdk/fit_segment_lap_mesg.hpp \
fit-sdk/fit_segment_lap_mesg_listener.hpp \
fit-sdk/fit_segment_leaderboard_entry_mesg.hpp \
fit-sdk/fit_segment_leaderboard_entry_mesg_listener.hpp \
fit-sdk/fit_segment_point_mesg.hpp \
fit-sdk/fit_segment_point_mesg_listener.hpp \
fit-sdk/fit_session_mesg.hpp \
fit-sdk/fit_session_mesg_listener.hpp \
fit-sdk/fit_set_mesg.hpp \
fit-sdk/fit_set_mesg_listener.hpp \
fit-sdk/fit_slave_device_mesg.hpp \
fit-sdk/fit_slave_device_mesg_listener.hpp \
fit-sdk/fit_software_mesg.hpp \
fit-sdk/fit_software_mesg_listener.hpp \
fit-sdk/fit_speed_zone_mesg.hpp \
fit-sdk/fit_speed_zone_mesg_listener.hpp \
fit-sdk/fit_sport_mesg.hpp \
fit-sdk/fit_sport_mesg_listener.hpp \
fit-sdk/fit_stress_level_mesg.hpp \
fit-sdk/fit_stress_level_mesg_listener.hpp \
fit-sdk/fit_three_d_sensor_calibration_mesg.hpp \
fit-sdk/fit_three_d_sensor_calibration_mesg_listener.hpp \
fit-sdk/fit_timestamp_correlation_mesg.hpp \
fit-sdk/fit_timestamp_correlation_mesg_listener.hpp \
fit-sdk/fit_totals_mesg.hpp \
fit-sdk/fit_totals_mesg_listener.hpp \
fit-sdk/fit_training_file_mesg.hpp \
fit-sdk/fit_training_file_mesg_listener.hpp \
fit-sdk/fit_unicode.hpp \
fit-sdk/fit_user_profile_mesg.hpp \
fit-sdk/fit_user_profile_mesg_listener.hpp \
fit-sdk/fit_video_clip_mesg.hpp \
fit-sdk/fit_video_clip_mesg_listener.hpp \
fit-sdk/fit_video_description_mesg.hpp \
fit-sdk/fit_video_description_mesg_listener.hpp \
fit-sdk/fit_video_frame_mesg.hpp \
fit-sdk/fit_video_frame_mesg_listener.hpp \
fit-sdk/fit_video_mesg.hpp \
fit-sdk/fit_video_mesg_listener.hpp \
fit-sdk/fit_video_title_mesg.hpp \
fit-sdk/fit_video_title_mesg_listener.hpp \
fit-sdk/fit_watchface_settings_mesg.hpp \
fit-sdk/fit_watchface_settings_mesg_listener.hpp \
fit-sdk/fit_weather_alert_mesg.hpp \
fit-sdk/fit_weather_alert_mesg_listener.hpp \
fit-sdk/fit_weather_conditions_mesg.hpp \
fit-sdk/fit_weather_conditions_mesg_listener.hpp \
fit-sdk/fit_weight_scale_mesg.hpp \
fit-sdk/fit_weight_scale_mesg_listener.hpp \
fit-sdk/fit_workout_mesg.hpp \
fit-sdk/fit_workout_mesg_listener.hpp \
fit-sdk/fit_workout_session_mesg.hpp \
fit-sdk/fit_workout_session_mesg_listener.hpp \
fit-sdk/fit_workout_step_mesg.hpp \
fit-sdk/fit_workout_step_mesg_listener.hpp \
fit-sdk/fit_zones_target_mesg.hpp \
fit-sdk/fit_zones_target_mesg_listener.hpp \
devices/flywheelbike/flywheelbike.h \
devices/dyacomodels.h \
devices/ftmsbike/ftmsbike.h \
devices/ftmsbike/horizon5r_defaults.h \
devices/ftmsbike/speedracex_defaults.h \
devices/heartratebelt/heartratebelt.h \
homeform.h \
mywhooshlink.h \
garminconnect.h \
devices/horizontreadmill/horizontreadmill.h \
devices/ypootreadmill/ypootreadmill.h \
devices/ypootreadmill/ypoom5control.h \
devices/ypootreadmill/ypoom5distance.h \
devices/inspirebike/inspirebike.h \
ios/lockscreen.h \
keepawakehelper.h \
macos/lockscreen.h \
ios/M3iIOS-Interface.h \
material.h \
devices/mcfbike/mcfbike.h \
metric.h \
devices/nautiluselliptical/nautiluselliptical.h \
devices/nautilustreadmill/nautilustreadmill.h \
devices/npecablebike/npecablebike.h \
devices/pafersbike/pafersbike.h \
devices/pafersrower/pafersrower.h \
devices/paferstreadmill/paferstreadmill.h \
peloton.h \
powerzonepack.h \
devices/proformbike/proformbike.h \
devices/proformelliptical/proformelliptical.h \
devices/proformtreadmill/proformtreadmill.h \
devices/proformtreadmill/fitproprotocol.h \
qdebugfixup.h \
qfit.h \
qmdnsengine_export.h \
qzsettings.h \
devices/renphobike/renphobike.h \
devices/rower.h \
devices/schwinnic4bike/schwinnic4bike.h \
screencapture.h \
sessionline.h \
devices/shuaa5treadmill/shuaa5treadmill.h \
signalhandler.h \
simplecrypt.h \
devices/skandikawiribike/skandikawiribike.h \
devices/smartrowrower/smartrowrower.h \
devices/smartspin2k/smartspin2k.h \
devices/waterrowerusb/waterrowerusb.h \
smtpclient/src/SmtpMime \
smtpclient/src/emailaddress.h \
smtpclient/src/mimeattachment.h \
smtpclient/src/mimecontentformatter.h \
smtpclient/src/mimefile.h \
smtpclient/src/mimehtml.h \
smtpclient/src/mimeinlinefile.h \
smtpclient/src/mimemessage.h \
smtpclient/src/mimemultipart.h \
smtpclient/src/mimepart.h \
smtpclient/src/mimetext.h \
smtpclient/src/quotedprintable.h \
smtpclient/src/smtpclient.h \
smtpclient/src/smtpexports.h \
devices/snodebike/snodebike.h \
devices/solebike/solebike.h \
devices/soleelliptical/soleelliptical.h \
devices/solef80treadmill/solef80treadmill.h \
devices/spirittreadmill/spirittreadmill.h \
devices/sportsplusbike/sportsplusbike.h \
devices/sportstechbike/sportstechbike.h \
devices/strydrunpowersensor/strydrunpowersensor.h \
devices/tacxneo2/tacxneo2.h \
tcpclientinfosender.h \
devices/technogymmyruntreadmill/technogymmyruntreadmill.h \
devices/technogymmyruntreadmillrfcomm/technogymmyruntreadmillrfcomm.h \
templateinfosender.h \
templateinfosenderbuilder.h \
webtranslation.h \
devices/stagesbike/stagesbike.h \
devices/kettlerracersbike/kettlerracersbike.h \
devices/kettlerracersbike/kettlerhandshake.h \
devices/kettlerracersbike/kettlercsctelemetry.h \
devices/kettlerracersbike/kettlersimcontrol.h \
devices/kettlerc12bike/kettlerc12bike.h \
devices/toorxtreadmill/toorxtreadmill.h \
devices/iconsolebike/iconsolebike.h \
gpx.h \
devices/treadmill.h \
devices/treadmillcalories.h \
mainwindow.h \
trainprogram.h \
devices/truetreadmill/truetreadmill.h \
devices/trxappgateusbbike/trxappgateusbbike.h \
devices/trxappgateusbtreadmill/trxappgateusbtreadmill.h \
devices/ultrasportbike/ultrasportbike.h \
devices/xcxbike/xcxbike.h \
virtualdevices/virtualbike.h \
virtualdevices/virtualrower.h \
virtualdevices/virtualrowercadence.h \
virtualdevices/virtualtreadmill.h \
devices/domyosbike/domyosbike.h \
devices/wahookickrsnapbike/wahookickrsnapbike.h \
devices/wahookickruntreadmill/wahookickruntreadmill.h \
wobjectdefs.h \
wobjectimpl.h \
devices/yesoulbike/yesoulbike.h \
scanrecordresult.h \
windows_zwift_incline_paddleocr_thread.h \
workoutimport.h \
zwiftworkout.h


exists(secret.h): HEADERS += secret.h

!ios: HEADERS += charts.h

!ios: FORMS += \
   charts.ui \
	mainwindow.ui

# Translation files - 30 most used languages worldwide
CONFIG += lrelease
LRELEASE_DIR = $$PWD/translations

TRANSLATIONS += \
    $$PWD/translations/qdomyos-zwift_it.ts \
    $$PWD/translations/qdomyos-zwift_de.ts \
    $$PWD/translations/qdomyos-zwift_fr.ts \
    $$PWD/translations/qdomyos-zwift_es.ts \
    $$PWD/translations/qdomyos-zwift_pt.ts \
    $$PWD/translations/qdomyos-zwift_pt_BR.ts \
    $$PWD/translations/qdomyos-zwift_ru.ts \
    $$PWD/translations/qdomyos-zwift_zh_CN.ts \
    $$PWD/translations/qdomyos-zwift_zh_TW.ts \
    $$PWD/translations/qdomyos-zwift_ja.ts \
    $$PWD/translations/qdomyos-zwift_ko.ts \
    $$PWD/translations/qdomyos-zwift_ar.ts \
    $$PWD/translations/qdomyos-zwift_hi.ts \
    $$PWD/translations/qdomyos-zwift_tr.ts \
    $$PWD/translations/qdomyos-zwift_vi.ts \
    $$PWD/translations/qdomyos-zwift_pl.ts \
    $$PWD/translations/qdomyos-zwift_uk.ts \
    $$PWD/translations/qdomyos-zwift_nl.ts \
    $$PWD/translations/qdomyos-zwift_th.ts \
    $$PWD/translations/qdomyos-zwift_id.ts \
    $$PWD/translations/qdomyos-zwift_ro.ts \
    $$PWD/translations/qdomyos-zwift_cs.ts \
    $$PWD/translations/qdomyos-zwift_el.ts \
    $$PWD/translations/qdomyos-zwift_sv.ts \
    $$PWD/translations/qdomyos-zwift_hu.ts \
    $$PWD/translations/qdomyos-zwift_fi.ts \
    $$PWD/translations/qdomyos-zwift_no.ts \
    $$PWD/translations/qdomyos-zwift_da.ts \
    $$PWD/translations/qdomyos-zwift_he.ts \
    $$PWD/translations/qdomyos-zwift_ca.ts \
    $$PWD/translations/qdomyos-zwift_bg.ts \
    $$PWD/translations/qdomyos-zwift_sk.ts \
    $$PWD/translations/qdomyos-zwift_sl.ts \
    $$PWD/translations/qdomyos-zwift_et.ts \
    $$PWD/translations/qdomyos-zwift_lv.ts \
    $$PWD/translations/qdomyos-zwift_lt.ts \
    $$PWD/translations/qdomyos-zwift_hr.ts

# Qt compiles .ts to .qm files before building the resource file.
# .qm files are ignored by git and embedded through translations.qrc.

RESOURCES += \
   icons.qrc \
	qml.qrc \
	translations.qrc

# The two largest settings pages (settings.qml about 1.1 MB, settings-tiles.qml about 285 KB)
# are compiled at build time: otherwise their first open after an install or an update compiles
# them right then and the app freezes (for seconds with settings.qml). The engine takes a unit
# compiled ahead by its qrc path before the source (QQmlTypeLoader::getType, Qt 5.15).
# Not CONFIG += qtquickcompiler: it removes every .qml and .js file from the resources, and the
# settings search reads qrc:/settings.qml as text, the charts read the templates in
# inner_templates/. So the pages stay in qml.qrc, at the same paths as in settings-qmlcache.qrc,
# which only lists them for qmlcachegen: the qrc path of each page and the loader (not a resource).
# The source in qml.qrc is also what the engine falls back to when the compiled unit does not
# match the Qt version (no error then, the page is compiled at run time as before).
# Adding a page: the same file in SETTINGS_QMLCACHE_FILES and in settings-qmlcache.qrc (missing
# in the first, the link fails; missing in the second, qmlcachegen fails), and in qml.qrc.
# iOS builds from the committed Xcode project, not from this file: the new qmlcache_<page>_qml.cpp
# goes into its target next to settings_qmlcache_loader.cpp (missing there, the iOS link fails),
# and a qmlcachegen line for it into build-qrc-qml.sh (the local iOS build).
# Do not combine with CONFIG += qtquickcompiler: both would define the same compiled units.
SETTINGS_QMLCACHE_QRC = $$PWD/settings-qmlcache.qrc
SETTINGS_QMLCACHE_FILES = $$PWD/settings.qml $$PWD/settings-tiles.qml
qtPrepareTool(SETTINGS_QMLCACHEGEN, qmlcachegen)

settings_qmlcache.input = SETTINGS_QMLCACHE_FILES
settings_qmlcache.output = qmlcache_${QMAKE_FILE_BASE}_qml$${first(QMAKE_EXT_CPP)}
settings_qmlcache.commands = $$SETTINGS_QMLCACHEGEN --resource=$$shell_quote($$SETTINGS_QMLCACHE_QRC) -o ${QMAKE_FILE_OUT} ${QMAKE_FILE_IN}
settings_qmlcache.depends = $$SETTINGS_QMLCACHE_QRC
settings_qmlcache.name = qmlcachegen ${QMAKE_FILE_IN}
settings_qmlcache.variable_out = GENERATED_SOURCES
settings_qmlcache.dependency_type = TYPE_C

# registers the compiled pages with the engine at start-up; the output name has to end with
# qmlcache_loader.cpp, that is how qmlcachegen knows it writes the loader
settings_qmlcache_loader.input = SETTINGS_QMLCACHE_QRC
settings_qmlcache_loader.output = settings_qmlcache_loader.cpp
settings_qmlcache_loader.commands = $$SETTINGS_QMLCACHEGEN --resource-file-mapping=$$shell_quote($$SETTINGS_QMLCACHE_QRC) -o ${QMAKE_FILE_OUT} ${QMAKE_FILE_IN}
settings_qmlcache_loader.name = qmlcachegen loader ${QMAKE_FILE_IN}
settings_qmlcache_loader.variable_out = SOURCES
settings_qmlcache_loader.dependency_type = TYPE_C
settings_qmlcache_loader.CONFIG = combine

# rebuilt by a new qmlcachegen (another Qt), as qtquickcompiler.prf does
unix {
    settings_qmlcache.depends += $$SETTINGS_QMLCACHEGEN
    settings_qmlcache_loader.depends += $$SETTINGS_QMLCACHEGEN
}

QMAKE_EXTRA_COMPILERS += settings_qmlcache settings_qmlcache_loader

DISTFILES += \
    $$PWD/android/assets/ca_cert.pem \
    $$PWD/android/assets/client_cert.pem \
    $$PWD/android/assets/client_key.pem \
    $$PWD/android/libs/android_antlib_4-16-0.aar \
    $$PWD/android/libs/ciq-companion-app-sdk-2.0.3.aar \
    $$PWD/android/libs/zaplibrary-debug.aar \
    $$PWD/android/proto/activitylog/ActivityLog.proto \
    $$PWD/android/proto/activitylog/ActivityLogError.proto \
    $$PWD/android/proto/activitylog/ActivityLogEvent.proto \
    $$PWD/android/proto/activitylog/ActivityLogMetadata.proto \
    $$PWD/android/proto/activitylog/ActivityLogService.proto \
    $$PWD/android/proto/activitylog/ActivityLogStats.proto \
    $$PWD/android/proto/activitylog/ActivityLogSummary.proto \
    $$PWD/android/proto/activitylog/ActivityLogUtils.proto \
    $$PWD/android/proto/antplus/AntPlusDevice.proto \
    $$PWD/android/proto/antplus/AntPlusService.proto \
    $$PWD/android/proto/appnavigation/AppNavigationService.proto \
    $$PWD/android/proto/appnavigation/ForegroundClasses.proto \
    $$PWD/android/proto/appnavigation/ForegroundFqns.proto \
    $$PWD/android/proto/appnavigation/ForegroundRequest.proto \
    $$PWD/android/proto/appnavigation/TouchEvent.proto \
    $$PWD/android/proto/appstore/AppStoreActionRequest.proto \
    $$PWD/android/proto/appstore/AppStoreApp.proto \
    $$PWD/android/proto/appstore/AppStoreAppStatus.proto \
    $$PWD/android/proto/appstore/AppStoreService.proto \
    $$PWD/android/proto/appstore/AppStoreState.proto \
    $$PWD/android/proto/appstore/StorageStats.proto \
    $$PWD/android/proto/auth/AuthError.proto \
    $$PWD/android/proto/auth/AuthService.proto \
    $$PWD/android/proto/bluetooth/BluetoothConnectionState.proto \
    $$PWD/android/proto/bluetooth/BluetoothDevice.proto \
    $$PWD/android/proto/bluetooth/BluetoothDeviceType.proto \
    $$PWD/android/proto/bluetooth/BluetoothService.proto \
    $$PWD/android/proto/client_analytics.proto \
    $$PWD/android/proto/club/ClubSettingsService.proto \
    $$PWD/android/proto/console/ConsoleError.proto \
    $$PWD/android/proto/console/ConsoleInfo.proto \
    $$PWD/android/proto/console/ConsoleService.proto \
    $$PWD/android/proto/console/ConsoleState.proto \
    $$PWD/android/proto/console/ConsoleType.proto \
    $$PWD/android/proto/console/calibration/InclineCalibration.proto \
    $$PWD/android/proto/console/calibration/InclineCalibrationService.proto \
    $$PWD/android/proto/console/calibration/ThrottleCalibration.proto \
    $$PWD/android/proto/console/calibration/ThrottleCalibrationService.proto \
    $$PWD/android/proto/console/constantwatts/ConstantWattsService.proto \
    $$PWD/android/proto/console/idlelockout/IdleModeLockout.proto \
    $$PWD/android/proto/console/idlelockout/IdleModeLockoutService.proto \
    $$PWD/android/proto/console/keypress/KeyCode.proto \
    $$PWD/android/proto/console/keypress/KeyPress.proto \
    $$PWD/android/proto/console/keypress/KeyPressService.proto \
    $$PWD/android/proto/console/proximity/ProximitySensingService.proto \
    $$PWD/android/proto/console/sleep/SleepState.proto \
    $$PWD/android/proto/console/sleep/SleepStateService.proto \
    $$PWD/android/proto/console/spoofing/ConsoleSpoofingService.proto \
    $$PWD/android/proto/console/spoofing/SpoofPartNumberResult.proto \
    $$PWD/android/proto/console/tdf/TDFChainRingConfig.proto \
    $$PWD/android/proto/console/tdf/TDFGear.proto \
    $$PWD/android/proto/console/tdf/TDFGearConfig.proto \
    $$PWD/android/proto/console/tdf/TDFGearService.proto \
    $$PWD/android/proto/console/tdf/TDFRearCassetteConfig.proto \
    $$PWD/android/proto/console/update/FirmwareType.proto \
    $$PWD/android/proto/console/update/FirmwareUpdateFile.proto \
    $$PWD/android/proto/console/update/FirmwareUpdateService.proto \
    $$PWD/android/proto/console/update/FirmwareUpdateState.proto \
    $$PWD/android/proto/console/update/FirmwareUpdateStatus.proto \
    $$PWD/android/proto/console/useractivity/UserActivity.proto \
    $$PWD/android/proto/console/useractivity/UserActivityService.proto \
    $$PWD/android/proto/console/virtualdmk/VirtualDMKService.proto \
    $$PWD/android/proto/featuregates/FeatureGateFacet.proto \
    $$PWD/android/proto/featuregates/FeatureGateResult.proto \
    $$PWD/android/proto/featuregates/FeatureGateRule.proto \
    $$PWD/android/proto/featuregates/FeatureGateService.proto \
    $$PWD/android/proto/featuregates/GatedFeature.proto \
    $$PWD/android/proto/firebase/perf/v1/perf_metric.proto \
    $$PWD/android/proto/google/protobuf/any.proto \
    $$PWD/android/proto/google/protobuf/api.proto \
    $$PWD/android/proto/google/protobuf/duration.proto \
    $$PWD/android/proto/google/protobuf/empty.proto \
    $$PWD/android/proto/google/protobuf/field_mask.proto \
    $$PWD/android/proto/google/protobuf/source_context.proto \
    $$PWD/android/proto/google/protobuf/struct.proto \
    $$PWD/android/proto/google/protobuf/timestamp.proto \
    $$PWD/android/proto/google/protobuf/type.proto \
    $$PWD/android/proto/google/protobuf/wrappers.proto \
    $$PWD/android/proto/settings/BrightnessService.proto \
    $$PWD/android/proto/settings/DemoModeService.proto \
    $$PWD/android/proto/settings/FanStateService.proto \
    $$PWD/android/proto/settings/MaxSpeedService.proto \
    $$PWD/android/proto/settings/Settings.proto \
    $$PWD/android/proto/settings/SystemUnitsService.proto \
    $$PWD/android/proto/settings/TimeZoneService.proto \
    $$PWD/android/proto/settings/VideoQualityService.proto \
    $$PWD/android/proto/settings/VolumeService.proto \
    $$PWD/android/proto/settings/hdmi/HdmiSoundService.proto \
    $$PWD/android/proto/settings/heartrate/HeartRateSettings.proto \
    $$PWD/android/proto/settings/heartrate/HeartRateSettingsService.proto \
    $$PWD/android/proto/settings/heartrate/HeartRateZone.proto \
    $$PWD/android/proto/settings/heartrate/HeartRateZoneNumber.proto \
    $$PWD/android/proto/settings/lighting/LightingService.proto \
    $$PWD/android/proto/speedservice.protoset \
    $$PWD/android/proto/user/Address.proto \
    $$PWD/android/proto/user/Birthday.proto \
    $$PWD/android/proto/user/EmailAddress.proto \
    $$PWD/android/proto/user/Gender.proto \
    $$PWD/android/proto/user/Height.proto \
    $$PWD/android/proto/user/LatestAcceptedTermsVersion.proto \
    $$PWD/android/proto/user/Name.proto \
    $$PWD/android/proto/user/RequiredTermsVersion.proto \
    $$PWD/android/proto/user/SubscriptionProvider.proto \
    $$PWD/android/proto/user/User.proto \
    $$PWD/android/proto/user/UserError.proto \
    $$PWD/android/proto/user/UserInvited.proto \
    $$PWD/android/proto/user/UserInvitedList.proto \
    $$PWD/android/proto/user/UserList.proto \
    $$PWD/android/proto/user/UserService.proto \
    $$PWD/android/proto/user/UserTier.proto \
    $$PWD/android/proto/user/WarningAcceptance.proto \
    $$PWD/android/proto/user/Weight.proto \
    $$PWD/android/proto/util/ConnectionError.proto \
    $$PWD/android/proto/util/IFitError.proto \
    $$PWD/android/proto/util/InputError.proto \
    $$PWD/android/proto/util/NetworkError.proto \
    $$PWD/android/proto/util/Util.proto \
    $$PWD/android/proto/workout/CadenceService.proto \
    $$PWD/android/proto/workout/CaloriesBurnedService.proto \
    $$PWD/android/proto/workout/CaloriesPerHourService.proto \
    $$PWD/android/proto/workout/DistanceService.proto \
    $$PWD/android/proto/workout/ElapsedTimeService.proto \
    $$PWD/android/proto/workout/ElevationService.proto \
    $$PWD/android/proto/workout/FiveHundredSplitService.proto \
    $$PWD/android/proto/workout/GearService.proto \
    $$PWD/android/proto/workout/HeartRateService.proto \
    $$PWD/android/proto/workout/InclineService.proto \
    $$PWD/android/proto/workout/LapTimeService.proto \
    $$PWD/android/proto/workout/MapWorkoutService.proto \
    $$PWD/android/proto/workout/PauseTimeRemainingService.proto \
    $$PWD/android/proto/workout/ProgrammedWorkoutSessionError.proto \
    $$PWD/android/proto/workout/ProgrammedWorkoutSessionService.proto \
    $$PWD/android/proto/workout/ResistanceService.proto \
    $$PWD/android/proto/workout/RingService.proto \
    $$PWD/android/proto/workout/RpmService.proto \
    $$PWD/android/proto/workout/SmartAdjustService.proto \
    $$PWD/android/proto/workout/SpeedService.proto \
    $$PWD/android/proto/workout/StepCountService.proto \
    $$PWD/android/proto/workout/StrokesPerMinuteService.proto \
    $$PWD/android/proto/workout/StrokesService.proto \
    $$PWD/android/proto/workout/WattsService.proto \
    $$PWD/android/proto/workout/WorkoutError.proto \
    $$PWD/android/proto/workout/WorkoutResult.proto \
    $$PWD/android/proto/workout/WorkoutService.proto \
    $$PWD/android/proto/workout/WorkoutState.proto \
    $$PWD/android/proto/workout/activepulse/ActivePulseActiveState.proto \
    $$PWD/android/proto/workout/activepulse/ActivePulseScalingState.proto \
    $$PWD/android/proto/workout/activepulse/ActivePulseService.proto \
    $$PWD/android/proto/workout/activepulse/ActivePulseState.proto \
    $$PWD/android/proto/workout/data/Control.proto \
    $$PWD/android/proto/workout/data/ControlType.proto \
    $$PWD/android/proto/workout/data/ItemType.proto \
    $$PWD/android/proto/workout/data/RingState.proto \
    $$PWD/android/proto/workout/data/ScaledControls.proto \
    $$PWD/android/proto/workout/data/Workout.proto \
    $$PWD/android/proto/workout/data/WorkoutCategory.proto \
    $$PWD/android/proto/workout/data/WorkoutFilter.proto \
    $$PWD/android/proto/workout/data/WorkoutSegmentDescriptor.proto \
    $$PWD/android/proto/workout/data/WorkoutSessionItem.proto \
    $$PWD/android/proto/workout/data/WorkoutSessionState.proto \
    $$PWD/android/proto/workout/data/WorkoutTargetType.proto \
    $$PWD/android/proto/workout/data/WorkoutType.proto \
    $$PWD/android/proto/workout/data/map/MapCoordinate.proto \
    $$PWD/android/proto/workout/data/map/MapViewType.proto \
    $$PWD/android/proto/workout/data/recovery/RecoveredSession.proto \
    $$PWD/android/proto/workout/data/recovery/RecoveredWorkoutSessionItem.proto \
    $$PWD/android/proto/workout/data/video/MusicRegion.proto \
    $$PWD/android/proto/workout/data/video/Sources.proto \
    $$PWD/android/proto/workout/data/video/VideoSourceHls.proto \
    $$PWD/android/proto/workout/data/video/VideoSourceStream.proto \
    $$PWD/android/res/xml/device_filter.xml \
    $$PWD/android/src/BikeChannelController.java \
    $$PWD/android/src/BleAdvertiser.java \
   $$PWD/android/src/CSafeRowerUSBHID.java \
    $$PWD/android/src/ContentHelper.java \
    $$PWD/android/src/CustomQtActivity.java \
    $$PWD/android/src/Garmin.java \
    $$PWD/android/src/FitProDeviceService.kt \
   $$PWD/android/src/HidBridge.java \
    $$PWD/android/src/IQMessageReceiverWrapper.java \
    $$PWD/android/src/LocationHelper.java \
    $$PWD/android/src/MediaButtonReceiver.java \
    $$PWD/android/src/MediaProjection.java \
    $$PWD/android/src/NotificationUtils.java \
    $$PWD/android/src/QLog.java \
    $$PWD/android/src/ScreenCaptureService.java \
    $$PWD/android/src/Shortcuts.java \
    $$PWD/android/src/WearableController.java \
    $$PWD/android/src/WearableMessageListenerService.java \
    $$PWD/android/src/ZapClickLayer.java \
    $$PWD/android/src/ZwiftAPI.java \
    $$PWD/android/src/ZwiftHubBike.java \
    $$PWD/android/src/main/proto/zwift_hub.proto \
    $$PWD/android/src/main/proto/zwift_messages.proto \
    .clang-format \
   AppxManifest.xml \
   android/AndroidManifest.xml \
	android/build.gradle \
	android/gradle/wrapper/gradle-wrapper.jar \
	android/gradle/wrapper/gradle-wrapper.properties \
	android/gradlew \
	android/gradlew.bat \
   android/res/layout/floating_layout.xml \
	android/res/values/libs.xml \
	android/res/values/ids.xml \
	android/res/drawable/ic_launcher_background.xml \
	android/res/drawable/ic_launcher_foreground.xml \
	android/res/drawable/ic_launcher_monochrome.xml \
	android/res/mipmap-anydpi-v26/ic_launcher.xml \
	android/res/mipmap-anydpi-v26/ic_launcher_round.xml \
	android/res/mipmap-anydpi-v33/ic_launcher.xml \
	android/res/mipmap-anydpi-v33/ic_launcher_round.xml \
	android/src/Ant.java \
	android/src/ChannelService.java \
   android/src/FloatingBubble.java \
   android/src/FloatingHandler.java \
   android/src/FloatingWindowGFG.java \
   android/src/ForegroundService.java \
   android/src/NotificationClient.java \
   android/src/QZAdbRemote.java \
        android/src/ScanRecordResult.java \
        android/src/NativeScanCallback.java \
   android/src/HeartChannelController.java \
	android/src/MyActivity.java \
	android/src/PowerChannelController.java \
	android/src/SpeedChannelController.java \
   android/src/SDMChannelController.java \
    android/src/Usbserial.java \
   android/src/com/cgutman/adblib/AdbBase64.java \
   android/src/com/cgutman/adblib/AdbConnection.java \
   android/src/com/cgutman/adblib/AdbCrypto.java \
   android/src/com/cgutman/adblib/AdbProtocol.java \
   android/src/com/cgutman/adblib/AdbStream.java \
   android/src/com/cgutman/adblib/package-info.java \
   android/src/com/cgutman/androidremotedebugger/AdbUtils.java \
   android/src/com/cgutman/androidremotedebugger/adblib/AndroidBase64.java \
   android/src/com/cgutman/androidremotedebugger/console/CommandHistory.java \
   android/src/com/cgutman/androidremotedebugger/console/ConsoleBuffer.java \
   android/src/com/cgutman/androidremotedebugger/devconn/DeviceConnection.java \
   android/src/com/cgutman/androidremotedebugger/devconn/DeviceConnectionListener.java \
   android/src/com/cgutman/androidremotedebugger/service/ShellListener.java \
   android/src/com/cgutman/androidremotedebugger/service/ShellService.java \
   android/src/com/cgutman/androidremotedebugger/ui/Dialog.java \
   android/src/com/cgutman/androidremotedebugger/ui/SpinnerDialog.java \
	android/src/com/dsi/ant/channel/PredefinedNetwork.java \
    android/gradle.properties \
    android/proguard-rules.pro \
	android/src/org/qtproject/qt/android/purchasing/Security.java \
	android/src/org/qtproject/qt/android/purchasing/InAppPurchase.java \
	android/src/org/qtproject/qt/android/purchasing/Base64.java \
	android/src/org/qtproject/qt/android/purchasing/Base64DecoderException.java \
	ios/AppDelegate.swift \
	ios/BLEPeripheralManager.swift \
	ios/LiveActivityManager.swift

win32: DISTFILES += \
   $$PWD/adb/AdbWinApi.dll \
	$$PWD/adb/AdbWinUsbApi.dll \
	$$PWD/adb/adb.exe \


ios {
    ios_icon.files = $$files($$PWD/icons/ios/*.png)
	 QMAKE_BUNDLE_DATA += ios_icon
}

ios {
    # AVFoundation is used by the background keep alive (silent audio session)
    LIBS += -framework AVFoundation -framework AVKit -framework CoreMedia -framework CoreVideo

    OBJECTIVE_SOURCES += ios/lockscreen.mm \
    ios/ios_eliteariafan.mm \
    ios/ios_app_delegate.mm \
    ios/ios_background_keepalive.mm \
    ios/ios_liveactivity.mm \
    ios/ios_floating_metrics.mm \
	 fit-sdk/FitDecode.mm \
	 fit-sdk/FitDeveloperField.mm \
	 fit-sdk/FitEncode.mm \
	 fit-sdk/FitField.mm \
	 fit-sdk/FitFieldDefinition.mm \
	 fit-sdk/FitMesg.mm \
         fit-sdk/FitMesgDefinition.mm \
         ios/M3iNS.mm \

    SOURCES += ios/M3iNSQT.cpp

    OBJECTIVE_HEADERS += ios/M3iNS.h \
    ios/ios_liveactivity.h \
    ios/ios_floating_metrics.h \
    ios/ios_background_keepalive.h

    QMAKE_INFO_PLIST = ios/Info.plist
	 QMAKE_ASSET_CATALOGS = $$PWD/ios/Images.xcassets
	 QMAKE_ASSET_CATALOGS_APP_ICON = "AppIcon"
	 QMAKE_ASSET_CATALOGS_BUILD_PATH = $$PWD/ios/ 

    TARGET = qdomyoszwift
	 QMAKE_TARGET_BUNDLE_PREFIX = org.cagnulein
    
    # iOS Code Signing Configuration - handled manually in Xcode project
    
    DEFINES+=_Nullable_result=_Nullable NS_FORMAT_ARGUMENT\\(A\\)=
}

HEADERS += \
    mqttpublisher.h \
    androidstatusbar.h \
    fontmanager.h

SOURCES += \
    mqttpublisher.cpp \
    androidstatusbar.cpp \
    fontmanager.cpp

include($$PWD/purchasing/purchasing.pri)
INCLUDEPATH += purchasing/qmltypes
INCLUDEPATH += purchasing/inapp

WINRT_MANIFEST = AppxManifest.xml

VERSION = 2.22.0

