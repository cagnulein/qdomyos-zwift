#ifndef PELOTON_H
#define PELOTON_H

#include "bluetooth.h"
#include "OAuth2.h"
#include "powerzonepack.h"
#include "trainprogram.h"
#include <QAbstractOAuth2>
#include <QDesktopServices>
#include <QHttpMultiPart>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QOAuth2AuthorizationCodeFlow>
#include <QOAuthHttpServerReplyHandler>
#include <QObject>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>

#include <QSettings>

#include <QStringList>

#include <QMap>
#include <QTimer>
#include <QUrlQuery>

#include <functional>

#include "filedownloader.h"
#include "homefitnessbuddy.h"

// Include secret.h if it exists
#if __has_include("secret.h")
#include "secret.h"
#endif

// Warn only if PELOTON_SECRET_KEY is not defined
#ifndef PELOTON_SECRET_KEY
#if defined(WIN32)
#pragma message("DEFINE PELOTON_SECRET_KEY!!!")
#else
#warning "DEFINE PELOTON_SECRET_KEY!!!"
#endif
#endif

#define PELOTON_CLIENT_ID_S STRINGIFY(PELOTON_SECRET_KEY)

class peloton : public QObject {

    Q_OBJECT
  public:
    // network makes the managers of the requests: a test gives its own, without the internet
    typedef std::function<QNetworkAccessManager *(QObject *parent)> networkFactory;
    explicit peloton(bluetooth *bl, QObject *parent = nullptr, const networkFactory &network = networkFactory());
    QList<trainrow> trainrows;
    static int rowingLevelStep(int level, int delta);
    static void applyRowingPace(trainrow &row, double slowSpeed, double fastSpeed);
    bool updateRowingLevel(QList<trainrow> &rows, int level);

    enum _PELOTON_API { peloton_api = 0, powerzonepack_api = 1, homefitnessbuddy_api = 2, no_metrics = 3 };

    _PELOTON_API currentApi() { return current_api; }

    QString user_id;
    QString current_workout_id = QLatin1String("");
    QString current_workout_name = QLatin1String("");
    QString current_workout_status = QLatin1String("");
    QString current_workout_type = QLatin1String("");
    QString current_instructor_id = QLatin1String("");
    QString current_instructor_name = QLatin1String("");
    QString current_ride_id = QLatin1String("");
    QStringList current_spotify_tracks;
    QString current_image_url = QLatin1String("");
    fileDownloader *current_image_downloaded = nullptr;
    void downloadImage();
    QDateTime current_original_air_time;
    int current_pedaling_duration = 0;
    qint64 start_time = 0;

    // OAuth
    QString pelotonAuthUrl;
    bool pelotonAuthWebVisible;

    void setTestMode(bool test);

    int getIntroOffset();
    bool isWorkoutInProgress() {
        return current_workout_status.contains(QStringLiteral("IN_PROGRESS"), Qt::CaseInsensitive);
    }
    QString getPelotonWorkoutUrl();
    static QStringList spotifyTracksFromRide(const QJsonObject &ride);

    // Helper function to determine if workout is walking-based
    bool isWalkingWorkout() const {
        // Check if it's a walking discipline or a walking bootcamp
        return current_workout_type == "walking" ||
               (current_workout_type == "circuit" &&
                (current_workout_name.contains("Walk", Qt::CaseInsensitive) ||
                 current_workout_name.contains("Walking", Qt::CaseInsensitive)));
    }

  private:
    _PELOTON_API current_api = peloton_api;
    const int peloton_workout_second_resolution = 1;
    int workout_retry_count = 0;
    bool peloton_credentials_wrong = false;
    bool needsReauth = false;
    // a login that is refused again after a refresh does not ask for another one
    bool refreshTried = false;
    QNetworkAccessManager *mgr = nullptr;

    QJsonDocument current_workout;
    QJsonDocument current_workout_summary;
    QJsonDocument workout;
    QJsonDocument instructor;
    QJsonDocument performance;

    QTimer *timer;

    bluetooth *bluetoothManager = nullptr;
    powerzonepack *PZP = nullptr;
    homefitnessbuddy *HFB = nullptr;

    int total_workout;
    void getWorkoutList(int num);
    void getSummary(const QString &workout);
    void getWorkout(const QString &workout);
    void getInstructor(const QString &instructor_id);
    void getRide(const QString &ride_id);
    void getPerformance(const QString &workout);

    bool testMode = false;

    //OAuth
    QOAuth2AuthorizationCodeFlow *pelotonOAuth = nullptr;
    QNetworkAccessManager *manager = nullptr;
    QOAuthHttpServerReplyHandler *pelotonReplyHandler = nullptr;
    QString peloton_code;    
    QString pelotonPendingState;
    QTcpServer *pelotonDesktopRelayServer = nullptr;
    QOAuth2AuthorizationCodeFlow *peloton_connect();
    void peloton_refreshtoken();
    bool savedTokenIsFresh(const QString &userId);
    void requestNewToken();
    void refreshtoken_onfinish(QNetworkReply *reply, const QString &userId, const QString &sentRefreshToken);
    void startWithSavedToken();
    void startLogin();
    void cancelRequests();
    QNetworkAccessManager *newNetwork();
    networkFactory network;
    // The refreshes on their way, by user: a user has one at a time, the token of a refresh is good for one request
    QMap<QString, QNetworkReply *> refreshReplies;
    // The one the login waits for. The others only save the new tokens of their user
    QNetworkReply *loginRefresh = nullptr;
    // From the class found in the workout list to workoutStarted()
    bool loadingWorkout = false;
    QNetworkReply *replyPeloton;
    QAbstractOAuth::ModifyParametersFunction buildModifyParametersFunction(const QUrl &clientIdentifier,
                                                                           const QUrl &clientIdentifierSharedKey);
    void exchangeAuthorizationCode(const QString &code);
    void authorizationCode_onfinish(QNetworkReply *reply);
    // The login by hand that waits for its tokens. Deleted with manager when another one starts
    QPointer<QNetworkReply> codeReply;
    bool isAcceptedCallbackUrl(const QUrl &url) const;
    void completeOAuthLogin();
#if !defined(Q_OS_ANDROID)
    bool ensureDesktopRelayServer();
    void stopDesktopRelayServer();
    void handleDesktopRelayConnection();
    void handleDesktopRelaySocketReadyRead();
#endif
    // Save token with user-specific suffix
    QString getPelotonSettingKey(const QString& baseKey, const QString& userId) {
        if (userId.isEmpty()) {
            qDebug() << "ERROR: userid is empty!";
            return baseKey; // If no user ID, use the default key
        }
        return baseKey + "_" + userId;
    }
    void savePelotonTokenForUser(const QString& baseKey, const QVariant& value, const QString& userId) {
        QSettings settings;
        settings.setValue(getPelotonSettingKey(baseKey, userId), value);
    }
    QVariant getPelotonTokenForUser(const QString& baseKey, const QString& userId, const QVariant& defaultValue = "") {
        QSettings settings;
        return settings.value(getPelotonSettingKey(baseKey, userId), defaultValue).toString();
    }
    QString tempAccessToken = QStringLiteral("");
    QString tempRefreshToken = QStringLiteral("");
    QDateTime tempExpiresAt;

    // rowers
    double rowerpaceToSpeed(double pace);
    typedef struct _peloton_rower_pace_intensities_level {
        QString display_name;
        double fast_pace;
        double slow_pace;
        QString slug;
    }_peloton_rower_pace_intensities_level;

    typedef struct _peloton_rower_pace_intensities {
        QString display_name;
        int value;
        _peloton_rower_pace_intensities_level levels[10];
    } _peloton_rower_pace_intensities;

    _peloton_rower_pace_intensities rower_pace[5];
    int rower_pace_offset = 0;

    typedef struct _peloton_treadmill_pace_intensities_level {
        QString display_name;
        double fast_pace;
        double slow_pace;
        double speed;  // Average of fast_pace and slow_pace
        QString slug;
    }_peloton_treadmill_pace_intensities_level;

    typedef struct _peloton_treadmill_pace_intensities {
        QString display_name;
        int value;
        _peloton_treadmill_pace_intensities_level levels[10];
    } _peloton_treadmill_pace_intensities;

    _peloton_treadmill_pace_intensities treadmill_pace[7];
    _peloton_treadmill_pace_intensities walking_pace[5];

    int first_target_metrics_start_offset = 60;

  public slots:
    void peloton_connect_clicked();
    void onUserProfileChanged();
    void peloton_logout();
    void handleOAuthCallbackUrl(const QUrl &url);

  private slots:
    void login_onfinish(QNetworkReply *reply);
    void workoutlist_onfinish(QNetworkReply *reply);
    void summary_onfinish(QNetworkReply *reply);
    void workout_onfinish(QNetworkReply *reply);
    void instructor_onfinish(QNetworkReply *reply);
    void ride_onfinish(QNetworkReply *reply);
    void performance_onfinish(QNetworkReply *reply);
    void pzp_trainrows(QList<trainrow> *list);
    void hfb_trainrows(QList<trainrow> *list);
    void pzp_loginState(bool ok);

    // OAuth
    void onPelotonGranted();
    void onPelotonAuthorizeWithBrowser(const QUrl &url);
    void replyDataReceived(const QByteArray &v);
    void onSslErrors(QNetworkReply *reply, const QList<QSslError> &error);
    void networkRequestFinished(QNetworkReply *reply);
    void callbackReceived(const QVariantMap &values);

    void startEngine();
    void checkWorkoutStatus();

  signals:
    void loginState(bool ok);
    void pzpLoginState(bool ok);
    void workoutStarted(QString name, QString instructor);
    void workoutChanged(QString name, QString instructor);
    void pelotonAuthUrlChanged(QString value);
    void pelotonWebVisibleChanged(bool value);
};

#endif // PELOTON_H
