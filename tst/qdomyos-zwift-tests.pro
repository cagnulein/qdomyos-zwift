GOOGLETEST_DIR = $$PWD/googletest

include(../defaults.pri)
include(gtest_dependency.pri)

TEMPLATE = app

RESOURCES += Devices/ypoom5distance.qrc Devices/logreplay.qrc

CONFIG += console c++17
CONFIG -= app_bundle
CONFIG += thread
CONFIG += androidextras
# As in src/qdomyos-zwift.pri: the library is built in debug there and uses QtHttpServer, the tests link with it
mingw {
    CONFIG += debug
    qtHaveModule(httpserver): QT += httpserver
}

SOURCES += \
        Devices/TrixterXDreamBike/TrixterXDreamPacketInterpreterTests.cpp \
        Devices/TrixterXDreamBike/trixterxdreambikestub.cpp \
        Devices/TrixterXDreamBike/trixterxdreambiketestsuite.cpp \
        Devices/bluetoothdevicetestdata.cpp \
        Devices/bluetoothdevicetestdatabuilder.cpp \
        Devices/bluetoothdevicetestsuite.cpp \
        Devices/bluetoothsignalreceiver.cpp \
        Devices/devicediscoveryinfo.cpp \
        Devices/dirconloopbacktestsuite.cpp \
        Devices/deviceindex.cpp \
        Devices/devicenamepatterngroup.cpp \
        Devices/devicetestdataindex.cpp \
        Devices/fakedevicetests.cpp \
        Devices/virtualroweradvertisingtests.cpp \
        Devices/kettlerracersbiketests.cpp \
        Erg/ergtabletestsuite.cpp \
        GarminConnect/garminconnecttestsuite.cpp \
        TrainingProgram/trainprogramtestsuite.cpp \
        TrainingProgram/trainprogramresumetests.cpp \
        TrainingProgram/trainingprogrampathtests.cpp \
        ToolTests/qfittestsuite.cpp \
        ToolTests/metrictestsuite.cpp \
        ToolTests/sessiontargetspeedtests.cpp \
        ToolTests/treadmillrunnclosedlooptests.cpp \
        ToolTests/treadmillcaloriestests.cpp \
        ToolTests/declinewattstests.cpp \
        ToolTests/strydbatterytoasttests.cpp \
        ToolTests/corospod2protocoltests.cpp \
        ToolTests/datafoldertests.cpp \
        ToolTests/ksespinclinationtests.cpp \
        ToolTests/fitshowstartspeedgatetests.cpp \
        ToolTests/fitshowadvertisementtests.cpp \
        ToolTests/targetzonetiletests.cpp \
        ToolTests/datelocaletests.cpp \
        ToolTests/nextsteptiletests.cpp \
        ToolTests/resistancepresettilelabeltests.cpp \
        ToolTests/voiceoverpagetests.cpp \
        ToolTests/sessionhistorytests.cpp \
        ToolTests/windowonscreentests.cpp \
        ToolTests/workoutreplaytests.cpp \
        ToolTests/workoutsnapshottests.cpp \
        ToolTests/charttiletests.cpp \
        ToolTests/tilesizetests.cpp \
        ToolTests/gearsdrivetests.cpp \
        ToolTests/resistanceleveltests.cpp \
        ToolTests/currentsetuptests.cpp \
        ToolTests/pelotonstarttests.cpp \
        ToolTests/requiredspeedgoaltests.cpp \
        ToolTests/workoutgoaltests.cpp \
        ToolTests/testsettingstestsuite.cpp \
        ToolTests/testsettingssecuritytestsuite.cpp \
        ToolTests/profilesettingsdecrypttests.cpp \
        ToolTests/testtrainingloadtestsuite.cpp \
        ToolTests/zwiftworkouttestsuite.cpp \
        ToolTests/workoutimporttestsuite.cpp \
        ToolTests/windowsappmodetests.cpp \
        Tools/testsettings.cpp \
        Tools/typeidgenerator.cpp \
        Devices/TestSchwinn411510EParser.cpp \
        Devices/TestSchwinnC7Resistance.cpp \
        Devices/TestVolavaUSBProtocol.cpp \
        Devices/TestKettlerUSBProtocol.cpp \
        Devices/TestZwiftRideController.cpp \
        Devices/TestShimanoDi2Controller.cpp \
        Devices/TestApexBikeParser.cpp \
        Devices/TestEchelonUnlock.cpp \
        Devices/TestEchelonStrideTelemetry.cpp \
        Devices/TestFitProProtocol.cpp \
        Devices/TestNautilusTreadmillParser.cpp \
        Devices/TestBowflexT216TreadmillParser.cpp \
        Devices/TestChronoBikeParser.cpp \
        Devices/TestFtmsBikeResistance.cpp \
        Devices/TestBkoolBikeCadence.cpp \
        Devices/TestMyxBikeSensor.cpp \
        Devices/TestEliteSimulation.cpp \
        Devices/TestYpooM5Control.cpp \
        Devices/TestYpooTreadmill.cpp \
        Devices/TestYpooM5Distance.cpp \
        Devices/TestFtmsTreadmillControl.cpp \
        Devices/TestParagonXTelemetry.cpp \
        Devices/TestHorizonT20204.cpp \
        Devices/TestHorizonTreadmillHeartRate.cpp \
        Devices/TestTreadmillHeartRate.cpp \
        Devices/TestTreadmillCadence.cpp \
        Devices/TestTrxAppGateUsBellipticalParser.cpp \
        Devices/TestTrxAppGateUsTreadmillParser.cpp \
        Devices/TestTrxAppGateUsRowerParser.cpp \
        Devices/TestKeepBikeParser.cpp \
        Devices/TestFitshowRowerParser.cpp \
        Devices/TestSportsPlusBikeParser.cpp \
        Devices/TestSportsPlusRower.cpp \
        Devices/TestWahooKickrRunParser.cpp \
        Devices/TestLifeFitness95TParser.cpp \
        Devices/TestLifeFitnessWorkout.cpp \
        Devices/TestRenphoBikeKnobGears.cpp \
        Devices/TestNordictrackEllipticalS700Parser.cpp \
        Devices/TestXcxBikeParser.cpp \
        Devices/TestUltrasportBikeParser.cpp \
        Devices/TestFtmsBikeParser.cpp \
        Devices/TestRowerTargetResistance.cpp \
        Devices/TestBkoolStandaloneResistance.cpp \
        Devices/TestPafersRowerRouting.cpp \
        Devices/TestHeartRateSensorOffer.cpp \
        Devices/TestChosenSensorSearch.cpp \
        Devices/TestDirconSerialNumber.cpp \
        Devices/TestIConsoleTypeHint.cpp \
        Devices/TestUnknownFtmsHint.cpp \
        Devices/TestFtmsBikeDataHint.cpp \
        Devices/TestFreebeatBoomBikeParser.cpp \
        Devices/TestKettlerClassicProtocol.cpp \
        Devices/TestFitPlusBikeResistance.cpp \
        Devices/TestTargetPowerOverride.cpp \
        Devices/TestExternalPowerErg.cpp \
        Devices/TestTargetPowerRelease.cpp \
        Devices/TestHeartZoneCounters.cpp \
        Devices/TestComputrainerInclination.cpp \
        Devices/TestProformWifiResistance.cpp \
        Devices/TestPausePower.cpp \
        Devices/TestConnectionLost.cpp \
        Devices/TestLogReplay.cpp \
        Devices/TestOctaneElliptical.cpp \
        Devices/TestFirstCrankPacket.cpp \
        Devices/TestWattKgAfterStop.cpp \
        Devices/TestRowerWorkoutCounters.cpp \
        Devices/TestTargetZoneStart.cpp \
        Devices/TestTargetZoneStep.cpp \
        Devices/TestConcept2SkiErgDistance.cpp \
        VirtualRowerCadenceTest.cpp \
        main.cpp

# Avoid the "File too big" error building in Windows. This has happened when a template class is used with Google Test / typed tests
# to produce a large number of classes.
win32:QMAKE_CXXFLAGS += -Wa,-mbig-obj

win32:CONFIG(release, debug|release): LIBS += -L$$OUT_PWD/../src/release/ -lqdomyos-zwift
else:win32:CONFIG(debug, debug|release): LIBS += -L$$OUT_PWD/../src/debug/ -lqdomyos-zwift
else:unix: LIBS += -L$$OUT_PWD/../src/ -lqdomyos-zwift

INCLUDEPATH += $$PWD/../src $$PWD/../src/devices $$PWD/../src/fit-sdk
DEPENDPATH += $$PWD/../src $$PWD/../src/devices

win32-g++:CONFIG(release, debug|release): PRE_TARGETDEPS += $$OUT_PWD/../src/release/libqdomyos-zwift.a
else:win32-g++:CONFIG(debug, debug|release): PRE_TARGETDEPS += $$OUT_PWD/../src/debug/libqdomyos-zwift.a
else:win32:!win32-g++:CONFIG(release, debug|release): PRE_TARGETDEPS += $$OUT_PWD/../src/release/qdomyos-zwift.lib
else:win32:!win32-g++:CONFIG(debug, debug|release): PRE_TARGETDEPS += $$OUT_PWD/../src/debug/qdomyos-zwift.lib
else:unix: PRE_TARGETDEPS += $$OUT_PWD/../src/libqdomyos-zwift.a

HEADERS += \
    Devices/TrixterXDreamBike/ActivationMonitorTests.h \
    Devices/TrixterXDreamBike/TrixterXDreamPacketInterpreterTests.h \
    Devices/TrixterXDreamBike/trixterxdreambikestub.h \
    Devices/TrixterXDreamBike/trixterxdreambiketestsuite.h \
    Devices/bluetoothdevicetestdata.h \
    Devices/bluetoothdevicetestdatabuilder.h \
    Devices/bluetoothdevicetestsuite.h \
    Devices/bluetoothsignalreceiver.h \
    Devices/devicediscoveryinfo.h \
    Devices/dirconloopbacktestsuite.h \
    Devices/deviceindex.h \
    Devices/devicenamepatterngroup.h \
    Devices/devicetestdataindex.h \
    Devices/TestSchwinn411510EParser.h \
    Devices/TestKettlerUSBProtocol.h \
    Devices/TestApexBikeParser.h \
    Devices/TestEchelonUnlock.h \
    Devices/TestNautilusTreadmillParser.h \
    Devices/TestBowflexT216TreadmillParser.h \
    Devices/TestChronoBikeParser.h \
    Devices/TestFtmsBikeResistance.h \
    Devices/TestTrxAppGateUsBellipticalParser.h \
    Devices/TestTrxAppGateUsTreadmillParser.h \
    Devices/TestKeepBikeParser.h \
    Devices/TestFitshowRowerParser.h \
    Devices/TestSportsPlusBikeParser.h \
    Devices/TestWahooKickrRunParser.h \
    Devices/TestLifeFitness95TParser.h \
    Devices/TestLifeFitnessWorkout.h \
    Devices/TestRenphoBikeKnobGears.h \
    Devices/TestNordictrackEllipticalS700Parser.h \
    Devices/TestXcxBikeParser.h \
    Devices/TestUltrasportBikeParser.h \
    Devices/TestFtmsBikeParser.h \
    Devices/TestOctaneTreadmillZR8.h \
    Devices/TestSunnyfitStepper.h \
    Erg/ergtabletestsuite.h \
    GarminConnect/garminconnecttestsuite.h \
    TrainingProgram/trainprogramtestsuite.h \
    ToolTests/qfittestsuite.h \
    ToolTests/testsettingstestsuite.h \
    ToolTests/testtrainingloadtestsuite.h \
    ToolTests/zwiftworkouttestsuite.h \
    Tools/devicetypeid.h \
    Tools/testsettings.h \
    Tools/typeidgenerator.h