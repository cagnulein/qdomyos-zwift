#include <gtest/gtest.h>

#include <functional>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QNetworkProxy>
#include <QPointer>
#include <QSslSocket>
#include <QTcpServer>
#include <QTcpSocket>

#include "Tools/testsettings.h"
#include "peloton.h"
#include "qzsettings.h"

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
