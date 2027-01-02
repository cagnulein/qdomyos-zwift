#include <gtest/gtest.h>

#include <cstring>
#include <functional>
#include <string>

#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QPointer>
#include <QSslSocket>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrlQuery>

#include "Tools/testsettings.h"
#include "bluetooth.h"
#include "discoveryoptions.h"
#include "homeform.h"
#include "peloton.h"
#include "qzsettings.h"
#include "simplecrypt.h"

// The start of QZ with a saved Peloton login. The requests go to a proxy of the test, which takes the connection and
// says nothing, as a network without the internet does; nothing leaves the computer.

namespace {

class SilentProxy {
  public:
    SilentProxy() : previous(QNetworkProxy::applicationProxy()) {
        server.listen(QHostAddress::LocalHost);
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this]() {
            while (QTcpSocket *socket = server.nextPendingConnection()) {
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket]() {
                    const QString request = QString::fromLatin1(socket->readAll());
                    requests += request;
                    if (refuse && request.contains(QStringLiteral("auth.onepeloton.com"))) {
                        socket->write("HTTP/1.1 502 Bad Gateway\r\nContent-Length: 0\r\n\r\n");
                    }
                    if (request.contains(QStringLiteral("auth.onepeloton.com"))) {
                        waiting.append(socket);
                    }
                });
            }
        });
        QNetworkProxy::setApplicationProxy(
            QNetworkProxy(QNetworkProxy::HttpProxy, QStringLiteral("127.0.0.1"), server.serverPort()));
    }
    ~SilentProxy() { QNetworkProxy::setApplicationProxy(previous); }

    bool asked(const char *host) const { return requests.contains(QString::fromLatin1(host)); }
    // the answer for the token requests that are waiting and for the next ones: an error
    void answerWithAnError() {
        refuse = true;
        for (const QPointer<QTcpSocket> &socket : qAsConst(waiting)) {
            if (socket) {
                socket->write("HTTP/1.1 502 Bad Gateway\r\nContent-Length: 0\r\n\r\n");
            }
        }
    }

  private:
    QNetworkProxy previous;
    QTcpServer server;
    QString requests;
    QList<QPointer<QTcpSocket>> waiting;
    bool refuse = false;
};

// The real transfer timeout of Qt, only shorter than the one QZ asks for
class ShortTimeout : public QNetworkAccessManager {
  public:
    ShortTimeout(QObject *parent, QList<int> &asked) : QNetworkAccessManager(parent), asked(asked) {}
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &request, QIODevice *data) override {
        QNetworkRequest shorter(request);
        if (request.transferTimeout() > 0) {
            asked.append(request.transferTimeout());
            shorter.setTransferTimeout(1000);
        }
        return QNetworkAccessManager::createRequest(op, shorter, data);
    }

  private:
    QList<int> &asked;
};

bool waitFor(const std::function<bool()> &ready, int ms = 5000) {
    QElapsedTimer timer;
    timer.start();
    while (!ready() && timer.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    return ready();
}

class PelotonStart : public ::testing::Test {
  protected:
    PelotonStart() : settings(QStringLiteral("Roberto Viola"), QStringLiteral("PelotonStartTest")) {}
    void SetUp() override {
        if (!QSslSocket::supportsSsl()) {
            GTEST_SKIP() << "no TLS library: Qt fails such a request without asking the network";
        }
        settings.activate();
        settings.qsettings.clear();
        settings.qsettings.setValue(QZSettings::peloton_refreshtoken, QStringLiteral("saved-refresh"));
        settings.qsettings.setValue(QZSettings::peloton_accesstoken, QStringLiteral("saved-access"));
        settings.qsettings.sync();
    }
    void TearDown() override {
        settings.qsettings.clear();
        settings.deactivate();
    }
    TestSettings settings;
};

} // namespace

TEST_F(PelotonStart, DoesNotWaitForAServerThatIsSilent) {
    SilentProxy proxy;
    QElapsedTimer timer;
    timer.start();
    peloton handler(nullptr);
    EXPECT_LT(timer.elapsed(), 2000);

    // the refresh is asked for, and the login waits for its answer
    EXPECT_TRUE(waitFor([&]() { return proxy.asked("auth.onepeloton.com"); }));
    EXPECT_FALSE(waitFor([&]() { return proxy.asked("api-3p.onepeloton.com"); }, 300));

    // without a new token it goes on with the saved one
    proxy.answerWithAnError();
    EXPECT_TRUE(waitFor([&]() { return proxy.asked("api-3p.onepeloton.com"); }));
}

TEST_F(PelotonStart, ALogoutDropsTheRefreshOnItsWay) {
    SilentProxy proxy;
    peloton handler(nullptr);
    ASSERT_TRUE(waitFor([&]() { return proxy.asked("auth.onepeloton.com"); }));

    handler.peloton_logout();
    // a token in the settings again: a refresh that is not dropped would go on with it
    settings.qsettings.setValue(QZSettings::peloton_accesstoken, QStringLiteral("another-access"));
    settings.qsettings.sync();
    proxy.answerWithAnError();
    EXPECT_FALSE(waitFor([&]() { return proxy.asked("api-3p.onepeloton.com"); }, 500));
}

TEST_F(PelotonStart, WithoutALoginNothingIsAsked) {
    settings.qsettings.clear();
    settings.qsettings.sync();
    SilentProxy proxy;
    peloton handler(nullptr);
    EXPECT_FALSE(waitFor([&]() { return proxy.asked("onepeloton.com"); }, 300));
}

// The time without an answer ends the wait: the real transfer timeout of Qt, only shorter than the 30 seconds of QZ
TEST_F(PelotonStart, TheTransferTimeoutGoesOnWithTheSavedToken) {
    SilentProxy proxy;
    QList<int> asked;
    peloton handler(nullptr, nullptr, [&asked](QObject *parent) { return new ShortTimeout(parent, asked); });
    ASSERT_TRUE(waitFor([&]() { return proxy.asked("auth.onepeloton.com"); }));
    EXPECT_FALSE(proxy.asked("api-3p.onepeloton.com"));
    EXPECT_TRUE(waitFor([&]() { return proxy.asked("api-3p.onepeloton.com"); }));
    EXPECT_EQ(QList<int>{30000}, asked);
}

// The code of the browser, and a server that takes the connection and says nothing
TEST_F(PelotonStart, ALoginByHandDoesNotWaitForAServerThatIsSilent) {
    settings.qsettings.clear();
    settings.qsettings.sync();
    SilentProxy proxy;
    QList<int> asked;
    QList<QNetworkReply::NetworkError> ended;
    peloton handler(nullptr, nullptr, [&](QObject *parent) {
        QNetworkAccessManager *manager = new ShortTimeout(parent, asked);
        QObject::connect(manager, &QNetworkAccessManager::finished,
                         [&ended](QNetworkReply *reply) { ended.append(reply->error()); });
        return manager;
    });
    // without the change the call returns only when the answer is there: this one ends the test then
    QTimer::singleShot(3000, &handler, [&proxy]() { proxy.answerWithAnError(); });
    handler.handleOAuthCallbackUrl(QUrl(QStringLiteral("https://www.qzfitness.com/peloton/callback?code=1234")));
    EXPECT_TRUE(ended.isEmpty()) << "the call waited for the end of the request";
    EXPECT_TRUE(waitFor([&]() { return proxy.asked("auth.onepeloton.com"); }));
    EXPECT_TRUE(waitFor([&]() { return !ended.isEmpty(); }, 2500));
    EXPECT_EQ(QList<int>{30000}, asked);
    ASSERT_EQ(1, ended.size());
    EXPECT_NE(QNetworkReply::NoError, ended.first());
    EXPECT_FALSE(proxy.asked("api-3p.onepeloton.com"));
}

// The login with answers. No network at all: the test answers each request when it wants, a request that QZ has dropped too

namespace {

class FakeReply : public QNetworkReply {
  public:
    FakeReply(QNetworkAccessManager::Operation op, const QNetworkRequest &request, QObject *parent)
        : QNetworkReply(parent) {
        setOperation(op);
        setRequest(request);
        setUrl(request.url());
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);
    }
    void answer(const QByteArray &body) {
        data = body;
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, 200);
        setFinished(true);
        emit finished();
    }
    void fail() {
        setError(QNetworkReply::TimeoutError, QStringLiteral("no answer"));
        setFinished(true);
        emit finished();
    }
    void abort() override {}
    qint64 bytesAvailable() const override { return data.size() + QNetworkReply::bytesAvailable(); }

  protected:
    qint64 readData(char *to, qint64 max) override {
        const qint64 size = qMin(max, qint64(data.size()));
        memcpy(to, data.constData(), size_t(size));
        data.remove(0, int(size));
        return size;
    }

  private:
    QByteArray data;
};

std::string plain(const QString &text) { return text.toUtf8().constData(); }

struct Request {
    QString path;
    std::string token; // of the Authorization header
    QUrlQuery body;
    QPointer<FakeReply> reply;
};

class FakeNetwork : public QNetworkAccessManager {
  public:
    FakeNetwork(QObject *parent, QList<Request> &requests) : QNetworkAccessManager(parent), requests(requests) {}
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &request, QIODevice *data) override {
        FakeReply *reply = new FakeReply(op, request, this);
        Request r;
        r.path = request.url().path();
        r.token = request.rawHeader("Authorization").mid(int(strlen("Bearer "))).constData();
        if (data) {
            r.body = QUrlQuery(QString::fromLatin1(data->readAll()));
        }
        r.reply = reply;
        requests.append(r);
        return reply;
    }

  private:
    QList<Request> &requests;
};

const char *const TOKEN = "/oauth/token";
const char *const ME = "/api/v1/me";
const char *const WORKOUTS = "/api/v1/user/workouts";

class PelotonLogin : public ::testing::Test {
  protected:
    PelotonLogin() : settings(QStringLiteral("Roberto Viola"), QStringLiteral("PelotonLoginTest")) {}
    void SetUp() override {
        settings.activate();
        settings.qsettings.clear();
        saveTokens("a", "access-a", "refresh-a");
        saveTokens("b", "access-b", "refresh-b");
        choose("a");
    }
    void TearDown() override {
        handler.reset();
        settings.qsettings.clear();
        settings.deactivate();
    }

    void start(bluetooth *bl = nullptr) {
        handler.reset(new peloton(bl, nullptr, [this](QObject *parent) { return new FakeNetwork(parent, requests); }));
        QObject::connect(handler.data(), &peloton::loginState, [this](bool ok) { logins.append(ok); });
        QObject::connect(handler.data(), &peloton::workoutStarted, [this]() { ++started; });
    }
    void saveTokens(const char *user, const char *access, const char *refresh) {
        QSettings s;
        s.setValue(QZSettings::peloton_accesstoken + "_" + user, QString::fromLatin1(access));
        s.setValue(QZSettings::peloton_refreshtoken + "_" + user, QString::fromLatin1(refresh));
    }
    // when the saved access token came
    void saveAge(const char *user, int minutes) {
        QSettings().setValue(QZSettings::peloton_expires + "_" + user,
                             QDateTime::currentDateTime().addSecs(-60 * minutes));
    }
    void choose(const char *user) { QSettings().setValue(QZSettings::peloton_current_user_id, QString::fromLatin1(user)); }
    // what loading the settings of another profile does
    void switchTo(const char *user) {
        choose(user);
        handler->onUserProfileChanged();
    }
    std::string current() { return text(QZSettings::peloton_current_user_id); }
    std::string access(const char *user) { return text(QZSettings::peloton_accesstoken + "_" + user); }
    std::string refresh(const char *user) { return text(QZSettings::peloton_refreshtoken + "_" + user); }
    static std::string text(const QString &key) { return plain(QSettings().value(key).toString()); }

    // the requests to a path so far
    int count(const char *path) const {
        int n = 0;
        for (const Request &r : requests) {
            if (r.path == QLatin1String(path)) {
                ++n;
            }
        }
        return n;
    }
    // the last request to a path. A copy: an answer makes new requests
    Request last(const char *path) const {
        for (int i = requests.size() - 1; i >= 0; --i) {
            if (requests.at(i).path == QLatin1String(path)) {
                return requests.at(i);
            }
        }
        ADD_FAILURE() << "never asked: " << path;
        return Request();
    }
    static std::string sentToken(const Request &r) {
        return plain(r.body.queryItemValue(QStringLiteral("refresh_token")));
    }
    static void answer(const Request &r, const QJsonObject &json) {
        if (r.reply) {
            r.reply->answer(QJsonDocument(json).toJson());
        }
    }
    static QJsonObject tokens(const char *access, const char *refresh) {
        return {{"access_token", access}, {"refresh_token", refresh}};
    }
    static QJsonObject me(const char *user) { return {{"id", user}, {"username", user}, {"total_workouts", 3}}; }
    static QJsonObject workouts(const char *id, const char *status) {
        return {{"data", QJsonArray{QJsonObject{{"id", id}, {"status", status}, {"start_time", 1}}}}};
    }
    // the timer of the polling, the only one that runs
    QTimer *polling() const {
        for (QTimer *t : handler->findChildren<QTimer *>(QString(), Qt::FindDirectChildrenOnly)) {
            if (t->isActive()) {
                return t;
            }
        }
        return nullptr;
    }
    void nextPoll() { QMetaObject::invokeMethod(handler.data(), "checkWorkoutStatus", Qt::DirectConnection); }
    // the code of the browser comes back: the request for its tokens, on its way
    Request sendCode(const char *code) {
        const int before = count(TOKEN);
        handler->handleOAuthCallbackUrl(
            QUrl(QStringLiteral("https://www.qzfitness.com/peloton/callback?code=") + QLatin1String(code)));
        EXPECT_EQ(before + 1, count(TOKEN));
        const Request r = last(TOKEN);
        EXPECT_EQ("authorization_code", plain(r.body.queryItemValue(QStringLiteral("grant_type"))));
        EXPECT_EQ(code, plain(r.body.queryItemValue(QStringLiteral("code"))));
        return r;
    }
    void manualLogin(const char *access, const char *refresh) { answer(sendCode("1234"), tokens(access, refresh)); }

    TestSettings settings;
    QList<Request> requests;
    QList<bool> logins;
    int started = 0;
    QScopedPointer<peloton> handler;
};

} // namespace

TEST_F(PelotonLogin, ARefreshIsSavedAndThePollingGoesOnWithIt) {
    start();
    ASSERT_EQ(1, requests.size());
    EXPECT_EQ("refresh-a", sentToken(last(TOKEN)));
    EXPECT_EQ("refresh_token", plain(last(TOKEN).body.queryItemValue(QStringLiteral("grant_type"))));

    answer(last(TOKEN), tokens("access-a2", "refresh-a2"));
    EXPECT_EQ("access-a2", access("a"));
    EXPECT_EQ("refresh-a2", refresh("a"));
    EXPECT_EQ("access-b", access("b"));
    EXPECT_EQ("refresh-b", refresh("b"));
    ASSERT_EQ(1, count(ME));
    EXPECT_EQ("access-a2", last(ME).token);

    answer(last(ME), me("a"));
    EXPECT_EQ(QList<bool>{true}, logins);
    EXPECT_EQ("a", current());
    EXPECT_EQ("access-a2", access("a"));
    EXPECT_EQ("refresh-a2", refresh("a"));
    ASSERT_EQ(1, count(WORKOUTS));
    EXPECT_EQ("access-a2", last(WORKOUTS).token);

    answer(last(WORKOUTS), workouts("w1", "COMPLETE"));
    ASSERT_NE(nullptr, polling());
    EXPECT_EQ(10000, polling()->interval());
    nextPoll();
    EXPECT_EQ(2, count(WORKOUTS));
    EXPECT_EQ("access-a2", last(WORKOUTS).token);
    EXPECT_EQ(1, count(TOKEN));
    EXPECT_EQ(1, count(ME));

    // the next refresh sends the new token
    saveAge("a", 13 * 60);
    requests.clear();
    start();
    EXPECT_EQ("refresh-a2", sentToken(last(TOKEN)));
}

// Each refresh puts the refresh token at risk: none while the access token is good for 12 hours more
TEST_F(PelotonLogin, AFreshTokenIsNotRefreshed) {
    saveAge("a", 12 * 60 - 1);
    start();
    EXPECT_EQ(0, count(TOKEN));
    ASSERT_EQ(1, count(ME));
    EXPECT_EQ("access-a", last(ME).token);
    answer(last(ME), me("a"));
    EXPECT_EQ(QList<bool>{true}, logins);
    EXPECT_EQ(1, count(WORKOUTS));
    EXPECT_EQ("refresh-a", refresh("a"));

    // the user of another profile has an age of its own
    saveAge("b", 13 * 60);
    switchTo("b");
    EXPECT_EQ("refresh-b", sentToken(last(TOKEN)));
    switchTo("a");
    EXPECT_EQ(1, count(TOKEN));
    EXPECT_EQ("access-a", last(ME).token);
}

// A profile is saved once and loaded for months: its tokens are older than the ones of the device
TEST_F(PelotonLogin, AProfileDoesNotBringOldTokens) {
    saveAge("a", 60);
    QTemporaryDir dir;
    const QString name = dir.filePath(QStringLiteral("profile.qzs"));
    {
        const quint64 key = 1234;
        QSettings().setValue(QZSettings::cryptoKeySettingsProfiles, key);
        SimpleCrypt crypt;
        crypt.setKey(key);
        QSettings file(name, QSettings::IniFormat);
        file.setValue(QZSettings::peloton_current_user_id, "a");
        file.setValue(QZSettings::peloton_accesstoken + "_a", crypt.encryptToString(QStringLiteral("access-of-the-file")));
        file.setValue(QZSettings::peloton_expires + "_a", QDateTime::currentDateTime().addDays(-30));
        // a user this device does not know
        file.setValue(QZSettings::peloton_accesstoken + "_c", crypt.encryptToString(QStringLiteral("access-c")));
        file.setValue(QZSettings::peloton_expires + "_c", QDateTime::currentDateTime().addSecs(-3600));
        // the token without a user, of old versions, is the one of the file
        file.setValue(QZSettings::peloton_accesstoken, crypt.encryptToString(QString()));
    }
    QSettings().setValue(QZSettings::peloton_accesstoken, QStringLiteral("access-without-a-user"));
    start();
    answer(last(ME), me("a"));
    homeform::loadSettings(QUrl::fromLocalFile(name));
    handler->onUserProfileChanged();
    EXPECT_EQ("access-a", access("a"));
    EXPECT_EQ("", text(QZSettings::peloton_accesstoken));
    EXPECT_EQ(0, count(TOKEN));
    EXPECT_EQ(2, count(ME));
    EXPECT_EQ("access-a", last(ME).token);

    EXPECT_EQ("access-c", access("c"));
    switchTo("c");
    EXPECT_EQ(0, count(TOKEN));
    EXPECT_EQ("access-c", last(ME).token);
}

TEST_F(PelotonLogin, AnOldTokenIsRefreshed) {
    // in minutes: half used, a clock that was set back since, and a time that is not known
    for (const int age : {12 * 60 + 1, -60, 0}) {
        SCOPED_TRACE(age);
        requests.clear();
        SetUp();
        if (age) {
            saveAge("a", age);
        }
        start();
        EXPECT_EQ(1, count(TOKEN));
        EXPECT_EQ(0, count(ME));
    }
}

TEST_F(PelotonLogin, AfterARefreshTheNextStartDoesNotAskAgain) {
    start();
    answer(last(TOKEN), tokens("access-a2", "refresh-a2"));
    answer(last(ME), me("a"));
    requests.clear();
    start();
    EXPECT_EQ(0, count(TOKEN));
    EXPECT_EQ("access-a2", last(ME).token);
}

TEST_F(PelotonLogin, ARefusedFreshTokenIsRefreshedOnce) {
    const QJsonObject refused{{"status", 401}, {"message", "Invalid or expired access token"}};
    for (const bool works : {true, false}) {
        SCOPED_TRACE(works);
        requests.clear();
        logins.clear();
        SetUp();
        saveAge("a", 60);
        start();
        answer(last(ME), refused);
        ASSERT_EQ(1, count(TOKEN));
        EXPECT_EQ("refresh-a", sentToken(last(TOKEN)));
        EXPECT_TRUE(logins.isEmpty());
        if (works) {
            answer(last(TOKEN), tokens("access-a2", "refresh-a2"));
            ASSERT_EQ(2, count(ME));
            EXPECT_EQ("access-a2", last(ME).token);
            answer(last(ME), me("a"));
            EXPECT_EQ("refresh-a2", refresh("a"));
        } else {
            last(TOKEN).reply->fail();
            ASSERT_EQ(2, count(ME));
            answer(last(ME), refused);
            EXPECT_EQ("refresh-a", refresh("a"));
        }
        EXPECT_EQ(QList<bool>{works}, logins);
        EXPECT_EQ(1, count(TOKEN));
        EXPECT_EQ(2, count(ME));
    }
}

// A QZ that runs for more than a day: the polling gets no list any more, and the login is made again
TEST_F(PelotonLogin, ATokenThatExpiresDuringThePollingIsRefreshed) {
    const QJsonObject refused{{"status", 401}, {"message", "Invalid or expired access token"}};
    saveAge("a", 60);
    start();
    answer(last(ME), me("a"));
    answer(last(WORKOUTS), refused);
    nextPoll();
    ASSERT_EQ(2, count(ME));
    answer(last(ME), refused);
    ASSERT_EQ(1, count(TOKEN));
    answer(last(TOKEN), tokens("access-a2", "refresh-a2"));
    EXPECT_EQ("access-a2", last(ME).token);
    answer(last(ME), me("a"));
    EXPECT_EQ("access-a2", last(WORKOUTS).token);

    // and the day after
    answer(last(WORKOUTS), refused);
    nextPoll();
    answer(last(ME), refused);
    ASSERT_EQ(2, count(TOKEN));
    EXPECT_EQ("refresh-a2", sentToken(last(TOKEN)));
}

// QZ starts before the network is there: the refresh token is still good
TEST_F(PelotonLogin, AnOldTokenIsRefreshedWhenTheNetworkComesBack) {
    saveAge("a", 30 * 60);
    start();
    last(TOKEN).reply->fail();
    last(ME).reply->answer("");
    // what the timer of 5 seconds does
    QMetaObject::invokeMethod(handler.data(), "startEngine", Qt::DirectConnection);
    ASSERT_EQ(2, count(ME));
    answer(last(ME), QJsonObject{{"status", 401}});
    ASSERT_EQ(2, count(TOKEN));
    EXPECT_EQ("refresh-a", sentToken(last(TOKEN)));
    answer(last(TOKEN), tokens("access-a2", "refresh-a2"));
    answer(last(ME), me("a"));
    EXPECT_EQ(QList<bool>{true}, logins);
}

TEST_F(PelotonLogin, ARefusedLoginByHandDoesNotRefreshTheUserBefore) {
    saveAge("a", 60);
    start();
    manualLogin("access-new", "refresh-new");
    const int before = count(TOKEN);
    answer(last(ME), QJsonObject{{"status", 401}});
    EXPECT_EQ(before, count(TOKEN));
    EXPECT_EQ(QList<bool>{false}, logins);
    EXPECT_EQ("refresh-a", refresh("a"));
}

TEST_F(PelotonLogin, AFailedRefreshOfOneUserDoesNotStopTheOneOfAnother) {
    saveAge("b", 60);
    start();
    last(TOKEN).reply->fail();
    switchTo("b");
    answer(last(ME), QJsonObject{{"status", 401}});
    ASSERT_EQ(2, count(TOKEN));
    EXPECT_EQ("refresh-b", sentToken(last(TOKEN)));
}

TEST_F(PelotonLogin, WithoutAnAccessTokenItIsRefreshed) {
    saveTokens("a", "", "refresh-a");
    saveAge("a", 60);
    start();
    EXPECT_EQ(1, count(TOKEN));
}

TEST_F(PelotonLogin, AFailedRefreshKeepsTheSavedTokens) {
    start();
    last(TOKEN).reply->fail();
    EXPECT_EQ("access-a", access("a"));
    EXPECT_EQ("refresh-a", refresh("a"));
    ASSERT_EQ(1, count(ME));
    EXPECT_EQ("access-a", last(ME).token);
}

TEST_F(PelotonLogin, AnAnswerWithoutTokensKeepsTheSavedOnes) {
    start();
    last(TOKEN).reply->answer("<html>");
    EXPECT_EQ("access-a", access("a"));
    EXPECT_EQ("refresh-a", refresh("a"));
    EXPECT_EQ("access-a", last(ME).token);
}

TEST_F(PelotonLogin, AProfileChangedDuringTheRefresh) {
    for (const bool firstUserFirst : {true, false}) {
        SCOPED_TRACE(firstUserFirst);
        requests.clear();
        SetUp();
        start();
        const Request ofA = last(TOKEN);
        switchTo("b");
        ASSERT_EQ(2, count(TOKEN));
        const Request ofB = last(TOKEN);
        EXPECT_EQ("refresh-b", sentToken(ofB));

        if (firstUserFirst) {
            answer(ofA, tokens("access-a2", "refresh-a2"));
            EXPECT_EQ(0, count(ME)) << "the login of b waits for its own refresh";
        }
        answer(ofB, tokens("access-b2", "refresh-b2"));
        if (!firstUserFirst) {
            answer(ofA, tokens("access-a2", "refresh-a2"));
        }
        ASSERT_EQ(1, count(ME));
        EXPECT_EQ("access-b2", last(ME).token);
        answer(last(ME), me("b"));
        EXPECT_EQ("access-b2", last(WORKOUTS).token);

        EXPECT_EQ("b", current());
        EXPECT_EQ("access-a2", access("a"));
        EXPECT_EQ("refresh-a2", refresh("a"));
        EXPECT_EQ("access-b2", access("b"));
        EXPECT_EQ("refresh-b2", refresh("b"));
    }
}

// The token of a refresh is good for one request: the one on its way is not sent again
TEST_F(PelotonLogin, BackToTheUserWhoseRefreshIsOnItsWay) {
    start();
    const Request ofA = last(TOKEN);
    switchTo("b");
    switchTo("a");
    EXPECT_EQ(2, count(TOKEN));

    answer(last(TOKEN), tokens("access-b2", "refresh-b2"));
    EXPECT_EQ("access-b2", access("b"));
    EXPECT_EQ(0, count(ME));
    answer(ofA, tokens("access-a2", "refresh-a2"));
    ASSERT_EQ(1, count(ME));
    EXPECT_EQ("access-a2", last(ME).token);
}

TEST_F(PelotonLogin, AProfileChangedDuringTheLogin) {
    start();
    answer(last(TOKEN), tokens("access-a2", "refresh-a2"));
    const Request meOfA = last(ME);
    switchTo("b");
    answer(meOfA, me("a"));

    EXPECT_EQ("b", current());
    EXPECT_TRUE(logins.isEmpty());
    EXPECT_EQ(0, count(WORKOUTS));
    EXPECT_EQ("access-a2", access("a"));
    EXPECT_EQ("refresh-a2", refresh("a"));
    EXPECT_EQ("access-b", access("b"));

    EXPECT_EQ("refresh-b", sentToken(last(TOKEN)));
    last(TOKEN).reply->fail();
    EXPECT_EQ(2, count(ME));
    EXPECT_EQ("access-b", last(ME).token) << "not the token of the user before";
    answer(last(ME), me("b"));
    EXPECT_EQ(QList<bool>{true}, logins);
    EXPECT_EQ("access-b", access("b"));
}

TEST_F(PelotonLogin, AProfileChangedDuringThePolling) {
    start();
    answer(last(TOKEN), tokens("access-a2", "refresh-a2"));
    answer(last(ME), me("a"));
    const Request listOfA = last(WORKOUTS);
    switchTo("b");
    answer(listOfA, workouts("w1", "COMPLETE"));
    EXPECT_EQ(nullptr, polling());

    answer(last(TOKEN), tokens("access-b2", "refresh-b2"));
    answer(last(ME), me("b"));
    EXPECT_EQ(2, count(WORKOUTS));
    EXPECT_EQ("access-b2", last(WORKOUTS).token);
}

TEST_F(PelotonLogin, AManualLoginDuringTheRefresh) {
    for (const bool lateAfterTheLogin : {true, false}) {
        SCOPED_TRACE(lateAfterTheLogin);
        requests.clear();
        logins.clear();
        SetUp();
        start();
        const Request late = last(TOKEN);
        manualLogin("access-new", "refresh-new");
        ASSERT_EQ(1, count(ME));
        EXPECT_EQ("access-new", last(ME).token);

        if (!lateAfterTheLogin) {
            answer(late, tokens("access-old", "refresh-old"));
        }
        answer(last(ME), me("a"));
        if (lateAfterTheLogin) {
            answer(late, tokens("access-old", "refresh-old"));
        }
        EXPECT_EQ("access-new", access("a"));
        EXPECT_EQ("refresh-new", refresh("a"));
        EXPECT_EQ(QList<bool>{true}, logins);
        EXPECT_EQ(1, count(ME));
        ASSERT_EQ(1, count(WORKOUTS));
        EXPECT_EQ("access-new", last(WORKOUTS).token);
    }
}

// The settings of a profile bring an old access token of the same user
TEST_F(PelotonLogin, AProfileChangedAfterAManualLoginDuringTheRefresh) {
    start();
    const Request late = last(TOKEN);
    manualLogin("access-new", "refresh-new");
    answer(last(ME), me("a"));
    saveTokens("a", "access-of-the-file", "refresh-new");
    saveAge("a", 20 * 60);
    switchTo("a");
    const int before = count(TOKEN);
    answer(late, tokens("access-old", "refresh-old"));
    ASSERT_EQ(before + 1, count(TOKEN));
    EXPECT_EQ("refresh-new", sentToken(last(TOKEN)));
    answer(last(TOKEN), tokens("access-new2", "refresh-new2"));
    EXPECT_EQ("access-new2", last(ME).token);
    EXPECT_EQ("refresh-new2", refresh("a"));
}

TEST_F(PelotonLogin, AManualLoginReplacesTheOneOnItsWay) {
    start();
    answer(last(TOKEN), tokens("access-a2", "refresh-a2"));
    const Request before = last(ME);
    manualLogin("access-c", "refresh-c");
    answer(before, me("a"));
    EXPECT_TRUE(logins.isEmpty());
    answer(last(ME), me("c"));
    EXPECT_EQ("c", current());
    EXPECT_EQ("access-c", access("c"));
    EXPECT_EQ("access-a2", access("a"));
    EXPECT_EQ(1, count(WORKOUTS));
}

TEST_F(PelotonLogin, ASecondCodeReplacesTheFirst) {
    start();
    const Request first = sendCode("first");
    const Request second = sendCode("second");
    answer(first, tokens("access-1", "refresh-1"));
    EXPECT_EQ(0, count(ME));
    answer(second, tokens("access-2", "refresh-2"));
    ASSERT_EQ(1, count(ME));
    EXPECT_EQ("access-2", last(ME).token);
    answer(last(ME), me("a"));
    EXPECT_EQ("access-2", access("a"));
    EXPECT_EQ("refresh-2", refresh("a"));
}

TEST_F(PelotonLogin, AFailedCodeKeepsTheSavedTokensAndTheNextOneWorks) {
    start();
    sendCode("1234").reply->fail();
    EXPECT_EQ(0, count(ME));
    EXPECT_EQ("access-a", access("a"));
    EXPECT_EQ("refresh-a", refresh("a"));
    sendCode("1234").reply->answer("<html>");
    EXPECT_EQ(0, count(ME));
    manualLogin("access-new", "refresh-new");
    ASSERT_EQ(1, count(ME));
    EXPECT_EQ("access-new", last(ME).token);
}

TEST_F(PelotonLogin, ALogoutWhileTheCodeIsOnItsWay) {
    start();
    const Request late = sendCode("1234");
    handler->peloton_logout();
    answer(late, tokens("access-new", "refresh-new"));
    EXPECT_EQ(0, count(ME));
    EXPECT_EQ("", current());
    EXPECT_EQ("", access("a"));
    // and a login after it works
    manualLogin("access-c", "refresh-c");
    answer(last(ME), me("c"));
    EXPECT_EQ("c", current());
    EXPECT_EQ("access-c", access("c"));
}

TEST_F(PelotonLogin, ALogoutDuringTheRefresh) {
    start();
    const Request late = last(TOKEN);
    handler->peloton_logout();
    answer(late, tokens("access-old", "refresh-old"));
    EXPECT_EQ("", current());
    EXPECT_EQ("", access("a"));
    EXPECT_EQ("", refresh("a"));
    EXPECT_EQ("", text(QZSettings::peloton_accesstoken));
    EXPECT_EQ("", text(QZSettings::peloton_refreshtoken));
    EXPECT_EQ("access-b", access("b"));
    EXPECT_EQ(0, count(ME));
}

TEST_F(PelotonLogin, ALogoutDuringTheLogin) {
    start();
    answer(last(TOKEN), tokens("access-a2", "refresh-a2"));
    const Request late = last(ME);
    handler->peloton_logout();
    answer(late, me("a"));
    EXPECT_EQ("", current());
    EXPECT_EQ("", access("a"));
    EXPECT_TRUE(logins.isEmpty());
    EXPECT_EQ(0, count(WORKOUTS));
    EXPECT_EQ(nullptr, polling());
}

// A class in progress is given to homeform once, however late the refresh is and whatever the login does meanwhile
TEST_F(PelotonLogin, AClassInProgressStartsOnce) {
    QSettings s;
    s.setValue(QZSettings::virtual_device_enabled, false);
    s.setValue(QZSettings::virtual_device_bluetooth, false);
    s.setValue(QZSettings::dircon_yes, false);
    s.setValue(QZSettings::applewatch_fakedevice, true);
    discoveryoptions options;
    options.startDiscovery = false;
    options.logs = false;
    bluetooth bt(options);
    bt.onHomeformReady();
    ASSERT_TRUE(waitFor([&]() { return bt.device() != nullptr; }));

    const auto poll = [this]() { answer(last(WORKOUTS), workouts("w1", "IN_PROGRESS")); };
    const QJsonObject workout{{"ride", QJsonObject{{"title", "Ride"},
                                                    {"id", "r1"},
                                                    {"instructor_id", "i1"},
                                                    {"fitness_discipline", "cycling"},
                                                    {"duration", 600}}}};
    const QJsonObject range{{"upper", 50}, {"lower", 40}};
    const QJsonObject ride{
        {"instructor_cues", QJsonArray{QJsonObject{{"offsets", QJsonObject{{"start", 60}, {"end", 659}}},
                                                   {"resistance_range", range},
                                                   {"cadence_range", range}}}}};

    start(&bt);
    EXPECT_EQ(0, started);
    answer(last(TOKEN), tokens("access-a2", "refresh-a2"));
    answer(last(ME), me("a"));
    poll();
    answer(last("/api/v1/workout/w1/summary"), QJsonObject{{"id", "w1"}});
    answer(last("/api/v1/workout/w1"), workout);
    const Request dropped = last("/api/v1/instructor/i1");

    // the settings of a profile with the same Peloton user are loaded before the class is complete
    saveAge("a", 13 * 60);
    switchTo("a");
    answer(dropped, QJsonObject{{"name", "Anna"}});
    EXPECT_EQ(0, started);
    answer(last(TOKEN), tokens("access-a3", "refresh-a3"));
    answer(last(ME), me("a"));
    poll();
    answer(last("/api/v1/workout/w1/summary"), QJsonObject{{"id", "w1"}});
    answer(last("/api/v1/workout/w1"), workout);
    answer(last("/api/v1/instructor/i1"), QJsonObject{{"name", "Anna"}});
    answer(last("/api/v1/ride/r1/details"), ride);
    EXPECT_EQ(1, started);

    // and again when it is under way
    nextPoll();
    poll();
    saveAge("a", 13 * 60);
    switchTo("a");
    answer(last(TOKEN), tokens("access-a4", "refresh-a4"));
    answer(last(ME), me("a"));
    poll();
    EXPECT_EQ(1, started);
    EXPECT_EQ(2, count("/api/v1/workout/w1/summary"));

    handler.reset();
    bt.restart();
}

// Otherwise homeform asks before the class takes the place of the training program
TEST(PelotonAutoStart, NotOverTheProgramOfAnUnfinishedWorkout) {
    EXPECT_TRUE(homeform::pelotonStartsByItself(true, 1000, 1000, false));
    EXPECT_TRUE(homeform::pelotonStartsByItself(true, 1000, 1179, false));
    EXPECT_TRUE(homeform::pelotonStartsByItself(true, 1179, 1000, false));
    EXPECT_FALSE(homeform::pelotonStartsByItself(true, 1000, 1180, false)) << "found too late";
    EXPECT_FALSE(homeform::pelotonStartsByItself(true, 1000, 1000, true));
    EXPECT_FALSE(homeform::pelotonStartsByItself(false, 1000, 1000, false));
    EXPECT_FALSE(homeform::pelotonStartsByItself(false, 1000, 1000, true));
}
