#ifndef HOMEFORM_H
#define HOMEFORM_H
#include <QPointer>

#include "PathController.h"
#include "bluetooth.h"
#include "fit_profile.hpp"
#include "fitdatabaseprocessor.h"
#include "gpx.h"
#include "OAuth2.h"
#include "peloton.h"
#include "garminconnect.h"
#include "qmdnsengine/browser.h"
#include "qmdnsengine/cache.h"
#include "qmdnsengine/resolver.h"
#include "screencapture.h"
#include "sessionline.h"
#include "smtpclient/src/SmtpMime"
#include "trainprogram.h"
#include "workoutgoal.h"
#include "workoutmodel.h"
#include "workoutsnapshot.h"
#include "fitbackupwriter.h"
#include <QChart>
#include <QColor>
#include <QGraphicsScene>
#include <QMediaPlayer>
#include <QNetworkReply>
#include <QOAuth2AuthorizationCodeFlow>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QSet>
#include <QSizeF>
#include <QPointer>
#include <QTextToSpeech>
#include <QThread>
#include <QTimer>

#ifdef Q_OS_IOS
#include "ios/lockscreen.h"
#endif
#ifdef Q_OS_ANDROID
#include <QAndroidJniEnvironment>
#include <QtAndroid>
#endif

#if __has_include("secret.h")
#include "secret.h"
#else
#define STRAVA_SECRET_KEY test
#if defined(WIN32)
#pragma message("DEFINE STRAVA_SECRET_KEY!!!")
#else
#warning "DEFINE STRAVA_SECRET_KEY!!!"
#endif
#endif

class DataObject : public QObject {

    Q_OBJECT

    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(QString icon READ icon NOTIFY iconChanged)
    Q_PROPERTY(int gridId READ gridId NOTIFY gridIdChanged WRITE setGridId)
    Q_PROPERTY(QString value READ value WRITE setValue NOTIFY valueChanged)
    Q_PROPERTY(QString secondLine READ secondLine WRITE setSecondLine NOTIFY secondLineChanged)
    Q_PROPERTY(int valueFontSize READ valueFontSize WRITE setValueFontSize NOTIFY valueFontSizeChanged)
    Q_PROPERTY(QString valueFontColor READ valueFontColor WRITE setValueFontColor NOTIFY valueFontColorChanged)
    Q_PROPERTY(int labelFontSize READ labelFontSize WRITE setLabelFontSize NOTIFY labelFontSizeChanged)
    Q_PROPERTY(bool writable READ writable NOTIFY writableChanged)
    Q_PROPERTY(bool visibleItem READ visibleItem NOTIFY visibleChanged)
    Q_PROPERTY(bool largeButton READ largeButton NOTIFY largeButtonChanged)
    Q_PROPERTY(QString largeButtonColor READ largeButtonColor NOTIFY largeButtonColorChanged)
    Q_PROPERTY(QString largeButtonLabel READ largeButtonLabel NOTIFY largeButtonLabelChanged)
    Q_PROPERTY(QString plusName READ plusName NOTIFY plusNameChanged)
    Q_PROPERTY(QString minusName READ minusName NOTIFY minusNameChanged)
    Q_PROPERTY(QString identificator READ identificator NOTIFY identificatorChanged)
    // AVG and MAX of the second line on their own, for the chart of the tile: averageLabel, average, maximumLabel,
    // maximum, zone. Empty for a tile without them
    Q_PROPERTY(QVariantMap averages READ averages NOTIFY secondLineChanged)
    // The metric of the chart on the tile for homeform::metricHistory(), empty: the tile has no chart
    Q_PROPERTY(QString chartMetric READ chartMetric NOTIFY chartChanged)
    // the chart over the whole tile, not a curve under the value
    Q_PROPERTY(bool chartFull READ chartFull NOTIFY chartChanged)
    Q_PROPERTY(int chartMinutes READ chartMinutes NOTIFY chartChanged)
    // The cells the tile takes on the home page of the modern look (tile_sizes): 1 or 2 each way, or half a row
    Q_PROPERTY(int cellColumns READ cellColumns NOTIFY cellsChanged)
    Q_PROPERTY(double cellRows READ cellRows NOTIFY cellsChanged)
    // The modern look shows AVG and MAX on the tile (tile_averages_hidden)
    Q_PROPERTY(bool averagesShown READ averagesShown NOTIFY averagesShownChanged)
    // The tile Gears of the modern look: the gear table and the teeth in use (wheelCircumference::gearsDrive), empty without
    // teeth, and what a tile of two cells across draws of them (tile_gears_drawing): "cassette" or "chain"
    Q_PROPERTY(QVariantMap drive READ drive NOTIFY driveChanged)
    Q_PROPERTY(QString drawing READ drawing NOTIFY drawingChanged)
    // The tile Resistance of the modern look: {now, limit, target}, the target only when the workout asks for another level; empty when the limit
    // of the machine is not known (homeform::resistanceLevel). Its drawing (tile_resistance_drawing): "steps", "arc" or "bar"
    Q_PROPERTY(QVariantMap level READ level NOTIFY levelChanged)

  public:
    DataObject(const QString &name, const QString &icon, const QString &value, bool writable, const QString &id,
               int valueFontSize, int labelFontSize, const QString &valueFontColor = QStringLiteral("white"),
               const QString &secondLine = QLatin1String(""), const int gridId = 0, const bool largeButton = false,
               const QString largeButtonLabel = QLatin1String(""),
               const QString largeButtonColor = QZSettings::default_tile_preset_resistance_1_color);
    void setName(const QString &value);
    void setIcon(const QString &value);
    void setValue(const QString &value);
    void setSecondLine(const QString &value);
    void setValueFontSize(int value);
    void setValueFontColor(const QString &value);
    void setLabelFontSize(int value);
    void setWritable(bool writable);
    void setVisible(bool visible);
    void setGridId(int id);
    void setLargeButtonColor(const QString &color);
    void setLargeButtonLabel(const QString &label);
    void setChart(const QString &metric, bool full, int minutes);
    void setCells(const QSizeF &cells);
    void setAveragesShown(bool shown);
    void setDrive(const QVariantMap &drive);
    void setDrawing(const QString &drawing);
    void setLevel(const QVariantMap &level);
    // The second line "AVG: ... MAX: ...", after the zone if there is one
    void setAverages(const QString &average, const QString &maximum, const QString &zone = QString());
    QString name() { return m_name; }
    QString icon() { return m_icon; }
    QString value() { return m_value; }
    QString secondLine() { return m_secondLine; }
    int gridId() { return m_gridId; }
    int valueFontSize() { return m_valueFontSize; }
    QString valueFontColor() { return m_valueFontColor; }
    int labelFontSize() { return m_labelFontSize; }
    bool writable() { return m_writable; }
    bool visibleItem() { return m_visible; }
    QString plusName() { return m_id + QStringLiteral("_plus"); }
    QString minusName() { return m_id + QStringLiteral("_minus"); }
    QString identificator() { return m_id; }
    bool largeButton() { return m_largeButton; }
    QString largeButtonLabel() { return m_largeButtonLabel; }
    QString largeButtonColor() { return m_largeButtonColor; }
    QVariantMap averages() { return m_averages; }
    QString chartMetric() { return m_chartMetric; }
    bool chartFull() { return m_chartFull; }
    int chartMinutes() { return m_chartMinutes; }
    int cellColumns() { return static_cast<int>(m_cells.width()); }
    double cellRows() { return m_cells.height(); }
    bool averagesShown() { return m_averagesShown; }
    QVariantMap drive() { return m_drive; }
    QString drawing() { return m_drawing; }
    QVariantMap level() { return m_level; }

    QString m_id;
    QString m_name;
    QString m_icon;
    QString m_value;
    QString m_secondLine = QLatin1String("");
    int m_valueFontSize;
    int m_gridId;
    QString m_valueFontColor = QStringLiteral("white");
    int m_labelFontSize;
    bool m_writable;
    bool m_visible = true;
    bool m_largeButton = false;
    QString m_largeButtonLabel = QLatin1String("");
    QString m_largeButtonColor = QZSettings::default_tile_preset_resistance_1_color;
    QVariantMap m_averages;
    QString m_chartMetric;
    bool m_chartFull = false;
    int m_chartMinutes = QZSettings::default_tile_chart_minutes;
    QSizeF m_cells = QSizeF(1, 1);
    bool m_averagesShown = true;
    QVariantMap m_drive;
    QString m_drawing;
    QVariantMap m_level;

  signals:
    void valueChanged(QString value);
    void secondLineChanged(QString value);
    void valueFontSizeChanged(int value);
    void valueFontColorChanged(QString value);
    void labelFontSizeChanged(int value);
    void gridIdChanged(int value);
    void nameChanged(QString value);
    void iconChanged(QString value);
    void writableChanged(bool value);
    void visibleChanged(bool value);
    void plusNameChanged(QString value);
    void minusNameChanged(QString value);
    void identificatorChanged(QString value);
    void largeButtonChanged(bool value);
    void largeButtonLabelChanged(QString value);
    void largeButtonColorChanged(QString value);
    void chartChanged();
    void cellsChanged();
    void averagesShownChanged();
    void driveChanged();
    void drawingChanged();
    void levelChanged();
};

class homeform : public QObject {

    Q_OBJECT
    Q_PROPERTY(bool labelHelp READ labelHelp NOTIFY changeLabelHelp)
    Q_PROPERTY(bool device READ getDevice NOTIFY changeOfdevice)
    Q_PROPERTY(bool lap READ getLap NOTIFY changeOflap)
    Q_PROPERTY(bool pelotonAskStart READ pelotonAskStart NOTIFY changePelotonAskStart WRITE setPelotonAskStart)
    Q_PROPERTY(QString pelotonProvider READ pelotonProvider NOTIFY changePelotonProvider WRITE setPelotonProvider)
    Q_PROPERTY(int topBarHeight READ topBarHeight NOTIFY topBarHeightChanged)
    Q_PROPERTY(QString info READ info NOTIFY infoChanged)
    // info is "<device> found": QML tells it by this, not by the translated text
    Q_PROPERTY(bool infoDeviceFound READ infoDeviceFound NOTIFY infoChanged)
    Q_PROPERTY(QString signal READ signal NOTIFY signalChanged)
    // The profile in use (profile_name), for the side menu and the profiles page. A Settings copy in QML reads the
    // store only when it is made, so it does not see the name that saveProfile, restoreSettings and loadSettings
    // write: they raise profileNameChanged
    Q_PROPERTY(QString profileName READ profileName NOTIFY profileNameChanged)
    Q_PROPERTY(QString startText READ startText NOTIFY startTextChanged)
    Q_PROPERTY(QString startIcon READ startIcon NOTIFY startIconChanged)
    Q_PROPERTY(QString startColor READ startColor NOTIFY startColorChanged)
    Q_PROPERTY(QString stopText READ stopText NOTIFY stopTextChanged)
    // the state of the workout, for the buttons of the modern look; neither of them: stopped or not started
    Q_PROPERTY(bool workoutRunning READ workoutRunning NOTIFY workoutStateChanged)
    Q_PROPERTY(bool workoutPaused READ workoutPaused NOTIFY workoutStateChanged)
    // the belt of a treadmill moves, whatever the workout does: Stop stays, as a driver may still stop it
    // (stopWhenIdle())
    Q_PROPERTY(bool beltMoving READ beltMoving NOTIFY workoutStateChanged)
    // false until the first equipment connects, then true to the end, also when the connection is lost
    Q_PROPERTY(bool workoutButtonsReady READ workoutButtonsReady NOTIFY workoutStateChanged)
    Q_PROPERTY(QString stopIcon READ stopIcon NOTIFY stopIconChanged)
    Q_PROPERTY(QString stopColor READ stopColor NOTIFY stopColorChanged)
    Q_PROPERTY(QStringList metrics READ metrics)
    Q_PROPERTY(QStringList translatedLanguages READ translatedLanguages CONSTANT)
    Q_PROPERTY(QStringList bluetoothDevices READ bluetoothDevices NOTIFY bluetoothDevicesChanged)
    Q_PROPERTY(QStringList tile_order READ tile_order NOTIFY tile_orderChanged)
    Q_PROPERTY(bool generalPopupVisible READ generalPopupVisible NOTIFY generalPopupVisibleChanged WRITE
                   setGeneralPopupVisible)
    Q_PROPERTY(bool pelotonPopupVisible READ pelotonPopupVisible NOTIFY pelotonPopupVisibleChanged WRITE
                   setPelotonPopupVisible)
    Q_PROPERTY(bool licensePopupVisible READ licensePopupVisible NOTIFY licensePopupVisibleChanged WRITE
                   setLicensePopupVisible)
    Q_PROPERTY(bool mapsVisible READ mapsVisible NOTIFY mapsVisibleChanged WRITE setMapsVisible)
    Q_PROPERTY(bool videoIconVisible READ videoIconVisible NOTIFY videoIconVisibleChanged WRITE setVideoIconVisible)
    Q_PROPERTY(bool videoVisible READ videoVisible NOTIFY videoVisibleChanged WRITE setVideoVisible)
    // the Android floating window is open; always false on the other platforms
    Q_PROPERTY(bool floatingWindowOpen READ floatingWindowOpen NOTIFY floatingWindowOpenChanged)
    Q_PROPERTY(bool chartIconVisible READ chartIconVisible NOTIFY chartIconVisibleChanged WRITE setChartIconVisible)
    Q_PROPERTY(
        bool chartFooterVisible READ chartFooterVisible NOTIFY chartFooterVisibleChanged WRITE setChartFooterVisible)
    Q_PROPERTY(bool chartTreadmillMode READ chartTreadmillMode NOTIFY chartTreadmillModeChanged WRITE
                   setChartTreadmillMode)
    Q_PROPERTY(QUrl videoPath READ videoPath NOTIFY videoPathChanged)
    Q_PROPERTY(int videoPosition READ videoPosition NOTIFY videoPositionChanged WRITE setVideoPosition)
    Q_PROPERTY(double videoRate READ videoRate NOTIFY videoRateChanged WRITE setVideoRate)
    Q_PROPERTY(double currentSpeed READ currentSpeed NOTIFY currentSpeedChanged)
    Q_PROPERTY(int pelotonLogin READ pelotonLogin NOTIFY pelotonLoginChanged)
    Q_PROPERTY(int pzpLogin READ pzpLogin NOTIFY pzpLoginChanged)
    Q_PROPERTY(int zwiftLogin READ zwiftLogin NOTIFY zwiftLoginChanged)
    Q_PROPERTY(QString workoutStartDate READ workoutStartDate)
    Q_PROPERTY(QString workoutName READ workoutName)
    Q_PROPERTY(QString instructorName READ instructorName)
    Q_PROPERTY(int workout_sample_points READ workout_sample_points)
    Q_PROPERTY(QList<double> workout_watt_points READ workout_watt_points)
    Q_PROPERTY(QList<double> workout_heart_points READ workout_heart_points)
    Q_PROPERTY(QList<double> workout_cadence_points READ workout_cadence_points)
    Q_PROPERTY(QList<double> workout_peloton_resistance_points READ workout_peloton_resistance_points)
    Q_PROPERTY(QList<double> workout_resistance_points READ workout_resistance_points)
    Q_PROPERTY(double wattMaxChart READ wattMaxChart)
    Q_PROPERTY(bool autoResistance READ autoResistance NOTIFY autoResistanceChanged WRITE setAutoResistance)
    Q_PROPERTY(bool stopRequested READ stopRequested NOTIFY stopRequestedChanged WRITE setStopRequestedChanged)
    Q_PROPERTY(bool startRequested READ startRequested NOTIFY startRequestedChanged WRITE setStartRequestedChanged)
    // a workout import (file or folder) is copying or adding to the history
    Q_PROPERTY(bool fitImportRunning READ fitImportRunning NOTIFY fitImportRunningChanged)
    // a workout import is at file fitImportDone of fitImportTotal: copying the files out of the
    // picked folder (Android) or, with fitImportAdding, adding them to the history (also the
    // new files of the fit folder at start); both 0 when no such pass runs
    Q_PROPERTY(int fitImportDone READ fitImportDone NOTIFY fitImportProgressChanged)
    Q_PROPERTY(int fitImportTotal READ fitImportTotal NOTIFY fitImportProgressChanged)
    Q_PROPERTY(bool fitImportAdding READ fitImportAdding NOTIFY fitImportProgressChanged)
    // Android: a saved grant on the QZ folder; the lists then restore files of a previous
    // install by themselves and hide their restore button
    Q_PROPERTY(bool qzFolderGrantSaved READ qzFolderGrantSaved NOTIFY qzFolderGrantSavedChanged)
    // Android 11+ with the QZ folder in Documents: only there files of a previous install stay
    // in the folder and cannot be read; elsewhere there is nothing to restore
    Q_PROPERTY(bool qzFolderRestorable READ qzFolderRestorable NOTIFY qzFolderGrantSavedChanged)
    // a restore of the QZ folder is copying file folderRestoreDone of folderRestoreTotal; both 0
    // when no restore runs or it found nothing to copy
    Q_PROPERTY(int folderRestoreDone READ folderRestoreDone NOTIFY folderRestoreProgressChanged)
    Q_PROPERTY(int folderRestoreTotal READ folderRestoreTotal NOTIFY folderRestoreProgressChanged)
    Q_PROPERTY(bool stravaUploadRequested READ stravaUploadRequested NOTIFY stravaUploadRequestedChanged WRITE setStravaUploadRequested)
    Q_PROPERTY(bool garminMfaRequested READ garminMfaRequested NOTIFY garminMfaRequestedChanged WRITE setGarminMfaRequested)
    Q_PROPERTY(bool garminWorkoutPromptRequested READ garminWorkoutPromptRequested NOTIFY garminWorkoutPromptRequestedChanged WRITE setGarminWorkoutPromptRequested)
    Q_PROPERTY(QString garminWorkoutPromptName READ garminWorkoutPromptName NOTIFY garminWorkoutPromptNameChanged)
    Q_PROPERTY(QString garminWorkoutPromptDate READ garminWorkoutPromptDate NOTIFY garminWorkoutPromptDateChanged)
    Q_PROPERTY(bool garminFtpPromptRequested READ garminFtpPromptRequested NOTIFY garminFtpPromptRequestedChanged WRITE setGarminFtpPromptRequested)
    Q_PROPERTY(QString garminFtpPromptMessage READ garminFtpPromptMessage NOTIFY garminFtpPromptMessageChanged)
    Q_PROPERTY(bool clipboardWorkoutPromptRequested READ clipboardWorkoutPromptRequested NOTIFY clipboardWorkoutPromptRequestedChanged WRITE setClipboardWorkoutPromptRequested)
    Q_PROPERTY(QString clipboardWorkoutPromptName READ clipboardWorkoutPromptName NOTIFY clipboardWorkoutPromptNameChanged)
    Q_PROPERTY(bool clipboardWorkoutDeletePromptRequested READ clipboardWorkoutDeletePromptRequested NOTIFY clipboardWorkoutDeletePromptRequestedChanged WRITE setClipboardWorkoutDeletePromptRequested)
    Q_PROPERTY(bool echelonBridgeSwitchPromptRequested READ echelonBridgeSwitchPromptRequested NOTIFY echelonBridgeSwitchPromptRequestedChanged WRITE setEchelonBridgeSwitchPromptRequested)
    Q_PROPERTY(bool echelonEnablePromptRequested READ echelonEnablePromptRequested NOTIFY echelonEnablePromptRequestedChanged WRITE setEchelonEnablePromptRequested)
    Q_PROPERTY(bool androidNotificationPromptRequested READ androidNotificationPromptRequested NOTIFY androidNotificationPromptRequestedChanged)
    Q_PROPERTY(bool modernOfferRequested READ modernOfferRequested NOTIFY modernOfferRequestedChanged)
    Q_PROPERTY(bool unfinishedWorkoutRequested READ unfinishedWorkoutRequested NOTIFY unfinishedWorkoutRequestedChanged)
    Q_PROPERTY(QString unfinishedWorkoutText READ unfinishedWorkoutText NOTIFY unfinishedWorkoutRequestedChanged)
    // heart rate sensors nearby to offer, the strongest first: {name, address, rssi}
    Q_PROPERTY(QVariantList heartRateSensorSuggestions READ heartRateSensorSuggestions NOTIFY
                   heartRateSensorSuggestionsChanged)
    Q_PROPERTY(bool heartRateSensorOfferOnTap READ heartRateSensorOfferOnTap NOTIFY heartRateSensorSuggestionsChanged)
    // the chosen sensor was not found or is silent and the machine sends a heart rate: {text, spoken} for the same
    // bar, else empty. text has the heart rate of now, spoken the one of the moment the bar appeared
    Q_PROPERTY(QVariantMap machineHeartRateOffer READ machineHeartRateOffer NOTIFY machineHeartRateOfferChanged)
    // an iConsole console QZ connected as a treadmill says it is a bike or an elliptical, or a Matrix console sends
    // only bike data: {hint: trxappgateusbtreadmill::ConsoleTypeHint or horizontreadmill::BikeDataConsoleTypeHint,
    // name, ftms: Toorx FTMS Bike is worth a try (iConsole only)}; empty: no hint. The hints of FtmsHint too
    Q_PROPERTY(QVariantMap consoleTypeHint READ consoleTypeHint NOTIFY consoleTypeHintChanged)
    // The rows of the "Current setup" page, see CurrentSetup::rows(); kept up to date while the page is shown
    Q_PROPERTY(QVariantList currentSetup READ currentSetup NOTIFY currentSetupChanged)
    // For Qt.locale() of the dates written in words, see dateLocaleNameFor()
    Q_PROPERTY(QString dateLocaleName READ dateLocaleName NOTIFY appLanguageChanged)
    Q_PROPERTY(bool targetPowerReleaseVisible READ targetPowerReleaseVisible NOTIFY targetPowerReleaseVisibleChanged)

    // workout preview
    Q_PROPERTY(int preview_workout_points READ preview_workout_points NOTIFY previewWorkoutPointsChanged)
    Q_PROPERTY(QList<double> preview_workout_watt READ preview_workout_watt)
    Q_PROPERTY(QList<double> preview_workout_speed READ preview_workout_speed)
    Q_PROPERTY(QList<double> preview_workout_inclination READ preview_workout_inclination)
    Q_PROPERTY(QList<double> preview_workout_resistance READ preview_workout_resistance)
    Q_PROPERTY(QList<double> preview_workout_cadence READ preview_workout_cadence)
    Q_PROPERTY(QString previewWorkoutDescription READ previewWorkoutDescription NOTIFY previewWorkoutDescriptionChanged)
    Q_PROPERTY(QString previewWorkoutTags READ previewWorkoutTags NOTIFY previewWorkoutTagsChanged)
    Q_PROPERTY(bool miles_unit READ miles_unit)
    Q_PROPERTY(bool iPadMultiWindowMode READ iPadMultiWindowMode)

    Q_PROPERTY(bool currentCoordinateValid READ currentCoordinateValid)
    Q_PROPERTY(bool mapPositionValid READ mapPositionValid)
    Q_PROPERTY(bool trainProgramLoadedWithVideo READ trainProgramLoadedWithVideo)

    Q_PROPERTY(QString getStravaAuthUrl READ getStravaAuthUrl NOTIFY stravaAuthUrlChanged)
    Q_PROPERTY(bool stravaWebVisible READ stravaWebVisible NOTIFY stravaWebVisibleChanged)

    QString getPelotonAuthUrl() { if(!pelotonHandler) return ""; return pelotonHandler->pelotonAuthUrl; }
    bool pelotonWebVisible() { if(!pelotonHandler) return false; return pelotonHandler->pelotonAuthWebVisible; }
    Q_PROPERTY(QString getPelotonAuthUrl READ getPelotonAuthUrl NOTIFY pelotonAuthUrlChanged)
    Q_PROPERTY(bool pelotonWebVisible READ pelotonWebVisible NOTIFY pelotonWebVisibleChanged)

    QString getIntervalsICUAuthUrl() { return intervalsicuAuthUrl; }
    bool intervalsicuWebVisible() { return intervalsicuAuthWebVisible; }
    Q_PROPERTY(QString getIntervalsICUAuthUrl READ getIntervalsICUAuthUrl NOTIFY intervalsicuAuthUrlChanged)
    Q_PROPERTY(bool intervalsicuWebVisible READ intervalsicuWebVisible NOTIFY intervalsicuWebVisibleChanged)

  public:
    static homeform *singleton() { return m_singleton; }
    // the end of main() on a PC
    void finishMailOnQuit();
    bluetooth *bluetoothManager = nullptr;
    QQmlApplicationEngine *getEngine() { return engine; }

    QByteArray currentPelotonImage();
    // Status line of the search for the equipment on the home page, with the last device found;
    // empty once it is connected
    Q_INVOKABLE QString bluetoothSearchStatus();
    // The search has given up and waits for a tap on the Bluetooth icon; false once connected
    Q_INVOKABLE bool bluetoothSearchStopped();
    // Android: Bluetooth is off or Nearby devices was denied at the start, the status line says so;
    // false once connected
    Q_INVOKABLE bool bluetoothSearchOff();
    // says a toast to the screen reader (TalkBack, VoiceOver), when one is on
    Q_INVOKABLE void announceForAccessibility(const QString &text);
    // TalkBack's or VoiceOver's focus to an item of the page, when it is on (Android and iOS). Not the keyboard focus
    Q_INVOKABLE void accessibilityFocus(QObject *item);
    // The children of this item have another order: VoiceOver reads them anew. iOS only, nothing elsewhere
    Q_INVOKABLE void accessibilityOrderChanged(QObject *item);
    // For an item drawn over its sibling (z): VoiceOver takes it for the upper one too, and reads it first. iOS only,
    // nothing elsewhere
    Q_INVOKABLE void accessibilityStackBefore(QObject *item, QObject *sibling);
    // Rows of this ListView were moved: VoiceOver goes over them in the order of the model. iOS only, nothing elsewhere
    Q_INVOKABLE void accessibilityRowsMoved(QObject *listView);
    // Tap on the Bluetooth icon: search right away, or when Android allows it again (with a toast saying when)
    Q_INVOKABLE void bluetoothSearchNow();
    // Seconds to the next automatic search, the countdown of the status line; 0 while a search runs
    // or is about to start, -1 with none running or due (stopped, Bluetooth off, Nearby devices denied,
    // a scan that failed) and once connected
    Q_INVOKABLE int bluetoothNextSearchSeconds();
    // Gym mode window opened or closed: see bluetooth::setGymModeWindowOpen()
    Q_INVOKABLE void setGymModeWindowOpen(bool open) {
        if (bluetoothManager)
            bluetoothManager->setGymModeWindowOpen(open);
    }
    // An opened list of devices: a search that may run during a workout too
    Q_INVOKABLE void searchForDeviceList() {
        if (bluetoothManager)
            bluetoothManager->searchForDeviceList();
    }
    // The kind of fitness machine QZ recognizes from a Bluetooth name of the list of devices (without the signal):
    // "bike", "treadmill", "elliptical", "rower", "stairclimber", "jumprope", or "" for any other device (see
    // bluetooth::recognizedMachine())
    Q_INVOKABLE QString recognizedMachine(const QString &deviceName) const {
        switch (bluetoothManager ? bluetoothManager->recognizedMachine(deviceName) : UNKNOWN) {
        case BIKE:
            return QStringLiteral("bike");
        case TREADMILL:
            return QStringLiteral("treadmill");
        case ELLIPTICAL:
            return QStringLiteral("elliptical");
        case ROWING:
            return QStringLiteral("rower");
        case STAIRCLIMBER:
            return QStringLiteral("stairclimber");
        case JUMPROPE:
            return QStringLiteral("jumprope");
        default:
            return QString();
        }
    }
    // Heart rate sensor chosen in the settings (name) or a tap on the heart rate tile or the Bluetooth icon (no
    // name, the saved one): connect it without a restart; Disabled chosen drops it and turns to the Wear OS watch
    // (startWearHeart()), also without a restart. With none chosen and the machine connected, the tap
    // searches for one to offer, also with heart_rate_belt_suggest off, and offers again the sensors hidden with Not
    // now (the user asks for it); with no machine the icon searches for the machine only, and Not now stays.
    Q_INVOKABLE void reconnectHeartRateBelt(const QString &name = QString()) {
        if (name.isEmpty() && bluetoothManager && bluetoothManager->device())
            heartRateSensorsDismissed.clear();
        // another search or another choice: its own answer comes
        withdrawMachineHeartRateOffer(QStringLiteral("the sensor is searched again"));
        if (bluetoothManager)
            bluetoothManager->reconnectHeartRateBelt(name);
        startWearHeart(name);
    }
    // A tap on the cadence or step count tile: looks for the chosen cadence and power sensors (a footpod too)
    Q_INVOKABLE void searchChosenSensors() {
        if (bluetoothManager)
            bluetoothManager->searchChosenSensors();
    }
    // These two tiles are buttons only with such a sensor chosen
    Q_INVOKABLE bool cadenceOrPowerSensorChosen() const {
        return bluetoothManager && bluetoothManager->searchesChosenSensors();
    }
    // The first data of a cadence or power sensor: a toast and a sound, the user may be walking already
    void sensorConnected(const QString &text) {
        setToastRequested(text);
        emit sensorConnectedSoundRequested();
    }
    QVariantList heartRateSensorSuggestions() const { return m_heartRateSensorSuggestions; }
    // The bar shows a sensor found by the search a tap started: the user asked, so no "Don't ask again"
    bool heartRateSensorOfferOnTap() const { return m_heartRateSensorOfferOnTap; }
    // "Connect" on an offered sensor: chosen in the settings and connected without a restart.
    // address: of the sensor shown, so another one with the same name nearby is not connected instead
    Q_INVOKABLE void heartRateSensorSuggestionConnect(const QString &name, const QString &address);
    // "Not now" (dontAskAgain false): the sensors offered now are not offered again until QZ restarts;
    // "Don't ask again" (dontAskAgain true): heart_rate_belt_suggest off as well
    Q_INVOKABLE void heartRateSensorSuggestionDismiss(bool dontAskAgain);

    QVariantMap machineHeartRateOffer() const { return m_machineHeartRateOffer; }
    // The sensor chosen (sensorName) was not found or (found true) was connected and sends no heart rate: when the
    // machine sends one, shows the bar that offers it and returns true; otherwise false, and the caller says so
    bool offerMachineHeartRate(const QString &sensorName, bool found = false);
    // "Use the machine": Disabled chosen instead of the sensor, without a restart
    Q_INVOKABLE void machineHeartRateUse();
    // "Not now": the next search that finds no sensor, or a silent one, offers it again
    Q_INVOKABLE void machineHeartRateDismiss();

    QVariantList currentSetup() const { return m_currentSetup; }
    // The "Current setup" page is shown or left: update() reads the live state only for it
    Q_INVOKABLE void setCurrentSetupShown(bool shown) {
        m_currentSetupShown = shown;
        updateCurrentSetup();
    }
    // Removes one of the previous devices (the id of its row) from the page; it comes back when it connects again
    Q_INVOKABLE void removePreviousDevice(const QString &id);

    QVariantMap consoleTypeHint() const { return m_consoleTypeHint; }
    // See LastMachine::kind()
    Q_INVOKABLE QString lastMachine() const;
    // The hint closes on any answer: a button that opens the settings, "Not now" (dontAskAgain false: shown again
    // when QZ connects the console again from scratch, as at the next start) or "Don't ask again" (dontAskAgain true: never again for this console)
    Q_INVOKABLE void consoleTypeHintDismiss(bool dontAskAgain);
    // Next to trxappgateusbtreadmill::ConsoleTypeHint (1, 2) and horizontreadmill::BikeDataConsoleTypeHint (3)
    enum FtmsHint {
        UnknownFtmsHint = 4,  // nothing connected, an FTMS machine nearby QZ doesn't know
        NoDataFtmsHint = 5,   // advertises FTMS, connected by a driver of another protocol, but no data comes
        MachineWorksHint = 6, // the type chosen on one of the two above works: send the log
    };
    // A type tapped on the hints 4 and 5: remembers the machine for the hint 6. The page opens the setting
    Q_INVOKABLE void ftmsHintChoose();
    // The email of the hint 6 to the developer, with the debug log. Nothing is sent without the user
    Q_INVOKABLE bool composeMachineWorksEmail();
    // Whether the home page is on top, from ConsoleTypeHint.qml. Back on it, a hint 4 or 5 answered meanwhile in
    // the wizard or in the settings closes
    Q_INVOKABLE void ftmsHintHomeShown(bool shown);
    // The hint 5: seconds on the home page without speed, power and cadence, none of them seen since the machine
    // connected
    static constexpr int ftmsNoDataSeconds = 60;
    // firstSetup: log_debug_first_setup, the first-setup period of a new install (startFirstSetupLog())
    static bool consoleTypeHintShown(bool firstSetup, const QString &dismissed, const QString &deviceName);
    // A Peloton class takes the place of the training program without a question: the setting is on, the class has just
    // started, and the program is not the one of an unfinished workout that goes on
    static bool pelotonStartsByItself(bool autoStart, qint64 classStart, qint64 now, bool resumedProgram);
    // console_type_hint_dismissed: the names separated by ","
    static bool consoleTypeHintDismissed(const QString &dismissed, const QString &deviceName);
    static QString consoleTypeHintDismissedWith(const QString &dismissed, const QString &deviceName);

    // The text of a resistance preset tile. The default label ("Res. 10", the same in qzsettings.cpp and
    // settings.qml) is English: while the user keeps it, the tile shows the resistance it sets in the language
    // of the app. Any other label is shown as it is.
    static QString resistancePresetTileLabel(const QString &label, const QString &defaultLabel, double resistance);

    // The target speed for the session record: always km/h, as the speed of the record and of a training program.
    // The T.Speed tile shows the same target rounded and, with miles, in mph. 0 for a device without a target speed
    static double targetSpeedKmh(bluetoothdevice *device);

    // The Next Rows tile: the next step of the training program as a large value with a small line under it, and as
    // one line for the floating window, which has no second line
    struct NextStepTile {
        QString value;
        QString secondLine;
        QString text;
    };
    static NextStepTile nextStepTile(const trainrow &next, const trainrow &following, double ftp, bool miles);

    Q_INVOKABLE void save_screenshot() {

        QString path = getWritableAppDir();

        QString filenameScreenshot =
            path + QDateTime::currentDateTime().toString().replace(QStringLiteral(":"), QStringLiteral("_")) +
            QStringLiteral(".jpg");
        QObject *rootObject = engine->rootObjects().constFirst();
        QObject *stack = rootObject;
        screenCapture s(reinterpret_cast<QQuickView *>(stack));
        s.capture(filenameScreenshot);
        chartImagesFilenames.append(filenameScreenshot);
    }

    Q_INVOKABLE void save_screenshot_chart(QQuickItem *item, QString filename) {
        if (!stopped) {
            return;
        }

        QString path = getWritableAppDir();

        QString filenameScreenshot =
            path + QDateTime::currentDateTime().toString().replace(QStringLiteral(":"), QStringLiteral("_")) +
            QStringLiteral("_") + filename.replace(QStringLiteral(":"), QStringLiteral("_")) + QStringLiteral(".jpg");
        QSharedPointer<const QQuickItemGrabResult> grabResult = item->grabToImage();

        connect(grabResult.data(), &QQuickItemGrabResult::ready, [=]() { // NOTE: clazy-connect-3arg-lambda
            grabResult->saveToFile(filenameScreenshot);
            // chartImages.append(grabResult->image());
            chartImagesFilenames.append(filenameScreenshot);
        });
    }

    Q_INVOKABLE void update_chart_power(QQuickItem *item) {
        if (QGraphicsScene *scene = item->findChild<QGraphicsScene *>()) {
            auto items_list = scene->items();
            for (QGraphicsItem *it : qAsConst(items_list)) {
                if (QtCharts::QChart *chart = dynamic_cast<QtCharts::QChart *>(it)) {
                    // Customize chart background
                    QLinearGradient backgroundGradient;
                    double maxWatt = wattMaxChart();
                    QSettings settings;
                    double ftpSetting = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble();
                    /*backgroundGradient.setStart(QPointF(0, 0));
                    backgroundGradient.setFinalStop(QPointF(0, 1));
                    backgroundGradient.setColorAt((maxWatt - (ftpSetting * 0.55)) / maxWatt, QColor("white"));
                    backgroundGradient.setColorAt((maxWatt - (ftpSetting * 0.75)) / maxWatt, QColor("limegreen"));
                    backgroundGradient.setColorAt((maxWatt - (ftpSetting * 0.90)) / maxWatt, QColor("gold"));
                    backgroundGradient.setColorAt((maxWatt - (ftpSetting * 1.05)) / maxWatt, QColor("orange"));
                    backgroundGradient.setColorAt((maxWatt - (ftpSetting * 1.20)) / maxWatt, QColor("darkorange"));
                    backgroundGradient.setColorAt((maxWatt - (ftpSetting * 1.5)) / maxWatt, QColor("orangered"));
                    backgroundGradient.setColorAt(0.0, QColor("red"));*/

                    // backgroundGradient.setCoordinateMode(QGradient::ObjectBoundingMode);
                    // chart->setBackgroundBrush(backgroundGradient);
                    // Customize plot area background
                    QLinearGradient plotAreaGradient;
                    plotAreaGradient.setStart(QPointF(0, 0));
                    plotAreaGradient.setFinalStop(QPointF(0, 1));
                    plotAreaGradient.setColorAt((maxWatt - (ftpSetting * 0.55)) / maxWatt, QColor("white"));
                    plotAreaGradient.setColorAt((maxWatt - (ftpSetting * 0.75)) / maxWatt, QColor("limegreen"));
                    plotAreaGradient.setColorAt((maxWatt - (ftpSetting * 0.90)) / maxWatt, QColor("gold"));
                    plotAreaGradient.setColorAt((maxWatt - (ftpSetting * 1.05)) / maxWatt, QColor("orange"));
                    plotAreaGradient.setColorAt((maxWatt - (ftpSetting * 1.20)) / maxWatt, QColor("darkorange"));
                    plotAreaGradient.setColorAt((maxWatt - (ftpSetting * 1.5)) / maxWatt, QColor("orangered"));
                    plotAreaGradient.setColorAt(0.0, QColor("red"));
                    plotAreaGradient.setCoordinateMode(QGradient::ObjectBoundingMode);
                    chart->setPlotAreaBackgroundBrush(plotAreaGradient);
                    chart->setPlotAreaBackgroundVisible(true);
                }
            }
        }
    }
    Q_INVOKABLE void update_chart_heart(QQuickItem *item) {
        if (QGraphicsScene *scene = item->findChild<QGraphicsScene *>()) {
            auto items_list = scene->items();
            for (QGraphicsItem *it : qAsConst(items_list)) {
                if (QtCharts::QChart *chart = dynamic_cast<QtCharts::QChart *>(it)) {
                    // Customize chart background
                    QLinearGradient backgroundGradient;
                    QSettings settings;
                    double maxHeartRate = heartRateMax();
                    /*backgroundGradient.setStart(QPointF(0, 0));
                    backgroundGradient.setFinalStop(QPointF(0, 1));
                    backgroundGradient.setColorAt((220 - (maxHeartRate *
                    settings.value(QZSettings::heart_rate_zone1, QZSettings::default_heart_rate_zone1).toDouble() /
                    100)) / 220, QColor("lightsteelblue")); backgroundGradient.setColorAt((220 - (maxHeartRate *
                    settings.value(QZSettings::heart_rate_zone2, QZSettings::default_heart_rate_zone2).toDouble() /
                    100)) / 220, QColor("green")); backgroundGradient.setColorAt((220 - (maxHeartRate *
                    settings.value(QZSettings::heart_rate_zone3, QZSettings::default_heart_rate_zone3).toDouble() /
                    100)) / 220, QColor("yellow")); backgroundGradient.setColorAt((220 - (maxHeartRate *
                    settings.value(QZSettings::heart_rate_zone4, QZSettings::default_heart_rate_zone4).toDouble() /
                    100)) / 220, QColor("orange")); backgroundGradient.setColorAt(0.0, QColor("red")); */

                    // backgroundGradient.setCoordinateMode(QGradient::ObjectBoundingMode);
                    // chart->setBackgroundBrush(backgroundGradient);
                    // Customize plot area background
                    QLinearGradient plotAreaGradient;
                    plotAreaGradient.setStart(QPointF(0, 0));
                    plotAreaGradient.setFinalStop(QPointF(0, 1));
                    const double heartChartBottom = maxHeartRate * 0.5;
                    const double heartChartTop = maxHeartRate;
                    const double heartChartRange = heartChartTop - heartChartBottom;
                    auto heartGradientStop = [&](double zonePercent) {
                        double stop = (heartChartTop - ((maxHeartRate * zonePercent) / 100.0)) / heartChartRange;
                        if (stop < 0.0)
                            return 0.0;
                        if (stop > 1.0)
                            return 1.0;
                        return stop;
                    };
                    plotAreaGradient.setColorAt(
                        heartGradientStop(
                            settings.value(QZSettings::heart_rate_zone1, QZSettings::default_heart_rate_zone1)
                                .toDouble()),
                        QColor(QStringLiteral("lightsteelblue")));
                    plotAreaGradient.setColorAt(
                        heartGradientStop(
                            settings.value(QZSettings::heart_rate_zone2, QZSettings::default_heart_rate_zone2)
                                .toDouble()),
                        QColor(QStringLiteral("green")));
                    plotAreaGradient.setColorAt(
                        heartGradientStop(
                            settings.value(QZSettings::heart_rate_zone3, QZSettings::default_heart_rate_zone3)
                                .toDouble()),
                        QColor(QStringLiteral("yellow")));
                    plotAreaGradient.setColorAt(
                        heartGradientStop(
                            settings.value(QZSettings::heart_rate_zone4, QZSettings::default_heart_rate_zone4)
                                .toDouble()),
                        QColor(QStringLiteral("orange")));
                    plotAreaGradient.setColorAt(0.0, QColor(QStringLiteral("red")));
                    plotAreaGradient.setCoordinateMode(QGradient::ObjectBoundingMode);
                    chart->setPlotAreaBackgroundBrush(plotAreaGradient);
                    chart->setPlotAreaBackgroundVisible(true);
                }
            }
        }
    }

    Q_INVOKABLE void update_axes(QtCharts::QAbstractAxis *axisX, QtCharts::QAbstractAxis *axisY) {
        if (axisX && axisY) {
            // Customize axis colors
            QPen axisPen(QRgb(0xd18952));
            axisPen.setWidth(2);
            axisX->setLinePen(axisPen);
            axisY->setLinePen(axisPen);
            // Customize grid lines and shades
            axisY->setShadesPen(Qt::NoPen);
            axisY->setShadesBrush(QBrush(QColor(0x99, 0xcc, 0xcc, 0x55)));
        }
    }

    // QZ has never connected a device: no last device, IP or port. Static for main.cpp, which decides the
    // first-setup log before homeform exists
    static bool neverConnected() {
        QSettings settings;
        
        bool android_antbike = settings.value(QZSettings::android_antbike, QZSettings::default_android_antbike).toBool();
        QString proformtdf4ip = settings.value(QZSettings::proformtdf4ip, QZSettings::default_proformtdf4ip).toString();
        QString proformtdf1ip = settings.value(QZSettings::proformtdf1ip, QZSettings::default_proformtdf1ip).toString();
        QString proformtreadmillip = settings.value(QZSettings::proformtreadmillip, QZSettings::default_proformtreadmillip).toString();
        QString freebeatSerialPort =
            settings.value(QZSettings::freebeat_serialport, QZSettings::default_freebeat_serialport).toString();
        QString daumSerialPort =
            settings.value(QZSettings::daum_serialport, QZSettings::default_daum_serialport).toString();
        QString computrainerSerialPort =
            settings.value(QZSettings::computrainer_serialport, QZSettings::default_computrainer_serialport).toString();
        QString volavaUsbSerialPort =
            settings.value(QZSettings::volava_usb_serialport, QZSettings::default_volava_usb_serialport).toString();
        QString kettlerUsbSerialPort =
            settings.value(QZSettings::kettler_usb_serialport, QZSettings::default_kettler_usb_serialport).toString();
        QString csafeRowerSerialPort = settings.value(QZSettings::csafe_rower, QZSettings::default_csafe_rower).toString();
        QString csafeEllipticalSerialPort =
            settings.value(QZSettings::csafe_elliptical_port, QZSettings::default_csafe_elliptical_port).toString();
        QString proform_rower_ip = settings.value(QZSettings::proform_rower_ip, QZSettings::default_proform_rower_ip).toString();

        QString nordictrack_2950_ip =
            settings.value(QZSettings::nordictrack_2950_ip, QZSettings::default_nordictrack_2950_ip).toString();
        QString tdf_10_ip = settings.value(QZSettings::tdf_10_ip, QZSettings::default_tdf_10_ip).toString();
        QString proform_elliptical_ip = settings.value(QZSettings::proform_elliptical_ip, QZSettings::default_proform_elliptical_ip).toString();
        bool fake_bike =
            settings.value(QZSettings::applewatch_fakedevice, QZSettings::default_applewatch_fakedevice).toBool();
        bool fakedevice_elliptical =
            settings.value(QZSettings::fakedevice_elliptical, QZSettings::default_fakedevice_elliptical).toBool();
        bool fakedevice_rower = settings.value(QZSettings::fakedevice_rower, QZSettings::default_fakedevice_rower).toBool();
        bool waterrower_usb = settings.value(QZSettings::waterrower_usb, QZSettings::default_waterrower_usb).toBool();
        bool fakedevice_treadmill =
            settings.value(QZSettings::fakedevice_treadmill, QZSettings::default_fakedevice_treadmill).toBool();
        bool antbike =
            settings.value(QZSettings::antbike, QZSettings::default_antbike).toBool();
        // bluetooth.cpp connects these with no Bluetooth name stored: the Peloton OCR bike in its constructor,
        // the Trixter X-Dream bike by its serial port (not connected on iOS), a DirCon
        // device by the name picked in filter_device (connectDirconDevice())
        bool peloton_bike_ocr =
            settings.value(QZSettings::peloton_bike_ocr, QZSettings::default_peloton_bike_ocr).toBool();
        bool trixter_xdream_bike = settings.value(QZSettings::trixter_xdream_bike_enabled,
                                                  QZSettings::default_trixter_xdream_bike_enabled)
                                       .toBool();
        bool dircon = settings.value(QZSettings::filter_device, QZSettings::default_filter_device)
                          .toString()
                          .contains(QStringLiteral("(DirCon)"), Qt::CaseInsensitive);

        return settings.value(QZSettings::bluetooth_lastdevice_name, QZSettings::default_bluetooth_lastdevice_name).toString().isEmpty() && 
                nordictrack_2950_ip.isEmpty() && tdf_10_ip.isEmpty() && !fake_bike && !fakedevice_elliptical &&
                !fakedevice_rower && !waterrower_usb && !fakedevice_treadmill && !antbike && !android_antbike && proform_elliptical_ip.isEmpty() &&
                proformtdf4ip.isEmpty() && proformtdf1ip.isEmpty() && proformtreadmillip.isEmpty() &&
                freebeatSerialPort.isEmpty() && daumSerialPort.isEmpty() && computrainerSerialPort.isEmpty() &&
                volavaUsbSerialPort.isEmpty() && kettlerUsbSerialPort.isEmpty() && csafeRowerSerialPort.isEmpty() && csafeEllipticalSerialPort.isEmpty() &&
                proform_rower_ip.isEmpty() && !peloton_bike_ocr && !trixter_xdream_bike && !dircon;
    }

    Q_INVOKABLE bool firstRun() { return neverConnected(); }

    QString profileName() const {
        return QSettings().value(QZSettings::profile_name, QZSettings::default_profile_name).toString();
    }
    // The name typed in the profile name field (Enter): written here so the menu follows it
    Q_INVOKABLE void setProfileName(const QString &name) {
        QSettings().setValue(QZSettings::profile_name, name);
        emit profileNameChanged();
    }

    // Static for main.cpp, which calls it before the QML is loaded, so the window opens in the look written here
    static void startModernForNewInstall();
    // Android: floating_width_v2/floating_height_v2 (dp) from the old floating_width/floating_height (pixels), once.
    // Static for main.cpp, which calls it before the QML is loaded: the Settings of settings.qml would write the
    // defaults of the new keys first
    static void migrateFloatingSize();
    // The home page asks once, at its start: raises modernOfferRequested while the question is pending and the look
    // is classic (the home page starts once, at the start of QZ, before any workout). fromMenu: the entry of the classic side menu, which asks every time
    Q_INVOKABLE void requestModernOffer(bool fromMenu = false);
    // The answer to "Try the new interface?", yes or no: the question is not asked again. The look itself
    // is switched by the QML (window.ui.setOption), as by the switch in the settings
    Q_INVOKABLE void answerModernOffer();

    // The debug log is on in this run only because of the first-setup log (log_debug off): set by main.cpp at
    // start from startFirstSetupLog(), the log itself is set up once per run
    static bool firstSetupLog;
    static bool startFirstSetupLog();
    Q_INVOKABLE bool firstSetupLogActive() const { return firstSetupLog; }

    // With Auto Resistance off the Resistance and Target R. tiles and the resistance presets send nothing to a
    // bike or a rower, nor do the speed and inclination tiles and their presets to a treadmill.
    // Home.qml asks the rider until Apply, then not again until Auto Resistance is toggled; the
    // keyboard, the web page and external remotes call Plus/Minus/LargeButton directly and are not affected.
    // Returns 0: send the press as usual, 1: applied here, 2: ask the rider first.
    Q_INVOKABLE int resistanceTilePressed(const QString &kind, const QString &name);
    // The rider chose "Apply": apply this press and the next ones until Auto Resistance is toggled, it stays off
    // (commands from apps are still ignored). kind is "plus", "minus" or "large".
    Q_INVOKABLE void applyResistanceTileWithAutoResistanceOff(const QString &kind, const QString &name);

    Q_INVOKABLE bool autoInclinationEnabled() {
        QSettings settings;
        bool virtual_bike =
            settings.value(QZSettings::virtual_device_force_bike, QZSettings::default_virtual_device_force_bike)
                .toBool();
        return bluetoothManager && bluetoothManager->device() &&
               bluetoothManager->device()->deviceType() == TREADMILL && !virtual_bike &&
               bluetoothManager->device()->VirtualDevice() &&
               ((virtualtreadmill *)bluetoothManager->device()->VirtualDevice())->autoInclinationEnabled();
    }

    Q_INVOKABLE bool confirmStopEnabled() {
        QSettings settings;
        return settings.value(QZSettings::confirm_stop_workout, QZSettings::default_confirm_stop_workout).toBool();
    }

    Q_INVOKABLE bool rpeFeelPopupEnabled() {
        QSettings settings;
        return settings.value(QZSettings::rpe_feel_popup_enabled, QZSettings::default_rpe_feel_popup_enabled).toBool();
    }

    // The home page asks once, at its start: raises unfinishedWorkoutRequested if the last workout was cut off
    // (a crash, Android closed QZ) and there is something to continue
    Q_INVOKABLE void requestUnfinishedWorkout();
    // resume: goes on with it, paused, now or as soon as the equipment connects; otherwise it goes to the history
    Q_INVOKABLE void answerUnfinishedWorkout(bool resume);
    // The question closed without an answer: asked again at the next start, unless the workout is too old by then or
    // another one was cut off meanwhile - it goes to the history
    Q_INVOKABLE void dismissUnfinishedWorkout();

    // Called from QML once the post-workout RPE/feel popup is dismissed (Save or Skip, rpe/feel -1 if skipped).
    // Stop() defers fit_save_clicked() until this is called when the popup is enabled.
    Q_INVOKABLE void finalizeFitSave(int rpe, int feel) {
        m_workoutRpe = rpe;
        m_workoutFeel = feel;
        fit_save_clicked();
    }

    Q_INVOKABLE bool locationServices() {
        return m_locationServices;
    }

    // Asks Android again: Bluetooth and Location may be switched on after the app started. Then the search
    // starts: on Android 11 and earlier a scan with Location off fails, and only a tap on the
    // Bluetooth icon or the gym mode window starts it again
    Q_INVOKABLE bool refreshLocationServices() {
#ifdef Q_OS_ANDROID
        const bool wereOn = m_locationServices;
        m_locationServices = QAndroidJniObject::callStaticMethod<jboolean>(
            "org/cagnulen/qdomyoszwift/LocationHelper", "start", "(Landroid/content/Context;)Z",
            QtAndroid::androidContext().object());
        if (m_locationServices && !wereOn && bluetoothManager)
            bluetoothManager->searchNow();
#endif
        return m_locationServices;
    }

    Q_INVOKABLE void enableLocationServices() {
#ifdef Q_OS_ANDROID
        QAndroidJniObject::callStaticMethod<void>("org/cagnulen/qdomyoszwift/LocationHelper", "requestPermissions",
                                                  "(Landroid/content/Context;)V", QtAndroid::androidContext().object());
#endif
    }

    // QZ started without the Nearby devices permission: no Bluetooth search until a restart
    Q_INVOKABLE bool bluetoothRestartNeeded() { return bluetoothManager && bluetoothManager->startedWithoutPermission(); }

    homeform(QQmlApplicationEngine *engine, bluetooth *bl);
    ~homeform();
    int topBarHeight() { return m_topBarHeight; }
    bool stopRequested() { return m_stopRequested; }
    bool startRequested() { return m_startRequested; }
    // "<device> found" is made when it is read, not stored: it follows a change of the app language
    QString info() { return m_infoFoundDevice.isEmpty() ? m_info : tr("%1 found").arg(m_infoFoundDevice); }
    bool infoDeviceFound() { return !m_infoFoundDevice.isEmpty(); }
    QString signal();
    QString startText();
    QString startIcon();
    QString startColor();
    QString stopText();
    bool workoutRunning() { return !paused && !stopped; }
    // paused with stopped set ("Pause when App Starts" before the first start) is a stopped workout
    bool workoutPaused() { return paused && !stopped && !nothingToResume(); }
    bool workoutButtonsReady() { return m_workoutButtonsReady; }
    bool beltMoving();
    // a pause before any workout, see startText()
    bool nothingToResume();
    QString stopIcon();
    QString stopColor();
    QString workoutStartDate() {
        if (!Session.isEmpty()) {
            return Session.constFirst().time.toString();
        } else {
            return QLatin1String("");
        }
    }
    // the same moment in words, for a screen reader on the chart pages (webtranslation.cpp)
    QString workoutStartDateSpoken();
    QString workoutNameBasedOnBluetoothDevice() {
        if (bluetoothManager->device() && bluetoothManager->device()->deviceType() == BIKE) {
            return QStringLiteral("Ride");
        } else if (bluetoothManager->device() && bluetoothManager->device()->deviceType() == ROWING) {
            return QStringLiteral("Row");
        } else {
            return QStringLiteral("Run");
        }
    }
    QString workoutName() {
        if (!stravaPelotonActivityName.isEmpty()) {
            return stravaPelotonActivityName;
        } else if (!stravaWorkoutName.isEmpty()) {
            return stravaWorkoutName;
        } else {
            return workoutNameBasedOnBluetoothDevice();
        }
    }
    QString instructorName() { return stravaPelotonInstructorName; }
    int pelotonLogin() { return m_pelotonLoginState; }
    int pzpLogin() { return m_pzpLoginState; }
    int zwiftLogin() { return m_zwiftLoginState; }
    void setPelotonAskStart(bool value) { m_pelotonAskStart = value; }
    QString pelotonProvider() { return m_pelotonProvider; }
    // the messages since the last call, in their order: { text, series, untilTapped } (main.qml, showPendingToasts())
    Q_INVOKABLE QVariantList takeToasts();
    bool stravaUploadRequested() { return m_stravaUploadRequested; }
    bool garminMfaRequested() { return m_garminMfaRequested; }
    bool garminWorkoutPromptRequested() { return m_garminWorkoutPromptRequested; }
    QString garminWorkoutPromptName() { return m_garminWorkoutPromptName; }
    QString garminWorkoutPromptDate() { return m_garminWorkoutPromptDate; }
    bool garminFtpPromptRequested() { return m_garminFtpPromptRequested; }
    QString garminFtpPromptMessage() { return m_garminFtpPromptMessage; }
    bool echelonBridgeSwitchPromptRequested() { return m_echelonBridgeSwitchPromptRequested; }
    bool echelonEnablePromptRequested() { return m_echelonEnablePromptRequested; }
    void setPelotonProvider(const QString &value) { m_pelotonProvider = value; }
    bool generalPopupVisible();
    bool pelotonPopupVisible();
    bool licensePopupVisible();
    bool mapsVisible();
    bool videoIconVisible();
    bool videoVisible() { return m_VideoVisible; }
    bool floatingWindowOpen() { return floating_open; }
    bool chartIconVisible();
    bool chartFooterVisible() { return m_ChartFooterVisible; }
    bool chartTreadmillMode() { return m_ChartTreadmillMode; }
    int videoPosition();
    double videoRate();
    double currentSpeed() {
        if (bluetoothManager && bluetoothManager->device())
            return bluetoothManager->device()->currentSpeed().value();
        else
            return 0;
    }
    QUrl videoPath() { return movieFileName; }
    bool labelHelp();
    QStringList metrics();
    QStringList translatedLanguages();
    QStringList bluetoothDevices();
    QStringList tile_order();
    bool autoResistance() { return m_autoresistance; }
    void setAutoResistance(bool value) {
        m_autoresistance = value;
        // the next resistance tile press with Auto Resistance off asks again
        m_resistanceTilesWithoutAutoResistance = false;
        emit autoResistanceChanged(value);
        if (bluetoothManager->device()) {
            bluetoothManager->device()->setAutoResistance(value);
        }
    }
    void setStopRequestedChanged(bool value) {
        m_stopRequested = value;
        emit stopRequestedChanged(value);
    }
    void setStartRequestedChanged(bool value) {
        m_startRequested = value;
        emit startRequestedChanged(value);
    }
    void setLicensePopupVisible(bool value);
    void setVideoIconVisible(bool value);
    void setChartIconVisible(bool value);
    void setVideoVisible(bool value) {
        m_VideoVisible = value;
        emit videoVisibleChanged(m_VideoVisible);
    }
    void setChartFooterVisible(bool value) {
        m_ChartFooterVisible = value;
        emit chartFooterVisibleChanged(m_ChartFooterVisible);
    }
    void setChartTreadmillMode(bool value) {
        m_ChartTreadmillMode = value;
        emit chartTreadmillModeChanged(m_ChartTreadmillMode);
    }
    void setVideoPosition(int position); // on startup
    void videoSeekPosition(int ms);      // in realtime
    void setVideoRate(double rate);
    void setMapsVisible(bool value);
    // series: a name for messages that follow each other (a progress, the readings of a sensor); a new one replaces
    // the one on the screen instead of adding another toast
    void setToastRequested(const QString &value, const QString &series = QString());
    // a message that asks the user to do something: it stays on the screen until it is tapped, or until
    // clearToasts(series) once its reason is gone. With a series, a repeat is not shown for 5 minutes after the tap,
    // or until clearToasts(): for a driver that sends it at every try
    void setToastUntilTapped(const QString &value, const QString &series = QString());
    void clearToasts(const QString &series);
    // a device changed a setting that only takes effect after a restart: say what changed and offer to restart now.
    // Once for each message: some drivers find the same thing at every write or at every connection
    void requestRestartToApply(QString message) {
        if (m_restartsToApply.contains(message))
            return;
        m_restartsToApply.append(message);
        emit restartToApplyRequested(message);
    }
    // an FS- device looks like a bike (its advertisement says so, or it reports FTMS bike data like some FitShow
    // treadmills do): ask the user instead of switching
    void requestFitshowBikeQuestion() { emit fitshowBikeQuestionRequested(); }
    // the answer: Yes enables the Fit Plus bike, No turns the question off for good
    Q_INVOKABLE void fitshowBikeAnswer(bool isBike) {
        QSettings settings;
        if (isBike)
            settings.setValue(QZSettings::fitplus_bike, true);
        else
            settings.setValue(QZSettings::fitshow_bike_question, false);
        qDebug() << "fitshowBikeAnswer" << isBike;
    }
    // an FS- device whose advertisement says it is a rower: ask instead of switching
    void requestFitshowRowerQuestion() { emit fitshowRowerQuestionRequested(); }
    // the answer: Yes enables the FitShow rower, No turns the question off for good
    Q_INVOKABLE void fitshowRowerAnswer(bool isRower) {
        QSettings settings;
        if (isRower)
            settings.setValue(QZSettings::fitshow_rower, true);
        else
            settings.setValue(QZSettings::fitshow_rower_question, false);
        qDebug() << "fitshowRowerAnswer" << isRower;
    }
    // Wahoo trainer at its first connection: true while QZ waits for the answer to the wheel circumference
    // question (asks it once per session), false when it is answered or was never needed
    bool wahooWheelQuestionPending();
    // the answer from QML: false turns on Without Wheel Diameter Protocol
    Q_INVOKABLE void wahooWheelAnswer(bool writeWheelCircumference);
    void setStravaUploadRequested(bool value) {
        m_stravaUploadRequested = value;
    }
    void setGarminMfaRequested(bool value) {
        m_garminMfaRequested = value;
        emit garminMfaRequestedChanged(value);
    }
    void setGarminWorkoutPromptRequested(bool value) {
        if (m_garminWorkoutPromptRequested == value) {
            return;
        }
        m_garminWorkoutPromptRequested = value;
        emit garminWorkoutPromptRequestedChanged(value);
    }
    void setGarminFtpPromptRequested(bool value) {
        if (m_garminFtpPromptRequested == value) {
            return;
        }
        m_garminFtpPromptRequested = value;
        emit garminFtpPromptRequestedChanged(value);
    }
    bool clipboardWorkoutPromptRequested() const { return m_clipboardWorkoutPromptRequested; }
    QString clipboardWorkoutPromptName() const { return m_clipboardWorkoutPromptName; }
    void setClipboardWorkoutPromptRequested(bool value) {
        if (m_clipboardWorkoutPromptRequested == value) {
            return;
        }
        m_clipboardWorkoutPromptRequested = value;
        emit clipboardWorkoutPromptRequestedChanged(value);
    }
    bool clipboardWorkoutDeletePromptRequested() const { return m_clipboardWorkoutDeletePromptRequested; }
    void setClipboardWorkoutDeletePromptRequested(bool value) {
        if (m_clipboardWorkoutDeletePromptRequested == value) {
            return;
        }
        m_clipboardWorkoutDeletePromptRequested = value;
        emit clipboardWorkoutDeletePromptRequestedChanged(value);
    }
    void setEchelonBridgeSwitchPromptRequested(bool value) {
        if (m_echelonBridgeSwitchPromptRequested == value) {
            return;
        }
        m_echelonBridgeSwitchPromptRequested = value;
        emit echelonBridgeSwitchPromptRequestedChanged(value);
    }
    void setEchelonEnablePromptRequested(bool value) {
        if (m_echelonEnablePromptRequested == value) {
            return;
        }
        m_echelonEnablePromptRequested = value;
        emit echelonEnablePromptRequestedChanged(value);
    }
    bool modernOfferRequested() const { return m_modernOfferRequested; }
    bool unfinishedWorkoutRequested() const { return m_unfinishedWorkoutRequested; }
    QString unfinishedWorkoutText() const;
    bool androidNotificationPromptRequested() const { return m_androidNotificationPromptRequested; }
    void setAndroidNotificationPromptRequested(bool value) {
        if (m_androidNotificationPromptRequested == value) {
            return;
        }
        m_androidNotificationPromptRequested = value;
        emit androidNotificationPromptRequestedChanged(value);
    }
    // "Return to app" on the T.Power(W) tile
    bool targetPowerReleaseVisible() const { return m_targetPowerReleaseVisible; }
    Q_INVOKABLE void releaseTargetPower();
    // A virtual device lost its client because Android cut QZ's network in the background
    // (DirCon NetworkError while QZ is not active): offer the Android notification on resume
    void backgroundNetworkLost();
    Q_INVOKABLE void garmin_connect_login();
    Q_INVOKABLE void garmin_submit_mfa_code(const QString &mfaCode);
    Q_INVOKABLE void garmin_connect_logout();
    Q_INVOKABLE void garmin_start_downloaded_workout();
    Q_INVOKABLE void garmin_dismiss_downloaded_workout_prompt();
    Q_INVOKABLE void garmin_accept_ftp_update();
    Q_INVOKABLE void garmin_dismiss_ftp_update();
    Q_INVOKABLE QUrl clipboard_workout_url() const { return QUrl::fromLocalFile(m_clipboardWorkoutPromptFile); }
    Q_INVOKABLE void clipboard_accept_workout_prompt();
    Q_INVOKABLE void clipboard_dismiss_workout_prompt();
    Q_INVOKABLE void clipboard_delete_finished_workout();
    Q_INVOKABLE void clipboard_keep_finished_workout();
    Q_INVOKABLE void echelon_switch_to_classic_bridge();
    Q_INVOKABLE void echelon_dismiss_bridge_switch_prompt();
    Q_INVOKABLE void echelon_enable_virtual_bridge();
    Q_INVOKABLE void echelon_dismiss_enable_prompt();
    Q_INVOKABLE void android_notification_prompt_enable();
    Q_INVOKABLE void android_notification_prompt_dismiss(bool dontAskAgain);
    // Start or stop the Android notification (foreground service) at once, no restart: the
    // android_notification_v2 switch in the settings and the prompt above. Doesn't write the setting.
    Q_INVOKABLE void android_notification_apply(bool enabled);

    Q_INVOKABLE bool isStravaLoggedIn();
    Q_INVOKABLE bool isPelotonLoggedIn();
    Q_INVOKABLE bool isIntervalsICULoggedIn();
    Q_INVOKABLE bool isGarminUploadConfigured();
    Q_INVOKABLE bool isIntervalsICUUploadConfigured();
    // Replay of a workout of the history through the fake bike or rower; offered only with one of them turned on
    Q_INVOKABLE bool workoutReplayAvailable() const;
    Q_INVOKABLE void startWorkoutReplay(const QString &filePath);
    // the file of the replay is over: called by the fake device
    void replayFinished();
    Q_INVOKABLE void uploadHistoricalWorkoutToStrava(const QString &filePath);
    Q_INVOKABLE void uploadHistoricalWorkoutToGarmin(const QString &filePath);
    Q_INVOKABLE void uploadHistoricalWorkoutToIntervalsICU(const QString &filePath);
    // The system share sheet with the FIT file (Android, iOS); on a computer, its folder
    Q_INVOKABLE void shareWorkoutFile(const QString &filePath);
    Q_INVOKABLE void strava_logout();
    Q_INVOKABLE void peloton_logout();
    Q_INVOKABLE void intervalsicu_logout();
    Q_INVOKABLE void handleOAuthCallbackFromQml(const QString &callbackUrl);
    Q_INVOKABLE void selectGymModeDevice(const QString &deviceName);
    Q_INVOKABLE bool hasConnectedDevice() const;
    Q_INVOKABLE bool touchExplorationActive() const;
    // A short notice (UiNotice: "Saved!", "New lap started!") read by the screen reader, as TalkBack
    // reads a snackbar of Android; nothing with no screen reader on
    Q_INVOKABLE void announceNotice(const QString &text);
    Q_INVOKABLE void notifyAccessibilityScreenChanged();
    Q_INVOKABLE void prepareEmbeddedWebViewForVoiceOver();
    Q_INVOKABLE void setDrawerAccessibilityModal(bool modal);
    // iOS: VoiceOver sees only this modal Popup while it is visible (UiComboBox list); modal=false
    // drops it if it is the one set (ios_accessibility_helper); nothing elsewhere
    Q_INVOKABLE void setAccessibilityModalPopup(QObject *popup, bool modal);

    // Returns true when VoiceOver is active (used by QML to pick the native editor path).
    Q_INVOKABLE bool isVoiceOverRunning();
    // Presents the native full-screen modal WKWebView workout editor (iOS only).
    Q_INVOKABLE void presentNativeWorkoutEditor();
    // Dismisses the native modal workout editor if shown (safe no-op otherwise).
    Q_INVOKABLE void dismissNativeWorkoutEditor();
    // C-style trampoline invoked by the native editor's Close button.
    static void onNativeWorkoutEditorClosedStatic();
    // What VoiceOver says after a three-finger scroll: "Page 2 of 4" (ios_app_delegate.mm). Here and not
    // in the .mm: lupdate of Qt 5 reads SOURCES and HEADERS of the project, not OBJECTIVE_SOURCES
    static QString voiceOverPageText(int page, int pages);
    // The page for that text along one axis of a Flickable: first and last - its least and greatest contentY (or
    // contentX), view - its height (or width), now - the position. A page is the whole view, as in UIKit; content past
    // a whole number of pages by less than 1 px is no page of its own, and the last page is the end of the content,
    // however short. Returns {page, pages}, {0, 0} for an empty view
    static QPair<int, int> voiceOverPage(qreal first, qreal last, qreal view, qreal now);

    // User-adjustable advisory treadmill goal. Does not send speed commands.
    Q_INVOKABLE void configureRequiredSpeedTarget(double averageSpeedKmh, int durationMinutes);
    Q_INVOKABLE double requiredSpeedTargetAverageKmh() const { return m_requiredSpeedTargetAverageKmh; }
    Q_INVOKABLE int requiredSpeedTargetDurationMinutes() const { return m_requiredSpeedTargetDurationMinutes; }
    Q_INVOKABLE bool requiredSpeedUsesMiles() const;
    Q_INVOKABLE void configureRequiredSpeedTarget2(double averageSpeedKmh, int durationMinutes);
    Q_INVOKABLE double requiredSpeedTargetAverageKmh2() const { return m_requiredSpeedTargetAverageKmh2; }
    Q_INVOKABLE int requiredSpeedTargetDurationMinutes2() const { return m_requiredSpeedTargetDurationMinutes2; }
    Q_INVOKABLE void configureRequiredSpeedTarget3(double averageSpeedKmh, int durationMinutes);
    // The goal of the workout, workoutgoal.h. The Goal tile (GoalTile.qml): value, line, more and eta - its texts, part - 0 to 1,
    // more once the goal is behind, reached, look - "left", "done" or "ring". workoutGoalChanged() says when to ask again
    Q_INVOKABLE QVariantMap workoutGoal() const { return m_workoutGoal; }
    // goal and done: seconds, kcal, or a distance or elevation gain in the unit shown. seconds: the time of the workout
    static QVariantMap workoutGoalMap(const QString &type, double goal, double done, int seconds, const QString &unit,
                                      const QString &look);
    // For WorkoutGoalPopup.qml: on, type - "distance", "time", "calories" or "elevation", goals - those of this machine, of
    // each its type, amount and unit as shown, step of - and +, presets, minimum, maximum, whole - no decimals, needsIncline,
    // done - what the workout has of it by now, "1.2 km", empty for nothing
    Q_INVOKABLE QVariantMap workoutGoalOptions() const;
    // kind: BLUETOOTH_TYPE. stored: the amount of each type as in the settings, km and metres. done: seconds, km, kcal and metres
    static QVariantMap workoutGoalOptionsFor(int kind, bool miles, bool on, const QString &type, const QVariantMap &stored,
                                             const QVariantMap &done = QVariantMap());
    static QString workoutGoalDone(const QString &type, double done, bool miles);
    // the stored type, or "distance" when it is not for this kind of machine
    static QString workoutGoalTypeFor(int kind, const QString &type);
    // not for a time: the window has its own "min"
    static QString workoutGoalUnit(const QString &type, bool miles);
    // amount: minutes, kcal, or a distance or elevation gain in the unit shown. The tile comes on the page with it and goes
    // with clearWorkoutGoal()
    Q_INVOKABLE void setWorkoutGoal(const QString &type, double amount);
    Q_INVOKABLE void clearWorkoutGoal();
    // from the options of the tile (ChartTilePanel.qml): stored and shown at once
    Q_INVOKABLE void setWorkoutGoalLook(const QString &look);
    void updateWorkoutGoal();
    Q_INVOKABLE double requiredSpeedTargetAverageKmh3() const { return m_requiredSpeedTargetAverageKmh3; }
    Q_INVOKABLE int requiredSpeedTargetDurationMinutes3() const { return m_requiredSpeedTargetDurationMinutes3; }
    // Contextual support: check the actual link state, not merely whether an object exists.
    Q_INVOKABLE bool supportDeviceConnected() const;
    Q_INVOKABLE bool supportMetricsActive() const;
    Q_INVOKABLE bool composeSupportEmail(const QString &description, const QString &reason, bool includeLog);

private:
    void clearWebViewCache();
    void announceToVoiceOver(const QString &text);
    void handleGarminFtpValues(int cyclingFtp, const QString &cyclingCreateTime,
                               int runningFtp, const QString &runningCreateTime);
    void markPendingGarminFtpSeen();
    void showNextGarminWorkoutPrompt();

public:
    void setGeneralPopupVisible(bool value);
    void setPelotonPopupVisible(bool value);
    int workout_sample_points() { return Session.count(); }
    // The last `seconds` values of a metric of the current workout for a chart, one per second, oldest first,
    // speed in the unit shown (names: SessionLine::history). workoutHistoryChanged() says when to ask again
    Q_INVOKABLE QList<double> metricHistory(const QString &metric, int seconds) const;
    // The zones of a metric for its chart, the lowest first: {from, color} with the lower limit of the zone and
    // the colour of its tile. Empty for a metric without zones
    Q_INVOKABLE QVariantList chartZones(const QString &metric);
    static QVariantList chartZones(const QList<double> &limits, const QStringList &colors);
    // The setting tile_charts, "watt:full,heart:curve": the chart style of one tile, "off" without a chart, and the
    // setting with another style for that tile
    Q_INVOKABLE static QString tileChartStyle(const QString &charts, const QString &metric);
    Q_INVOKABLE static QString tileChartsWith(const QString &charts, const QString &metric, const QString &style);
    // The metric of SessionLine::history its curve is drawn from
    static QString tileChartHistory(const QString &metric);
    // The name of a tile in tile_charts, empty for a tile that has no chart to show
    Q_INVOKABLE QString tileChartMetric(QObject *tile) const;
    // Edit mode of the home page (ChartTilePanel.qml): the chart of one tile and the minutes of all of them, stored
    // and shown at once
    Q_INVOKABLE void setTileChart(QObject *tile, const QString &style, int minutes);
    static void storeTileChart(const QString &metric, const QString &style, int minutes);
    // The setting tile_sizes, "watt:2x1,heart:2x2": the cells of one tile, 1 x 1 (Goal: 2 x 1) when it is not there, and the setting
    // with another size for that tile
    static QSizeF tileCells(const QString &sizes, const QString &name);
    static QString tileSizesWith(const QString &sizes, const QString &name, const QSizeF &cells);
    // Edit mode of the home page (ChartTilePanel.qml): the size of a tile, stored and shown at once
    Q_INVOKABLE void setTileCells(QObject *tile, int columns, double rows);
    // The setting tile_averages_hidden, "watt,heart": whether AVG and MAX of a tile are hidden, and the setting with
    // them shown or hidden on that tile
    static bool tileAveragesHidden(const QString &hidden, const QString &name);
    static QString tileAveragesHiddenWith(const QString &hidden, const QString &name, bool shown);
    // Edit mode of the home page (ChartTilePanel.qml): AVG and MAX of a tile, stored and shown at once
    Q_INVOKABLE void setTileAveragesShown(QObject *tile, bool shown);
    // The setting tile_gears_drawing: "chain", anything else is "cassette"
    static QString gearsDrawing(const QString &setting);
    // Edit mode of the home page (ChartTilePanel.qml): the drawing of the Gears tile, stored and shown at once
    Q_INVOKABLE void setGearsDrawing(const QString &drawing);
    // The setting tile_resistance_drawing: "arc" or "bar", anything else is "steps"
    static QString resistanceDrawing(const QString &setting);
    // Edit mode of the home page (ChartTilePanel.qml): the drawing of the Resistance tile, stored and shown at once
    Q_INVOKABLE void setResistanceDrawing(const QString &drawing);
    // The level of the Resistance tile, empty when the limit of the machine is not known. asked: the row of the workout has a
    // resistance, the last request is its target
    static QVariantMap resistanceLevel(bluetoothdevice *device, bool asked);
    // The target of the T.Incline tile for the session record. A bike without a requested incline shows "N/A":
    // -100, as bike::lastRequestedInclination(), because 0 is a target like any other
    static double recordedTargetIncline(const QString &tileValue);
    int preview_workout_points();

#if defined(Q_OS_ANDROID)
    QString getBluetoothName();
    static QString getAndroidDataAppDir();
#endif
    Q_INVOKABLE static QString getWritableAppDir();
#ifdef Q_OS_WIN
    static QString dataFolderLog; // what the first getWritableAppDir() chose and copied, for the debug log
#endif
    Q_INVOKABLE static QUrl localFileUrl(const QString &path);
    static void hideDeletionMarker(const QString &markerPath);
    static QString safeFileName(const QString &name, const QString &fallback);
    Q_INVOKABLE static QString getProfileDir();
    Q_INVOKABLE static void clearFiles();
    Q_INVOKABLE bool startTrainingProgramFromFile(const QString &filePath);
    Q_INVOKABLE void openAndroidDocumentPicker(const QString &kind);
    // Workout history import: one .fit file picked by the user (iOS and desktop; Android goes
    // through openAndroidDocumentPicker("fit")), or every .fit file of the QZ folder.
    Q_INVOKABLE void importFitFile(const QUrl &fileUrl);
    Q_INVOKABLE void importFitFolder();
    // the workout history page was shown: a pending offer to recover the workouts of a
    // previous install is made there (historyRecoveryOfferRequested)
    Q_INVOKABLE void historyPageOpened();
    // a list of the QZ folder was shown (training programs, GPX routes, settings files,
    // profiles): copies a restore left under a temporary name are finished; once per run, with
    // a saved folder grant the folders are checked for files of a previous install, and without
    // one the user is asked if a bundled program or route shows them (folderRestoreOfferRequested)
    Q_INVOKABLE void folderPageOpened();
    // the user asked to look for files of a previous install (a button of a list): the same
    // question as the automatic one; none while the quiet restore runs
    Q_INVOKABLE void offerFolderRestore();
    // the user agreed: the folder picker opens, even with a saved grant
    Q_INVOKABLE void restoreFolderFiles();
    bool qzFolderGrantSaved() const { return m_qzFolderGrantSaved; }
    bool qzFolderRestorable() const { return m_qzFolderRestorable; }
    int folderRestoreDone() const { return m_folderRestoreDone; }
    int folderRestoreTotal() const { return m_folderRestoreTotal; }
    // the Android floating window resized by its corner handle (queued from Java): its size in dp is saved, and
    // the settings page, if open, takes it into its own Settings copy (floatingSizeSaved)
    Q_INVOKABLE void saveFloatingSize(int widthDp, int heightDp) {
        QSettings settings;
        settings.setValue(QZSettings::floating_width_v2, widthDp);
        settings.setValue(QZSettings::floating_height_v2, heightDp);
        emit floatingSizeSaved(widthDp, heightDp);
    }
    // from the restore thread of the Java side (queued); 0, 0 when the restore is over
    Q_INVOKABLE void setFolderRestoreProgress(int done, int total) {
        if (m_folderRestoreDone != done || m_folderRestoreTotal != total) {
            m_folderRestoreDone = done;
            m_folderRestoreTotal = total;
            emit folderRestoreProgressChanged();
        }
    }
    bool fitImportRunning() const { return m_fitImportRunning; }
    Q_INVOKABLE void setFitImportRunning(bool running) {
        if (m_fitImportRunning != running) {
            m_fitImportRunning = running;
            emit fitImportRunningChanged();
        }
    }
    int fitImportDone() const { return m_fitImportDone; }
    int fitImportTotal() const { return m_fitImportTotal; }
    bool fitImportAdding() const { return m_fitImportAdding; }
    // from the copy thread of the Java side (queued) and from the history processor; 0, 0 when
    // the pass is over (the stage is kept, so the closing block still says what was done).
    // One pass at a time: an import started while another pass runs reports after it ends
    Q_INVOKABLE void setFitImportProgress(bool adding, int done, int total) {
        if (m_fitImportTotal > 0 && adding != m_fitImportAdding) {
            return;
        }
        if (m_fitImportAdding != adding || m_fitImportDone != done || m_fitImportTotal != total) {
            m_fitImportAdding = adding;
            m_fitImportDone = done;
            m_fitImportTotal = total;
            emit fitImportProgressChanged();
        }
    }
    Q_INVOKABLE bool deleteTrainingProgramFile(const QString &fileUrl);

    double wattMaxChart() {
        QSettings settings;
        if (bluetoothManager && bluetoothManager->device() &&
            bluetoothManager->device()->wattsMetric().max() >
                (settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 2)) {
            return bluetoothManager->device()->wattsMetric().max();
        } else {
            return settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 2;
        }
    }

    Q_INVOKABLE void sendMail();

    Q_INVOKABLE void keyboardStartStop() { StartRequested(); }
    Q_INVOKABLE void keyboardStop() { StopRequested(); }
    Q_INVOKABLE void keyboardLap() { Lap(); }
    Q_INVOKABLE void keyboardPlus(const QString &name) { Plus(name); }
    Q_INVOKABLE void keyboardMinus(const QString &name) { Minus(name); }
    Q_INVOKABLE void keyboardLargeButton(const QString &name) { LargeButton(name); }
    Q_INVOKABLE void steeringButtonPressed(const QString &name, bool pressed);
    Q_INVOKABLE void releaseSteeringButtons();
    Q_INVOKABLE bool handleKeyboardShortcut(const QString &sequence);
    Q_INVOKABLE void setNativeShortcutCaptureSuspended(bool suspended) {
        m_nativeShortcutCaptureSuspended = suspended;
    }

    Q_INVOKABLE void sortTiles();
    Q_INVOKABLE bool floatingMetricsSupported();
    Q_INVOKABLE void toggleFloatingMetrics();
    void updateFloatingMetrics();
    // Applies the app language at once, without a restart: "auto", "en" or a translation code
    Q_INVOKABLE void setAppLanguage(const QString &language);
    static void loadAppTranslation(const QString &language);
    // The locale of the texts shown, English without a translation: QLocale() is the one of the system, which may be
    // in another language
    static QLocale appLocale();
    // Empty, the locale of the system, when it is in the language of the app: it knows the region too (26 December
    // in en_GB, December 26 in en_US). Otherwise the name of the app locale
    static QString dateLocaleNameFor(const QLocale &app, const QLocale &system);
    QString dateLocaleName() const { return dateLocaleNameFor(appLocale(), QLocale()); }
    Q_INVOKABLE void moveTile(QString name, int newIndex, int oldIndex);
    // Edit mode of the home page: the tiles of this device type that are off, and a tile
    // (modelData of the grid or of hiddenTiles()) on, at the end, or off
    Q_INVOKABLE QVariantList hiddenTiles();
    Q_INVOKABLE void setTileEnabled(QObject *tile, bool enabled);
    // The settings key that turns the tile on (tile_*_enabled), empty for a tile without one
    Q_INVOKABLE QString tileEnabledKey(QObject *tile) const;

    QList<double> workout_watt_points() {
        QList<double> l;
        l.reserve(Session.size() + 1);
        for (const SessionLine &s : qAsConst(Session)) {
            l.append(s.watt);
        }
        return l;
    }
    QList<double> workout_heart_points() {
        QList<double> l;
        l.reserve(Session.size() + 1);
        for (const SessionLine &s : qAsConst(Session)) {
            l.append(s.heart);
        }
        return l;
    }
    QList<double> workout_cadence_points() {
        QList<double> l;
        l.reserve(Session.size() + 1);
        for (const SessionLine &s : qAsConst(Session)) {
            l.append(s.cadence);
        }
        return l;
    }
    QList<double> workout_resistance_points() {
        QList<double> l;
        l.reserve(Session.size() + 1);
        for (const SessionLine &s : qAsConst(Session)) {
            l.append(s.resistance);
        }
        return l;
    }
    QList<double> workout_peloton_resistance_points() {
        QList<double> l;
        l.reserve(Session.size() + 1);
        for (const SessionLine &s : qAsConst(Session)) {
            l.append(s.peloton_resistance);
        }
        return l;
    }

    QList<double> preview_workout_watt() {
        QList<double> l;
        if (!previewTrainProgram)
            return l;
        l.reserve(preview_workout_points());
        for (const trainrow &r : qAsConst(previewTrainProgram->loadedRows)) {
            const int seconds = trainprogram::previewRowDurationSeconds(r);
            for (int i = 0; i < seconds; i++) {
                l.append(r.power);
            }
        }
        return l;
    }

    QList<double> preview_workout_speed() {
        QList<double> l;
        if (!previewTrainProgram)
            return l;
        l.reserve(preview_workout_points());
        for (const trainrow &r : qAsConst(previewTrainProgram->loadedRows)) {
            const int seconds = trainprogram::previewRowDurationSeconds(r);
            for (int i = 0; i < seconds; i++) {
                l.append(r.speed);
            }
        }
        return l;
    }

    QList<double> preview_workout_inclination() {
        QList<double> l;
        if (!previewTrainProgram)
            return l;
        l.reserve(preview_workout_points());
        for (const trainrow &r : qAsConst(previewTrainProgram->loadedRows)) {
            const int seconds = trainprogram::previewRowDurationSeconds(r);
            for (int i = 0; i < seconds; i++) {
                l.append(r.inclination);
            }
        }
        return l;
    }

    QList<double> preview_workout_resistance() {
        QList<double> l;
        if (!previewTrainProgram)
            return l;
        l.reserve(preview_workout_points());
        for (const trainrow &r : qAsConst(previewTrainProgram->loadedRows)) {
            const int seconds = trainprogram::previewRowDurationSeconds(r);
            for (int i = 0; i < seconds; i++) {
                l.append(r.resistance);
            }
        }
        return l;
    }

    QList<double> preview_workout_cadence() {
        QList<double> l;
        if (!previewTrainProgram)
            return l;
        l.reserve(preview_workout_points());
        for (const trainrow &r : qAsConst(previewTrainProgram->loadedRows)) {
            const int seconds = trainprogram::previewRowDurationSeconds(r);
            for (int i = 0; i < seconds; i++) {
                l.append(r.cadence);
            }
        }
        return l;
    }

    QString previewWorkoutDescription() {
        if (previewTrainProgram) {
            return previewTrainProgram->description;
        }
        return "";
    }

    QString previewWorkoutTags() {
        if (previewTrainProgram) {
            return previewTrainProgram->tags;
        }
        return "";
    }

    bool miles_unit() {
        QSettings settings;
        return settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool();
    }

    bool iPadMultiWindowMode() {
#ifdef Q_OS_IOS
#ifndef IO_UNDER_QT
        return lockscreen::isInMultiWindowMode();
#else
        return false;
#endif
#else
        return false;
#endif
    }

    bool currentCoordinateValid() {
        if (bluetoothManager && bluetoothManager->device()) {
            return bluetoothManager->device()->currentCordinate().isValid();
        }
        return false;
    }

    // the map opens on the start of the route too, before the equipment moves
    bool mapPositionValid() {
        return bluetoothManager && bluetoothManager->device() &&
               bluetoothManager->device()->mapCoordinate().isValid();
    }

    bool trainProgramLoadedWithVideo() { return (trainProgram && trainProgram->videoAvailable); }

    QString getStravaAuthUrl() { return stravaAuthUrl; }
    bool stravaWebVisible() { return stravaAuthWebVisible; }
    trainprogram *trainingProgram() { return trainProgram; }
    void updateGearsValue();
    // updateGearsValue() for this tile and bike: the gear, its second line and the drawing of the modern look
    static void updateGearsTile(DataObject *tile, bike *device);
    
    DataObject *speed;
    DataObject *inclination;
    DataObject *negative_inclination;
    DataObject *cadence;
    DataObject *elevation;
    DataObject *calories;
    DataObject *odometer;
    DataObject *pace;
    DataObject *avg_pace;
    DataObject *grade_adjusted_pace;
    DataObject *datetime;
    DataObject *resistance;
    DataObject *watt;
    DataObject *avgWatt;
    DataObject *avgWattLap;
    DataObject *heart;
    DataObject *fan;
    DataObject *jouls;
    DataObject *peloton_offset;
    DataObject *peloton_remaining;
    DataObject *elapsed;
    DataObject *moving_time;
    DataObject *peloton_resistance;
    DataObject *target_resistance;
    DataObject *target_peloton_resistance;
    DataObject *target_cadence;
    DataObject *target_power;
    DataObject *target_zone;
    DataObject *rower_pace_level;
    DataObject *target_speed;
    DataObject *required_speed;
    DataObject *required_speed_2;
    DataObject *required_speed_3;
    DataObject *target_pace;
    DataObject *target_incline;
    DataObject *ftp;
    DataObject *lapElapsed;
    DataObject *weightLoss;
    DataObject *strokesLength;
    DataObject *strokesCount;
    DataObject *wattKg;
    DataObject *gears;
    DataObject *biggearsPlus;
    DataObject *biggearsMinus;
    DataObject *steeringLeftButton;
    DataObject *steeringRightButton;
    DataObject *navigationLeftButton;
    DataObject *navigationRightButton;
    bool navigationLeftPressed = false;
    bool navigationRightPressed = false;
    bool steeringLeftPressed = false;
    bool steeringRightPressed = false;
    QPointer<bike> steeringButtonBike;
    DataObject *remaningTimeTrainingProgramCurrentRow;
    DataObject *nextRows;
    QString nextStepText = QString(QChar(0x2013));
    DataObject *workoutGoalTile;
    QVariantMap m_workoutGoal;
    QString m_goalText;
    bool m_goalReached = false;
    int m_goalKind = UNKNOWN;
    int m_goalSeconds = 0;
    double m_goalDistance = 0; // km
    double m_goalCalories = 0;
    double m_goalElevation = 0; // m
    DataObject *mets;
    DataObject *targetMets;
    DataObject *steeringAngle;
    DataObject *pidHR;
    DataObject *extIncline;
    DataObject *instantaneousStrideLengthCM;
    DataObject *groundContactMS;
    DataObject *verticalOscillationMM;
    DataObject *preset_resistance_1;
    DataObject *preset_resistance_2;
    DataObject *preset_resistance_3;
    DataObject *preset_resistance_4;
    DataObject *preset_resistance_5;
    DataObject *preset_speed_1;
    DataObject *preset_speed_2;
    DataObject *preset_speed_3;
    DataObject *preset_speed_4;
    DataObject *preset_speed_5;
    DataObject *preset_speed_6;
    DataObject *preset_speed_7;
    DataObject *preset_speed_8;
    DataObject *preset_speed_9;
    DataObject *preset_speed_10;
    DataObject *preset_inclination_1;
    DataObject *preset_inclination_2;
    DataObject *preset_inclination_3;
    DataObject *preset_inclination_4;
    DataObject *preset_inclination_5;
    DataObject *pace_last500m;
    DataObject *stepCount;
    DataObject *ergMode;
    DataObject *rss;
    DataObject *preset_powerzone_1;
    DataObject *preset_powerzone_2;
    DataObject *preset_powerzone_3;
    DataObject *preset_powerzone_4;
    DataObject *preset_powerzone_5;
    DataObject *preset_powerzone_6;
    DataObject *preset_powerzone_7;
    DataObject *tile_hr_time_in_zone_1;
    DataObject *tile_hr_time_in_zone_2;
    DataObject *tile_hr_time_in_zone_3;
    DataObject *tile_hr_time_in_zone_4;
    DataObject *tile_hr_time_in_zone_5;
    DataObject *tile_heat_time_in_zone_1;
    DataObject *tile_heat_time_in_zone_2;
    DataObject *tile_heat_time_in_zone_3;
    DataObject *tile_heat_time_in_zone_4;
    DataObject *coreTemperature;
    DataObject *autoVirtualShiftingCruise;
    DataObject *autoVirtualShiftingClimb;
    DataObject *autoVirtualShiftingSprint;
    DataObject *powerAvg;
    DataObject *hrv;
    DataObject *blackScreen;

  private:
    static homeform *m_singleton;
    // the wheel circumference question was shown in this session (it stays pending until answered)
    bool m_wahooWheelQuestionShown = false;
    void setTileNames();
    struct ChartableTile {
        DataObject *tile;
        QString metric;
    };
    QList<ChartableTile> chartableTiles() const;
    void updateTileCharts();
    // The name of a tile in tile_sizes and tile_averages_hidden: that of tile_*_enabled
    QString tileSizeName(QObject *tile) const;
    void updateTileSizes();
    void updateTileAverages();
    void updateGearsDrawing();
    void updateResistanceDrawing();
    void updateResistanceLevel();
    void setHrZoneTileNames(bool individualMode);
    bool fillTiles(QList<QObject *> &list, bool all);
    void addTile(QList<QObject *> &list, DataObject *tile, const QString &enabledKey, const QString &orderKey);
    // the enabled and order keys of each tile sortTiles() has met
    QHash<QObject *, QPair<QString, QString>> m_tileKeys;
    TemplateInfoSenderBuilder *userTemplateManager = nullptr;
    TemplateInfoSenderBuilder *innerTemplateManager = nullptr;
    double m_requiredSpeedTargetAverageKmh = 10.0;
    int m_requiredSpeedTargetDurationMinutes = 60;
    double m_requiredSpeedTargetAverageKmh2 = 10.0;
    int m_requiredSpeedTargetDurationMinutes2 = 60;
    double m_requiredSpeedTargetAverageKmh3 = 10.0;
    int m_requiredSpeedTargetDurationMinutes3 = 60;
    QList<QObject *> dataList;
    QList<SessionLine> Session;

    // The workout under way is written every minute (workout-current.dat). Found at the next start, it was cut off:
    // it becomes workout-unfinished.dat until the user answers. On Windows the names have the computer in them
    static QString currentWorkoutFile();
    static QString unfinishedWorkoutFile();
    // replaces: a file to remove once the snapshot is written
    void storeWorkoutSnapshot(Qt::ConnectionType connection, const QString &replaces = QString(),
                              const QString &equipmentName = QString());
    void discardWorkoutSnapshot(Qt::ConnectionType connection);
    void checkUnfinishedWorkout();
    bool saveWorkoutToHistory(const WorkoutSnapshot &workout, QString *filename = nullptr);
    bool saveUnfinishedWorkout();
    // equipmentName: from deviceConnected(), the driver learns its own name only after that signal
    void resumeUnfinishedWorkout(const QString &equipmentName);
    void setUnfinishedWorkoutRequested(bool value);
    // The unfinished workout had a training program, and nothing else takes its place: no program the user opened
    // meanwhile, no Peloton class under way, which sends its own
    bool unfinishedProgramGoesOn() const;
    // where the program goes on: the step and its target, or the place on the route. Empty without a program
    QString unfinishedProgramText() const;
    void resumeTrainingProgram();
    WorkoutSnapshot m_unfinishedWorkout;
    bool m_unfinishedWorkoutRequested = false;
    // "Continue" answered, the equipment is not connected yet
    bool m_resumeWhenConnected = false;
    // continued and not started yet: the totals stay as they were (bluetoothdevice::holdResumedWorkout)
    bool m_resumeHeld = false;
    QPointer<bluetoothdevice> m_resumedDevice;
    // the workout recorded while the question is still open: the totals at its first second with data
    QMap<QString, double> m_sessionBaseline;
    bool m_sessionHasData = false;
    // continued, nothing recorded yet: the next line of Session gets SessionLine::afterInterruption
    bool m_nextLineAfterInterruption = false;
    // seconds with data of Session when it was last saved: nothing recorded since, nothing to continue
    int m_savedSeconds = 0;
    // the Peloton class of the continued workout: the handler of this run knows nothing of it
    QString m_resumedPelotonRideId;
    QString m_resumedPelotonUrl;

    QQmlApplicationEngine *engine;
    trainprogram *trainProgram = nullptr;
    QPointer<trainprogram> m_resumedProgram; // the program of the unfinished workout
    bool resumedProgramGoesOn() const {
        return m_resumedProgram && m_resumedProgram == trainProgram && !trainProgram->rows.isEmpty() && !stopped;
    }
    // the GPX opened last: the equipment connected after that gets the route for the map in trainProgramSignals()
    QString gpxRouteFile;
    trainprogram *previewTrainProgram = nullptr;
    QString backupFitFileName =
        QStringLiteral("QZ-backup-") +
        QDateTime::currentDateTime().toString().replace(QStringLiteral(":"), QStringLiteral("_")) +
        QStringLiteral(".fit");

    int m_topBarHeight = 120;
    QString m_info = QStringLiteral("Connecting...");
    // set: info() is "<device> found" for this device, m_info is not used
    QString m_infoFoundDevice;
    bool m_labelHelp = true;
    bool m_workoutButtonsReady = false;
    // last device found by the Bluetooth search, shown by bluetoothSearchStatus() until the equipment is connected
    QString lastFoundDevice;
    bool m_generalPopupVisible = false;
    bool m_pelotonPopupVisible = false;
    bool m_LicensePopupVisible = false;
    bool m_MapsVisible = false;
    bool m_VideoIconVisible = false;
    bool m_VideoVisible = false;
    bool m_ChartFooterVisible = false;
    bool m_ChartIconVisible = false;
    bool m_ChartTreadmillMode = false;
    int m_VideoPosition = 0;
    double m_VideoRate = 1;
    QOAuth2AuthorizationCodeFlow *strava = nullptr;
    QNetworkAccessManager *manager = nullptr;
    QOAuthHttpServerReplyHandler *stravaReplyHandler = nullptr;
    GarminConnect *garminConnect = nullptr;

    // Intervals.icu OAuth and upload
    QOAuth2AuthorizationCodeFlow *intervalsicu = nullptr;
    QNetworkAccessManager *intervalsicuManager = nullptr;
    QOAuthHttpServerReplyHandler *intervalsicuReplyHandler = nullptr;
    QNetworkReply *replyIntervalsICU = nullptr;
    QString intervalsicuAthleteId;
    QString intervalsicuAuthCode;

    bool paused = false;
    bool stopped = false;
    bool lapTrigger = false;

    // Automatic Virtual Shifting variables
    QDateTime automaticShiftingGearUpStartTime = QDateTime::currentDateTime();
    QDateTime automaticShiftingGearDownStartTime = QDateTime::currentDateTime();

    // Timer jitter detection variables (same logic as trainprogram::scheduler)
    QDateTime lastUpdateCall = QDateTime::currentDateTime();

    // Android notification: live line instead of "QZ is running" (machine, state, time, values)
    void updateAndroidNotification(QSettings &settings);
    QDateTime androidNotificationLastPost;
    QString androidNotificationLastTitle;
    QString androidNotificationLastText;
    QString androidNotificationLastChip; // the Live Update chip text last posted, empty without one
    QString androidLiveUpdateChipText(bluetoothdevice *device, const QString &metric, bool miles);
    int androidNotificationElapsedSeen = -1;
    QDateTime androidNotificationElapsedChanged; // when the workout time last moved

    // Watch heart-rate wake/sleep (Android, QZ watch app)
    bool wearHeartUsed = false;
    bool watchAwake = false;
    bool watchWorkoutStarted = false; // independent of the HR sleep state
    QDateTime watchLastWake;
    QDateTime watchActiveAt; // last time the equipment moved or Start was pressed
    void setWatchAwake(bool awake, bool start = false);
    bool watchAutoSleep() const;
    void startWearHeart(const QString &beltName);
    bool watchLongBreak(const QDateTime &now) const;
    void watchHeartTick();
    qint64 currentUpdateJitter = 0;

    peloton *pelotonHandler = nullptr;
    bool m_pelotonAskStart = false;
    QString m_pelotonProvider = "";
    QVariantList m_pendingToasts;
    // the toasts the voice of TTS already said (onToastRequested): not announced a second time
    QStringList m_toastsSaidByTts;
    bool m_stravaUploadRequested = false;
    bool m_garminMfaRequested = false;
    bool m_garminWorkoutPromptRequested = false;
    bool m_garminFtpPromptRequested = false;
    bool m_clipboardWorkoutPromptRequested = false;
    bool m_clipboardWorkoutDeletePromptRequested = false;
    bool m_echelonBridgeSwitchPromptRequested = false;
    bool m_echelonEnablePromptRequested = false;
    bool m_androidNotificationPromptRequested = false;
    bool m_androidNotificationPromptPending = false;
    bool m_modernOfferRequested = false;
    QVariantList m_heartRateSensorSuggestions;
    QVariantMap m_consoleTypeHint;
    QVariantList m_currentSetup;
    bool m_currentSetupShown = false;
    CurrentSetup::Snapshot currentSetupSnapshot();
    void updateCurrentSetup();
    void trackEquipmentConnection();
    static QList<CurrentSetup::Device> loadPreviousDevices();
    void savePreviousDevices();
    QList<CurrentSetup::Device> m_previousDevices = loadPreviousDevices(); // the last used first
    QSet<QString> m_savedDevices; // already there with the date of today
    static QString lastMachineFile();
    LastMachine m_lastMachine{lastMachineFile()};
    void saveConnectedDevices();
    QSet<QString> m_ftmsHintsClosed; // names: closed with Not now, the search would offer them again
    QTimer m_ftmsNoDataTimer;
    int m_ftmsNoDataSeconds = 0;
    bool m_ftmsHintHome = true;
    // a driver found the setting for the machine by itself, and it works after a restart: the messages already asked,
    // and with one of them nothing else to ask about the machine
    QStringList m_restartsToApply;
    void ftmsNoDataCheck();
    bool offerMachineWorksHint();
    bool openSupportEmail(const QString &subject, QString body, const QString &attachmentPath);
    QString supportLogAttachment(QString &body);
    bool m_heartRateSensorOfferOnTap = false;
    QVariantMap m_machineHeartRateOffer;
    QString m_machineHeartRateOfferSensor;
    bool m_machineHeartRateOfferFound = false; // connected but silent, not "not found"
    int m_machineHeartRateOfferHeart = 0;
    quint64 m_machineHeartRateOfferSequence = 0; // of the heart rate metric when the bar appeared
    QString machineHeartRateOfferText(int heart) const;
    void withdrawMachineHeartRateOffer(const QString &reason);
    void updateMachineHeartRateOffer();
    QSet<QString> heartRateSensorsDismissed; // addresses
    QString m_garminWorkoutPromptName = QStringLiteral("");
    QString m_garminWorkoutPromptDate = QStringLiteral("");
    QString m_garminWorkoutPromptFile = QStringLiteral("");
    QString m_garminFtpPromptMessage = QStringLiteral("");
    int m_pendingGarminCyclingFtp = 0;
    int m_pendingGarminRunningFtp = 0;
    QString m_pendingGarminCyclingFtpCreateTime = QStringLiteral("");
    QString m_pendingGarminRunningFtpCreateTime = QStringLiteral("");
    QString m_clipboardWorkoutPromptName = QStringLiteral("");
    QString m_clipboardWorkoutPromptFile = QStringLiteral("");
    QString m_activeClipboardWorkoutFile = QStringLiteral("");
    QByteArray m_lastClipboardWorkoutHash;
    QStringList m_pendingGarminWorkoutPromptFiles;
    QStringList m_pendingGarminWorkoutPromptNames;
    QStringList m_pendingGarminWorkoutPromptDates;
    FitDatabaseProcessor *fitProcessor = nullptr;
    // queues .fit files that already sit in the fit folder for the history database
    void importFitFilesToHistory(const QStringList &files);
    // path of a history database this install can open; sets m_historyDatabaseIsNew
    QString historyDatabasePath();
    // folder import through the Android folder grant; without a saved grant it opens the
    // picker only when allowPicker is set, and returns false otherwise
    bool startFitFolderImport(bool allowPicker);
    void offerHistoryRecovery();
    void maybeOfferHistoryRecovery();
    bool startFolderRestore(bool allowPicker);
    static bool qzFolderHasLockedFiles();
    static int restoredFileCount(const QString &paths);
    void recoverFolderRestoreCopies();
    void updateQzFolderGrantSaved();
    int historyWorkoutCount();
    QString m_historyDatabasePath;
    bool m_historyDatabaseIsNew = false;
    bool m_historyRecoveryChecked = false;
    bool m_historyRecoveryPending = false;
    bool m_historyPageOpened = false;
    // automatic import after a new database: no toast when nothing new was found
    bool m_fitImportQuiet = false;
    bool m_fitImportRunning = false;
    int m_fitImportDone = 0;
    int m_fitImportTotal = 0;
    bool m_fitImportAdding = false;
    // one attempt per run: a restore that finds nothing must not repeat on every visit
    bool m_folderRestoreTried = false;
    // restore through a saved grant, true while it runs: no toast when nothing was restored,
    // and no question on request meanwhile
    bool m_folderRestoreQuiet = false;
    int m_folderRestoreDone = 0;
    int m_folderRestoreTotal = 0;
    bool m_qzFolderGrantSaved = false;
    bool m_qzFolderRestorable = false;
    WorkoutModel *workoutModel = nullptr;
    int m_pelotonLoginState = -1;
    QTimer m_pelotonAutoStart; // a class that starts by itself after its intro
    int m_pzpLoginState = -1;
    int m_zwiftLoginState = -1;
    QString stravaPelotonActivityName;
    QString stravaPelotonInstructorName;
    QString stravaWorkoutName = "";
    QUrl movieFileName;
    FIT_SPORT stravaPelotonWorkoutType = FIT_SPORT_INVALID;
    QString activityDescription;
    QString pelotonAskedName = QStringLiteral("");
    QString pelotonAskedInstructor = QStringLiteral("");
    QString pelotonAbortedName = QStringLiteral("");
    QString pelotonAbortedInstructor = QStringLiteral("");

    QString lastFitFileSaved = QLatin1String("");
    QString lastTrainProgramFileSaved = QLatin1String("");

    // Perceived exertion (RPE, 0-10) and feel (0-100) entered in the post-workout popup; -1 means not set
    int m_workoutRpe = -1;
    int m_workoutFeel = -1;

    QList<QString> chartImagesFilenames;
    bool mailSent = false;
    // the threads that send the email of a workout, null once they are done
    QList<QPointer<QThread>> m_mailThreads;
    void removeOldWorkoutImages();

    bool m_autoresistance = true;
    // the rider answered "Apply" once: resistance tiles work with Auto Resistance off until it is toggled
    // (setAutoResistance)
    bool m_resistanceTilesWithoutAutoResistance = false;
    bool m_stopRequested = false;
    bool m_startRequested = false;
    bool m_overridePower = false;
    bool m_overridePowerWarned = false;
    bool m_targetPowerReleaseVisible = false;
    void setTargetPowerReleaseVisible(bool value);
    // sets the bike's override state from the T.Power(W) loop condition; true while the loop runs
    bool updateTargetPowerOverride(bike *device);
    void clearTargetPowerOverride();
    bool m_nativeShortcutCaptureSuspended = false;

    QTimer *timer;
    QTimer *backupTimer;
    QTimer *automaticShiftingTimer;
    QTimer *clipboardWorkoutTimer = nullptr;

    // HR PID controller state - tracks when training program changes speed to prevent race conditions
    QDateTime lastTrainingProgramSpeedChange = QDateTime::fromMSecsSinceEpoch(0);

    // FIT backup threading
    QThread *fitBackupThread;
    FitBackupWriter *fitBackupWriter;

    QString strava_code;
    QOAuth2AuthorizationCodeFlow *strava_connect();
    void strava_refreshtoken();
    QNetworkReply *replyStrava;
    QAbstractOAuth::ModifyParametersFunction buildModifyParametersFunction(const QUrl &clientIdentifier,
                                                                           const QUrl &clientIdentifierSharedKey);
    bool strava_upload_file(const QByteArray &data, const QString &remotename);
    QString stravaAuthUrl;
    bool stravaAuthWebVisible;

    // Intervals.icu methods
    QOAuth2AuthorizationCodeFlow *intervalsicu_connect();
    void intervalsicu_refreshtoken();
    bool intervalsicu_upload_file(const QByteArray &data, const QString &remotename);
    void intervalsicu_download_todays_workout();
    void intervalsicu_download_workout_completed(QNetworkReply *reply);
    QString intervalsicuAuthUrl;
    bool intervalsicuAuthWebVisible;

    static quint64 cryptoKeySettingsProfiles();

    static QString copyAndroidContentsURI(QUrl file, QString subfolder);
    static QString getFileNameFromContentUri(const QString &uriString);

    int16_t fanOverride = 0;
    const float powerJog = 5.0;
    const int32_t resistanceOffsetJog = 1;

    void update();
    void refreshRequiredSpeedTile();
    void ten_hz();
    void checkClipboardForWorkout();
    double heartRateMax();
    bool adjustTreadmillPidHeartRate(bool increaseLoad, double minSpeed, double maxSpeed,
                                     const QString &reason);
    void backup();
    bool getDevice();
    bool getLap();
    void Start_inner(bool send_event_to_device);

    void speak(const QString &text);
    QTextToSpeech m_speech;
    QString m_speechLanguage; // the language of the translation the voice was chosen for, empty = not yet
    int tts_summary_count = 0;

#if defined(Q_OS_WIN) || (defined(Q_OS_MAC) && !defined(Q_OS_IOS)) || (defined(Q_OS_ANDROID) && defined(LICENSE))
    QTimer tLicense;
    QNetworkAccessManager *mgr = nullptr;
    void licenseRequest();
#endif

    QGeoPath gpx_preview;
    PathController pathController;
    bool videoMustBeReset = true;

    bool floating_open = false;

#ifdef Q_OS_IOS
    lockscreen *h = nullptr;
#endif
    bool m_locationServices = true;

#ifndef Q_OS_IOS
    QMdnsEngine::Browser *iphone_browser = nullptr;
    QMdnsEngine::Resolver *iphone_resolver = nullptr;
    QMdnsEngine::Server iphone_server;
    QMdnsEngine::Cache iphone_cache;
    QTcpSocket *iphone_socket = nullptr;
    QMdnsEngine::Service iphone_service;
    QHostAddress iphone_address;
#endif

  public slots:
    void aboutToQuit();
    void saveSettings(const QUrl &filename);
    static void loadSettings(const QUrl &filename);
    void deleteSettings(const QUrl &filename);
    void restoreSettings();
    void syncTreadmillStateFromDevice(bool running);
    void saveProfile(QString profilename);
    void restart();
    bool pelotonAskStart() { return m_pelotonAskStart; }
    void changeRowerPaceLevel(int delta);
    void Minus(const QString &);
    void Plus(const QString &);
    void trainprogram_open_clicked(const QUrl &fileName);
    void trainprogram_autostart_requested();
    void handleOAuthCallbackUrl(const QString &callbackUrl);
    void handleAndroidDocumentPicked(int requestCode, const QString &uriString);

  private slots:
    void Start();
    void Stop();
    void StopFromTrainProgram(bool paused);
    void StartRequested();
    void StopRequested();
    void Lap();
    void LargeButton(const QString &);
    void volumeDown();
    void volumeUp();
    void keyMediaPrevious();
    void keyMediaNext();
    void floatingOpen();
    void floatingRestyle();
    void openFloatingWindowBrowser();
    void deviceFound(const QString &name);
    void heartRateSensorFound(const QString &name, const QString &address, int rssi, bool onTap);
    void consoleTypeHintFound(int hint, const QString &deviceName);
    void deviceConnected(QBluetoothDeviceInfo b);
    void ftmsAccessoryConnected(smartspin2k *d);    
    void trainprogram_open_other_folder(const QUrl &fileName);
    void gpx_open_other_folder(const QUrl &fileName);
    void profile_open_clicked(const QUrl &fileName);
    void trainprogram_preview(const QUrl &fileName);
    void gpxpreview_open_clicked(const QUrl &fileName);
    void fitfile_preview_clicked(const QUrl &fileName);
    void trainprogram_zwo_loaded(const QString &comp);
    void gpx_open_clicked(const QUrl &fileName);
    void gpx_save_clicked();
    void fit_save_clicked();
    void saveSessionAsTrainingProgram();
    void strava_connect_clicked();
    void trainProgramSignals();
    void onTrainingProgramSpeedChanged(double speed);
    void refresh_bluetooth_devices_clicked();
    void onStravaGranted();
    void onStravaAuthorizeWithBrowser(const QUrl &url);
    void replyDataReceived(const QByteArray &v);
    void onSslErrors(QNetworkReply *reply, const QList<QSslError> &error);
    void networkRequestFinished(QNetworkReply *reply);
    void callbackReceived(const QVariantMap &values);
    void writeFileCompleted();
    void errorOccurredUploadStrava(QNetworkReply::NetworkError code);
    // Intervals.icu slots
    void intervalsicu_connect_clicked();
    void intervalsicu_upload_file_prepare();
    void intervalsicu_download_todays_workout_clicked();
    void onIntervalsICUGranted();
    void onIntervalsICUAuthorizeWithBrowser(const QUrl &url);
    void replyDataReceivedIntervalsICU(const QByteArray &v);
    void callbackReceivedIntervalsICU(const QVariantMap &values);
    void writeFileCompletedIntervalsICU();
    void errorOccurredUploadIntervalsICU(QNetworkReply::NetworkError code);
    void pelotonWorkoutStarted(const QString &name, const QString &instructor);
    void pelotonWorkoutChanged(const QString &name, const QString &instructor);
    void pelotonLoginState(bool ok);
    void zwiftLoginState(bool ok);
    void pzpLoginState(bool ok);
    void peloton_start_workout();
    void peloton_abort_workout();
    void smtpError(SmtpClient::SmtpError e);
    void setActivityDescription(QString newdesc);
    void chartSaved(QString fileName);
    void sortTilesTimeout();
    void gearUp();
    void gearDown();
    void externalControllerGearUp();
    void externalControllerGearDown();
    void speedPlus();
    void speedMinus();
    void inclinationPlus();
    void inclinationMinus();
    void changeTimestamp(QTime source, QTime actual);
    void pelotonOffset_Plus();
    void pelotonOffset_Minus();
    int pelotonOffset() { return (trainProgram ? trainProgram->offsetElapsedTime() : 0); }
    void bluetoothDeviceConnected(bluetoothdevice *b);
    void bluetoothDeviceDisconnected();
    void onToastRequested(QString message);
    void onTrainingProgramIntervalTransition();
    void strava_upload_file_prepare();
    void garmin_upload_file_prepare();
    void garmin_download_todays_workout();
    void handleRestoreDefaultWheelDiameter();
    void StartFromDevice();  // Called when physical start button pressed on hardware
    void PauseFromDevice();  // Called when physical pause button pressed on hardware
    void StopFromDevice();   // Called when physical stop button pressed on hardware

#if defined(Q_OS_WIN) || (defined(Q_OS_MAC) && !defined(Q_OS_IOS)) || (defined(Q_OS_ANDROID) && defined(LICENSE))
    void licenseReply(QNetworkReply *reply);
    void licenseTimeout();
#endif

    void toggleAutoResistance() { setAutoResistance(!autoResistance()); }

  signals:

    // Emitted (main thread) when the user closes the native modal workout editor.
    void nativeWorkoutEditorClosed();
    void changeOfdevice();
    // sortTiles() set a new list of tiles (appModel)
    void tilesSorted();
    void changeOflap();
    // a second was recorded, or a new workout cleared the record: metricHistory() has new values
    void workoutHistoryChanged();
    void workoutGoalChanged();
    void androidDocumentPicked(QString kind, QUrl localUrl);
    // setAppLanguage() applied a new language
    void appLanguageChanged();
    // a chart page (ChartJsTest.qml, PreviewChart.qml) spread a chart over the page or put it back
    void chartFullscreenChanged(bool fullscreen);
    // a new history database was started and the workouts of a previous install may be
    // hidden in the QZ folder: QML asks whether to look for them (importFitFolder())
    void historyRecoveryOfferRequested();
    // files of a previous install are hidden in the QZ folder: QML asks whether to look for
    // them (restoreFolderFiles())
    void folderRestoreOfferRequested();
    // a restore changed the folders: the lists read them again
    void folderFilesRestored();
    // gpx_open_clicked(): a GPX route is loaded; started - it already runs, otherwise it waits for Start
    void gpxRouteOpened(bool started);
    // wahooWheelQuestionPending(): QML asks whether QZ may write the wheel circumference of the trainer
    void wahooWheelQuestionRequested();
    // wahooWheelAnswer(): the value of wahoo_without_wheel_diameter after the answer, for the QML Settings copies
    void wahooWheelAnswered(bool withoutWheelDiameter);
    void fitImportRunningChanged();
    void fitImportProgressChanged();
    void folderRestoreProgressChanged();
    void qzFolderGrantSavedChanged();
    void signalChanged(QString value);
    void startTextChanged(QString value);
    void startIconChanged(QString value);
    void startColorChanged(QString value);
    void stopTextChanged(QString value);
    void workoutStateChanged();
    void stopIconChanged(QString value);
    void stopColorChanged(QString value);
    void infoChanged(QString value);
    void topBarHeightChanged(int value);
    void bluetoothDevicesChanged(QStringList value);
    void tile_orderChanged(QStringList value);
    void changeLabelHelp(bool value);
    void changePelotonAskStart(bool value);
    void changePelotonProvider(QString value);
    void toastAdded();
    void restartToApplyRequested(QString message);
    void fitshowBikeQuestionRequested();
    void fitshowRowerQuestionRequested();
    void stravaUploadRequestedChanged(bool value);
    void garminMfaRequestedChanged(bool value);
    void garminWorkoutPromptRequestedChanged(bool value);
    void garminWorkoutPromptNameChanged(QString value);
    void garminWorkoutPromptDateChanged(QString value);
    void garminFtpPromptRequestedChanged(bool value);
    void garminFtpPromptMessageChanged(QString value);
    void clipboardWorkoutPromptRequestedChanged(bool value);
    void clipboardWorkoutPromptNameChanged(QString value);
    void clipboardWorkoutDeletePromptRequestedChanged(bool value);
    void echelonBridgeSwitchPromptRequestedChanged(bool value);
    void echelonEnablePromptRequestedChanged(bool value);
    void androidNotificationPromptRequestedChanged(bool value);
    void modernOfferRequestedChanged(bool value);
    void unfinishedWorkoutRequestedChanged();
    void heartRateSensorSuggestionsChanged();
    void machineHeartRateOfferChanged();
    void consoleTypeHintChanged();
    void currentSetupChanged();
    // The bar's answer saved in QSettings from here: a QML page open meanwhile (settings, wizard) holds its own
    // Settings copy of these keys, which does not read QSettings again, so it takes the new value from these
    void heartRateSensorChosenFromOffer(const QString &name);
    // the same for the size of the floating window (saveFloatingSize), in dp
    void floatingSizeSaved(int widthDp, int heightDp);
    void heartRateSensorOfferTurnedOff();
    // the same for Don't ask again of the console type bar (console_type_hint_dismissed, the new list)
    void consoleTypeHintDismissedSaved(const QString &dismissed);
    void ftmsHintDeviceSaved(const QString &name);
    void targetPowerReleaseVisibleChanged(bool value);
    void generalPopupVisibleChanged(bool value);
    void pelotonPopupVisibleChanged(bool value);
    void licensePopupVisibleChanged(bool value);
    void videoIconVisibleChanged(bool value);
    void videoVisibleChanged(bool value);
    void videoPositionChanged(int value);
    void videoPathChanged(QUrl value);
    void videoRateChanged(double value);
    void floatingWindowOpenChanged(bool value);
    void chartIconVisibleChanged(bool value);
    void chartFooterVisibleChanged(bool value);
    void chartTreadmillModeChanged(bool value);
    void manualCscBikeResistanceAdjusted(resistance_t resistance);
    // the Black screen tile was pressed: main.qml shows the black layer over QZ
    void blackScreenRequested();
    // the workout was stopped or the train program reached its end: main.qml removes the black layer
    void blackScreenDismissRequested();
    void currentSpeedChanged(double value);
    void mapsVisibleChanged(bool value);
    void autoResistanceChanged(bool value);
    void pelotonLoginChanged(int ok);    
    void pzpLoginChanged(int ok);
    void zwiftLoginChanged(int ok);
    void userProfileChanged();
    void profileNameChanged();
    void workoutNameChanged(QString name);
    void workoutStartDateChanged(QString name);
    void instructorNameChanged(QString name);
    void startRequestedChanged(bool value);
    void stopRequestedChanged(bool value);
    // a new workout is about to clear the data of the stopped one, whoever starts it (QZ, the console, a web page)
    void newWorkoutStarting();
    // QZ is closed on a PC: the pages are still there, and so is the machine
    void quitting();
    void trainingProgramIntervalSoundRequested();
    void sensorConnectedSoundRequested();

    void previewWorkoutPointsChanged(int value);
    void previewWorkoutDescriptionChanged(QString value);
    void previewWorkoutTagsChanged(QString value);

    void previewFitFile(const QString &filename, const QString &result, const QString &workoutName);

    void stravaAuthUrlChanged(QString value);
    void stravaWebVisibleChanged(bool value);
    void pelotonAuthUrlChanged(QString value);
    void pelotonWebVisibleChanged(bool value);
    void intervalsicuAuthUrlChanged(QString value);
    void intervalsicuWebVisibleChanged(bool value);

    void restoreDefaultWheelDiameter();

    void workoutEventStateChanged(bluetoothdevice::WORKOUT_EVENT_STATE state);

    void heartRate(uint8_t heart);
};

#endif // HOMEFORM_H
