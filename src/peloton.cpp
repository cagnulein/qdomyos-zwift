#if __has_include("secret.h")
#include "secret.h"
#else
#if defined(WIN32)
#pragma message("PELOTON API WILL NOT WORK!!!")
#else
#warning "PELOTON API WILL NOT WORK!!!"
#endif
#endif
#include "homeform.h"
#include "peloton.h"
#include "authutils.h"
#include <chrono>
#include <QMetaObject>
#include <QNetworkCookieJar>
#include <QTimer>

using namespace std::chrono_literals;

const bool log_request = true;
static const QString kPelotonRedirectUri = QStringLiteral("https://www.qzfitness.com/peloton/callback");
#if !defined(Q_OS_ANDROID)
static constexpr quint16 kPelotonDesktopRelayPort = 18080;
#endif

QStringList peloton::spotifyTracksFromRide(const QJsonObject &ride) {
    QStringList tracks;
    const QJsonArray songs = ride.value(QStringLiteral("playlist")).toObject().value(QStringLiteral("songs")).toArray();
    for (const QJsonValue &songValue : songs) {
        const QJsonObject song = songValue.toObject();
        const QString title = song.value(QStringLiteral("title")).toString().trimmed();
        if (title.isEmpty()) {
            continue;
        }

        QStringList artists;
        const QJsonArray artistArray = song.value(QStringLiteral("artists")).toArray();
        for (const QJsonValue &artistValue : artistArray) {
            const QString artist = artistValue.toObject().value(QStringLiteral("artist_name")).toString().trimmed();
            if (!artist.isEmpty()) {
                artists.append(artist);
            }
        }

        const QString artistText = artists.join(QStringLiteral(", "));
        const QString searchText = artistText.isEmpty() ? title : title + QStringLiteral(" ") + artistText;
        const QString spotifyUrl = QStringLiteral("https://open.spotify.com/search/") +
                                   QString::fromUtf8(QUrl::toPercentEncoding(searchText));
        tracks.append(artistText.isEmpty() ? QStringLiteral("%1: %2").arg(title, spotifyUrl)
                                           : QStringLiteral("%1 - %2: %3").arg(title, artistText, spotifyUrl));
    }
    return tracks;
}

#define RAWHEADER request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("qdomyos-zwift/") + QCoreApplication::applicationVersion());request.setRawHeader(QByteArray("Authorization"), QByteArray("Bearer ") + (tempAccessToken.isEmpty() ?  getPelotonTokenForUser(QZSettings::peloton_accesstoken, userId, QZSettings::default_peloton_accesstoken).toString().toUtf8() : tempAccessToken.toUtf8()));

peloton::peloton(bluetooth *bl, QObject *parent, const networkFactory &network) : QObject(parent), network(network) {

    QSettings settings;
    bluetoothManager = bl;
    mgr = newNetwork();
    timer = new QTimer(this);

    // only for test purpose
    /*
    current_image_downloaded =
        new fileDownloader(QUrl("https://s3.amazonaws.com/peloton-ride-images/fa50b87ea5c44ce078e28a3030b8865b5dbffb35/"
                                "img_1646099287_a620f71b3d6740718457b21769a7ed46.png"));
    */

    rower_pace_offset = 1;

    rower_pace[0].value = -1;
    rower_pace[0].display_name = QStringLiteral("Recovery");
    rower_pace[0].levels[0].fast_pace = 4.31;
    rower_pace[0].levels[0].slow_pace = 15;
    rower_pace[0].levels[0].display_name = QStringLiteral("Level 1");
    rower_pace[0].levels[0].slug = QStringLiteral("level_1");        
    rower_pace[0].levels[1].fast_pace = 3.58;
    rower_pace[0].levels[1].slow_pace = 15;
    rower_pace[0].levels[1].display_name = QStringLiteral("Level 2");
    rower_pace[0].levels[1].slug = QStringLiteral("level_2");    
    rower_pace[0].levels[2].fast_pace = 3.34;
    rower_pace[0].levels[2].slow_pace = 15;
    rower_pace[0].levels[2].display_name = QStringLiteral("Level 3");
    rower_pace[0].levels[2].slug = QStringLiteral("level_3");        
    rower_pace[0].levels[3].fast_pace = 3.17;
    rower_pace[0].levels[3].slow_pace = 15;
    rower_pace[0].levels[3].display_name = QStringLiteral("Level 4");
    rower_pace[0].levels[3].slug = QStringLiteral("level_4");        
    rower_pace[0].levels[4].fast_pace = 3.03;
    rower_pace[0].levels[4].slow_pace = 15;
    rower_pace[0].levels[4].display_name = QStringLiteral("Level 5");
    rower_pace[0].levels[4].slug = QStringLiteral("level_5");        
    rower_pace[0].levels[5].fast_pace = 2.5;
    rower_pace[0].levels[5].slow_pace = 15;
    rower_pace[0].levels[5].display_name = QStringLiteral("Level 6");
    rower_pace[0].levels[5].slug = QStringLiteral("level_6");        
    rower_pace[0].levels[6].fast_pace = 2.38;
    rower_pace[0].levels[6].slow_pace = 15;
    rower_pace[0].levels[6].display_name = QStringLiteral("Level 7");
    rower_pace[0].levels[6].slug = QStringLiteral("level_7");        
    rower_pace[0].levels[7].fast_pace = 2.28;
    rower_pace[0].levels[7].slow_pace = 15;
    rower_pace[0].levels[7].display_name = QStringLiteral("Level 8");
    rower_pace[0].levels[7].slug = QStringLiteral("level_8");        
    rower_pace[0].levels[8].fast_pace = 2.17;
    rower_pace[0].levels[8].slow_pace = 15;
    rower_pace[0].levels[8].display_name = QStringLiteral("Level 9");
    rower_pace[0].levels[8].slug = QStringLiteral("level_9");        
    rower_pace[0].levels[9].fast_pace = 2.07;
    rower_pace[0].levels[9].slow_pace = 15;
    rower_pace[0].levels[9].display_name = QStringLiteral("Level 10");
    rower_pace[0].levels[9].slug = QStringLiteral("level_10");

    rower_pace[1].value = 0;
    rower_pace[1].display_name = QStringLiteral("Easy");
    rower_pace[1].levels[0].fast_pace = 3.51;
    rower_pace[1].levels[0].slow_pace = 4.31;
    rower_pace[1].levels[0].display_name = QStringLiteral("Level 1");
    rower_pace[1].levels[0].slug = QStringLiteral("level_1");        
    rower_pace[1].levels[1].fast_pace = 3.22;
    rower_pace[1].levels[1].slow_pace = 3.58;
    rower_pace[1].levels[1].display_name = QStringLiteral("Level 2");
    rower_pace[1].levels[1].slug = QStringLiteral("level_2");    
    rower_pace[1].levels[2].fast_pace = 3.02;
    rower_pace[1].levels[2].slow_pace = 3.34;
    rower_pace[1].levels[2].display_name = QStringLiteral("Level 3");
    rower_pace[1].levels[2].slug = QStringLiteral("level_3");        
    rower_pace[1].levels[3].fast_pace = 2.47;
    rower_pace[1].levels[3].slow_pace = 3.17;
    rower_pace[1].levels[3].display_name = QStringLiteral("Level 4");
    rower_pace[1].levels[3].slug = QStringLiteral("level_4");        
    rower_pace[1].levels[4].fast_pace = 2.36;
    rower_pace[1].levels[4].slow_pace = 3.03;
    rower_pace[1].levels[4].display_name = QStringLiteral("Level 5");
    rower_pace[1].levels[4].slug = QStringLiteral("level_5");        
    rower_pace[1].levels[5].fast_pace = 2.24;
    rower_pace[1].levels[5].slow_pace = 2.5;
    rower_pace[1].levels[5].display_name = QStringLiteral("Level 6");
    rower_pace[1].levels[5].slug = QStringLiteral("level_6");        
    rower_pace[1].levels[6].fast_pace = 2.14;
    rower_pace[1].levels[6].slow_pace = 2.38;
    rower_pace[1].levels[6].display_name = QStringLiteral("Level 7");
    rower_pace[1].levels[6].slug = QStringLiteral("level_7");        
    rower_pace[1].levels[7].fast_pace = 2.06;
    rower_pace[1].levels[7].slow_pace = 2.28;
    rower_pace[1].levels[7].display_name = QStringLiteral("Level 8");
    rower_pace[1].levels[7].slug = QStringLiteral("level_8");        
    rower_pace[1].levels[8].fast_pace = 1.56;
    rower_pace[1].levels[8].slow_pace = 2.17;
    rower_pace[1].levels[8].display_name = QStringLiteral("Level 9");
    rower_pace[1].levels[8].slug = QStringLiteral("level_9");        
    rower_pace[1].levels[9].fast_pace = 1.48;
    rower_pace[1].levels[9].slow_pace = 2.07;
    rower_pace[1].levels[9].display_name = QStringLiteral("Level 10");
    rower_pace[1].levels[9].slug = QStringLiteral("level_10");

    rower_pace[2].value = 1;
    rower_pace[2].display_name = QStringLiteral("Moderate");
    rower_pace[2].levels[0].fast_pace = 3.35;
    rower_pace[2].levels[0].slow_pace = 3.51;
    rower_pace[2].levels[0].display_name = QStringLiteral("Level 1");
    rower_pace[2].levels[0].slug = QStringLiteral("level_1");        
    rower_pace[2].levels[1].fast_pace = 3.09;
    rower_pace[2].levels[1].slow_pace = 3.22;
    rower_pace[2].levels[1].display_name = QStringLiteral("Level 2");
    rower_pace[2].levels[1].slug = QStringLiteral("level_2");    
    rower_pace[2].levels[2].fast_pace = 2.5;
    rower_pace[2].levels[2].slow_pace = 3.02;
    rower_pace[2].levels[2].display_name = QStringLiteral("Level 3");
    rower_pace[2].levels[2].slug = QStringLiteral("level_3");        
    rower_pace[2].levels[3].fast_pace = 2.36;
    rower_pace[2].levels[3].slow_pace = 2.47;
    rower_pace[2].levels[3].display_name = QStringLiteral("Level 4");
    rower_pace[2].levels[3].slug = QStringLiteral("level_4");        
    rower_pace[2].levels[4].fast_pace = 2.25;
    rower_pace[2].levels[4].slow_pace = 2.36;
    rower_pace[2].levels[4].display_name = QStringLiteral("Level 5");
    rower_pace[2].levels[4].slug = QStringLiteral("level_5");        
    rower_pace[2].levels[5].fast_pace = 2.15;
    rower_pace[2].levels[5].slow_pace = 2.24;
    rower_pace[2].levels[5].display_name = QStringLiteral("Level 6");
    rower_pace[2].levels[5].slug = QStringLiteral("level_6");        
    rower_pace[2].levels[6].fast_pace = 2.05;
    rower_pace[2].levels[6].slow_pace = 2.14;
    rower_pace[2].levels[6].display_name = QStringLiteral("Level 7");
    rower_pace[2].levels[6].slug = QStringLiteral("level_7");        
    rower_pace[2].levels[7].fast_pace = 1.57;
    rower_pace[2].levels[7].slow_pace = 2.06;
    rower_pace[2].levels[7].display_name = QStringLiteral("Level 8");
    rower_pace[2].levels[7].slug = QStringLiteral("level_8");        
    rower_pace[2].levels[8].fast_pace = 1.49;
    rower_pace[2].levels[8].slow_pace = 1.57;
    rower_pace[2].levels[8].display_name = QStringLiteral("Level 9");
    rower_pace[2].levels[8].slug = QStringLiteral("level_9");        
    rower_pace[2].levels[9].fast_pace = 1.41;
    rower_pace[2].levels[9].slow_pace = 1.48;
    rower_pace[2].levels[9].display_name = QStringLiteral("Level 10");
    rower_pace[2].levels[9].slug = QStringLiteral("level_10");

    rower_pace[3].value = 2;
    rower_pace[3].display_name = QStringLiteral("Challenging");
    rower_pace[3].levels[0].fast_pace = 3.17;
    rower_pace[3].levels[0].slow_pace = 3.35;
    rower_pace[3].levels[0].display_name = QStringLiteral("Level 1");
    rower_pace[3].levels[0].slug = QStringLiteral("level_1");        
    rower_pace[3].levels[1].fast_pace = 2.52;
    rower_pace[3].levels[1].slow_pace = 3.09;
    rower_pace[3].levels[1].display_name = QStringLiteral("Level 2");
    rower_pace[3].levels[1].slug = QStringLiteral("level_2");    
    rower_pace[3].levels[2].fast_pace = 2.35;
    rower_pace[3].levels[2].slow_pace = 2.5;
    rower_pace[3].levels[2].display_name = QStringLiteral("Level 3");
    rower_pace[3].levels[2].slug = QStringLiteral("level_3");        
    rower_pace[3].levels[3].fast_pace = 2.23;
    rower_pace[3].levels[3].slow_pace = 2.36;
    rower_pace[3].levels[3].display_name = QStringLiteral("Level 4");
    rower_pace[3].levels[3].slug = QStringLiteral("level_4");        
    rower_pace[3].levels[4].fast_pace = 2.13;
    rower_pace[3].levels[4].slow_pace = 2.25;
    rower_pace[3].levels[4].display_name = QStringLiteral("Level 5");
    rower_pace[3].levels[4].slug = QStringLiteral("level_5");        
    rower_pace[3].levels[5].fast_pace = 2.03;
    rower_pace[3].levels[5].slow_pace = 2.15;
    rower_pace[3].levels[5].display_name = QStringLiteral("Level 6");
    rower_pace[3].levels[5].slug = QStringLiteral("level_6");        
    rower_pace[3].levels[6].fast_pace = 1.54;
    rower_pace[3].levels[6].slow_pace = 2.05;
    rower_pace[3].levels[6].display_name = QStringLiteral("Level 7");
    rower_pace[3].levels[6].slug = QStringLiteral("level_7");        
    rower_pace[3].levels[7].fast_pace = 1.47;
    rower_pace[3].levels[7].slow_pace = 1.57;
    rower_pace[3].levels[7].display_name = QStringLiteral("Level 8");
    rower_pace[3].levels[7].slug = QStringLiteral("level_8");        
    rower_pace[3].levels[8].fast_pace = 1.4;
    rower_pace[3].levels[8].slow_pace = 1.49;
    rower_pace[3].levels[8].display_name = QStringLiteral("Level 9");
    rower_pace[3].levels[8].slug = QStringLiteral("level_9");        
    rower_pace[3].levels[9].fast_pace = 1.32;
    rower_pace[3].levels[9].slow_pace = 1.41;
    rower_pace[3].levels[9].display_name = QStringLiteral("Level 10");
    rower_pace[3].levels[9].slug = QStringLiteral("level_10");

    rower_pace[4].value = 3;
    rower_pace[4].display_name = QStringLiteral("Max");
    rower_pace[4].levels[0].fast_pace = 3.06;
    rower_pace[4].levels[0].slow_pace = 3.17;
    rower_pace[4].levels[0].display_name = QStringLiteral("Level 1");
    rower_pace[4].levels[0].slug = QStringLiteral("level_1");        
    rower_pace[4].levels[1].fast_pace = 2.42;
    rower_pace[4].levels[1].slow_pace = 2.52;
    rower_pace[4].levels[1].display_name = QStringLiteral("Level 2");
    rower_pace[4].levels[1].slug = QStringLiteral("level_2");    
    rower_pace[4].levels[2].fast_pace = 2.26;
    rower_pace[4].levels[2].slow_pace = 2.35;
    rower_pace[4].levels[2].display_name = QStringLiteral("Level 3");
    rower_pace[4].levels[2].slug = QStringLiteral("level_3");        
    rower_pace[4].levels[3].fast_pace = 2.15;
    rower_pace[4].levels[3].slow_pace = 2.23;
    rower_pace[4].levels[3].display_name = QStringLiteral("Level 4");
    rower_pace[4].levels[3].slug = QStringLiteral("level_4");        
    rower_pace[4].levels[4].fast_pace = 2.05;
    rower_pace[4].levels[4].slow_pace = 2.13;
    rower_pace[4].levels[4].display_name = QStringLiteral("Level 5");
    rower_pace[4].levels[4].slug = QStringLiteral("level_5");        
    rower_pace[4].levels[5].fast_pace = 1.56;
    rower_pace[4].levels[5].slow_pace = 2.03;
    rower_pace[4].levels[5].display_name = QStringLiteral("Level 6");
    rower_pace[4].levels[5].slug = QStringLiteral("level_6");        
    rower_pace[4].levels[6].fast_pace = 1.48;
    rower_pace[4].levels[6].slow_pace = 1.54;
    rower_pace[4].levels[6].display_name = QStringLiteral("Level 7");
    rower_pace[4].levels[6].slug = QStringLiteral("level_7");        
    rower_pace[4].levels[7].fast_pace = 1.41;
    rower_pace[4].levels[7].slow_pace = 1.47;
    rower_pace[4].levels[7].display_name = QStringLiteral("Level 8");
    rower_pace[4].levels[7].slug = QStringLiteral("level_8");        
    rower_pace[4].levels[8].fast_pace = 1.34;
    rower_pace[4].levels[8].slow_pace = 1.4;
    rower_pace[4].levels[8].display_name = QStringLiteral("Level 9");
    rower_pace[4].levels[8].slug = QStringLiteral("level_9");        
    rower_pace[4].levels[9].fast_pace = 1.27;
    rower_pace[4].levels[9].slow_pace = 1.32;
    rower_pace[4].levels[9].display_name = QStringLiteral("Level 10");
    rower_pace[4].levels[9].slug = QStringLiteral("level_10");

    treadmill_pace[0].value = 0;
    treadmill_pace[0].display_name = QStringLiteral("Recovery");
    for (int i = 0; i < 10; i++) {
        treadmill_pace[0].levels[i].display_name = QStringLiteral("Level %1").arg(i+1);
        treadmill_pace[0].levels[i].slug = QStringLiteral("level_%1").arg(i+1);
    }

    treadmill_pace[0].levels[0].slow_pace = 1.60934;    // 1.0 mph
    treadmill_pace[0].levels[0].fast_pace = 4.82802;    // 3.0 mph
    treadmill_pace[0].levels[0].speed = (treadmill_pace[0].levels[0].slow_pace + treadmill_pace[0].levels[0].fast_pace) / 2.0;

    treadmill_pace[0].levels[1].slow_pace = 1.60934;    // 1.0 mph
    treadmill_pace[0].levels[1].fast_pace = 5.14989;    // 3.2 mph
    treadmill_pace[0].levels[1].speed = (treadmill_pace[0].levels[1].slow_pace + treadmill_pace[0].levels[1].fast_pace) / 2.0;

    treadmill_pace[0].levels[2].slow_pace = 1.60934;    // 1.0 mph
    treadmill_pace[0].levels[2].fast_pace = 5.63269;    // 3.5 mph
    treadmill_pace[0].levels[2].speed = (treadmill_pace[0].levels[2].slow_pace + treadmill_pace[0].levels[2].fast_pace) / 2.0;

    treadmill_pace[0].levels[3].slow_pace = 1.60934;    // 1.0 mph
    treadmill_pace[0].levels[3].fast_pace = 5.95456;    // 3.7 mph
    treadmill_pace[0].levels[3].speed = (treadmill_pace[0].levels[3].slow_pace + treadmill_pace[0].levels[3].fast_pace) / 2.0;

    treadmill_pace[0].levels[4].slow_pace = 1.60934;    // 1.0 mph
    treadmill_pace[0].levels[4].fast_pace = 6.59829;    // 4.1 mph
    treadmill_pace[0].levels[4].speed = (treadmill_pace[0].levels[4].slow_pace + treadmill_pace[0].levels[4].fast_pace) / 2.0;

    treadmill_pace[0].levels[5].slow_pace = 1.60934;    // 1.0 mph
    treadmill_pace[0].levels[5].fast_pace = 7.24203;    // 4.5 mph
    treadmill_pace[0].levels[5].speed = (treadmill_pace[0].levels[5].slow_pace + treadmill_pace[0].levels[5].fast_pace) / 2.0;

    treadmill_pace[0].levels[6].slow_pace = 1.60934;    // 1.0 mph
    treadmill_pace[0].levels[6].fast_pace = 8.0467;     // 5.0 mph
    treadmill_pace[0].levels[6].speed = (treadmill_pace[0].levels[6].slow_pace + treadmill_pace[0].levels[6].fast_pace) / 2.0;

    treadmill_pace[0].levels[7].slow_pace = 1.60934;    // 1.0 mph
    treadmill_pace[0].levels[7].fast_pace = 9.17324;    // 5.7 mph
    treadmill_pace[0].levels[7].speed = (treadmill_pace[0].levels[7].slow_pace + treadmill_pace[0].levels[7].fast_pace) / 2.0;

    treadmill_pace[0].levels[8].slow_pace = 1.60934;    // 1.0 mph
    treadmill_pace[0].levels[8].fast_pace = 10.46071;   // 6.5 mph
    treadmill_pace[0].levels[8].speed = (treadmill_pace[0].levels[8].slow_pace + treadmill_pace[0].levels[8].fast_pace) / 2.0;

    treadmill_pace[0].levels[9].slow_pace = 1.60934;    // 1.0 mph
    treadmill_pace[0].levels[9].fast_pace = 12.23098;   // 7.6 mph
    treadmill_pace[0].levels[9].speed = (treadmill_pace[0].levels[9].slow_pace + treadmill_pace[0].levels[9].fast_pace) / 2.0;

    // Easy
    treadmill_pace[1].value = 1;
    treadmill_pace[1].display_name = QStringLiteral("Easy");
    for (int i = 0; i < 10; i++) {
        treadmill_pace[1].levels[i].display_name = QStringLiteral("Level %1").arg(i+1);
        treadmill_pace[1].levels[i].slug = QStringLiteral("level_%1").arg(i+1);
    }

    treadmill_pace[1].levels[0].slow_pace = 4.98895;    // 3.1 mph
    treadmill_pace[1].levels[0].fast_pace = 5.30802;    // 3.3 mph
    treadmill_pace[1].levels[0].speed = (treadmill_pace[1].levels[0].slow_pace + treadmill_pace[1].levels[0].fast_pace) / 2.0;

    treadmill_pace[1].levels[1].slow_pace = 5.30802;    // 3.3 mph
    treadmill_pace[1].levels[1].fast_pace = 5.79362;    // 3.6 mph
    treadmill_pace[1].levels[1].speed = (treadmill_pace[1].levels[1].slow_pace + treadmill_pace[1].levels[1].fast_pace) / 2.0;

    treadmill_pace[1].levels[2].slow_pace = 5.79362;    // 3.6 mph
    treadmill_pace[1].levels[2].fast_pace = 6.27642;    // 3.9 mph
    treadmill_pace[1].levels[2].speed = (treadmill_pace[1].levels[2].slow_pace + treadmill_pace[1].levels[2].fast_pace) / 2.0;

    treadmill_pace[1].levels[3].slow_pace = 6.11549;    // 3.8 mph
    treadmill_pace[1].levels[3].fast_pace = 6.59829;    // 4.1 mph
    treadmill_pace[1].levels[3].speed = (treadmill_pace[1].levels[3].slow_pace + treadmill_pace[1].levels[3].fast_pace) / 2.0;

    treadmill_pace[1].levels[4].slow_pace = 6.75923;    // 4.2 mph
    treadmill_pace[1].levels[4].fast_pace = 7.24203;    // 4.5 mph
    treadmill_pace[1].levels[4].speed = (treadmill_pace[1].levels[4].slow_pace + treadmill_pace[1].levels[4].fast_pace) / 2.0;

    treadmill_pace[1].levels[5].slow_pace = 7.40296;    // 4.6 mph
    treadmill_pace[1].levels[5].fast_pace = 7.88576;    // 4.9 mph
    treadmill_pace[1].levels[5].speed = (treadmill_pace[1].levels[5].slow_pace + treadmill_pace[1].levels[5].fast_pace) / 2.0;

    treadmill_pace[1].levels[6].slow_pace = 8.20763;    // 5.1 mph
    treadmill_pace[1].levels[6].fast_pace = 8.85137;    // 5.5 mph
    treadmill_pace[1].levels[6].speed = (treadmill_pace[1].levels[6].slow_pace + treadmill_pace[1].levels[6].fast_pace) / 2.0;

    treadmill_pace[1].levels[7].slow_pace = 9.33417;    // 5.8 mph
    treadmill_pace[1].levels[7].fast_pace = 9.97791;    // 6.2 mph
    treadmill_pace[1].levels[7].speed = (treadmill_pace[1].levels[7].slow_pace + treadmill_pace[1].levels[7].fast_pace) / 2.0;

    treadmill_pace[1].levels[8].slow_pace = 10.61884;   // 6.6 mph
    treadmill_pace[1].levels[8].fast_pace = 11.58725;   // 7.2 mph
    treadmill_pace[1].levels[8].speed = (treadmill_pace[1].levels[8].slow_pace + treadmill_pace[1].levels[8].fast_pace) / 2.0;

    treadmill_pace[1].levels[9].slow_pace = 12.39192;   // 7.7 mph
    treadmill_pace[1].levels[9].fast_pace = 13.51846;   // 8.4 mph
    treadmill_pace[1].levels[9].speed = (treadmill_pace[1].levels[9].slow_pace + treadmill_pace[1].levels[9].fast_pace) / 2.0;

    // Moderate
    treadmill_pace[2].value = 2;
    treadmill_pace[2].display_name = QStringLiteral("Moderate");
    for (int i = 0; i < 10; i++) {
        treadmill_pace[2].levels[i].display_name = QStringLiteral("Level %1").arg(i+1);
        treadmill_pace[2].levels[i].slug = QStringLiteral("level_%1").arg(i+1);
    }

    treadmill_pace[2].levels[0].slow_pace = 5.47176;    // 3.4 mph
    treadmill_pace[2].levels[0].fast_pace = 5.79362;    // 3.6 mph
    treadmill_pace[2].levels[0].speed = (treadmill_pace[2].levels[0].slow_pace + treadmill_pace[2].levels[0].fast_pace) / 2.0;

    treadmill_pace[2].levels[1].slow_pace = 5.95456;    // 3.7 mph
    treadmill_pace[2].levels[1].fast_pace = 6.27642;    // 3.9 mph
    treadmill_pace[2].levels[1].speed = (treadmill_pace[2].levels[1].slow_pace + treadmill_pace[2].levels[1].fast_pace) / 2.0;

    treadmill_pace[2].levels[2].slow_pace = 6.43736;    // 4.0 mph
    treadmill_pace[2].levels[2].fast_pace = 6.75923;    // 4.2 mph
    treadmill_pace[2].levels[2].speed = (treadmill_pace[2].levels[2].slow_pace + treadmill_pace[2].levels[2].fast_pace) / 2.0;

    treadmill_pace[2].levels[3].slow_pace = 6.75923;    // 4.2 mph
    treadmill_pace[2].levels[3].fast_pace = 7.24203;    // 4.5 mph
    treadmill_pace[2].levels[3].speed = (treadmill_pace[2].levels[3].slow_pace + treadmill_pace[2].levels[3].fast_pace) / 2.0;

    treadmill_pace[2].levels[4].slow_pace = 7.40296;    // 4.6 mph
    treadmill_pace[2].levels[4].fast_pace = 7.88576;    // 4.9 mph
    treadmill_pace[2].levels[4].speed = (treadmill_pace[2].levels[4].slow_pace + treadmill_pace[2].levels[4].fast_pace) / 2.0;

    treadmill_pace[2].levels[5].slow_pace = 8.0467;     // 5.0 mph
    treadmill_pace[2].levels[5].fast_pace = 8.69043;    // 5.4 mph
    treadmill_pace[2].levels[5].speed = (treadmill_pace[2].levels[5].slow_pace + treadmill_pace[2].levels[5].fast_pace) / 2.0;

    treadmill_pace[2].levels[6].slow_pace = 9.01230;    // 5.6 mph
    treadmill_pace[2].levels[6].fast_pace = 9.65604;    // 6.0 mph
    treadmill_pace[2].levels[6].speed = (treadmill_pace[2].levels[6].slow_pace + treadmill_pace[2].levels[6].fast_pace) / 2.0;

    treadmill_pace[2].levels[7].slow_pace = 10.13884;   // 6.3 mph
    treadmill_pace[2].levels[7].fast_pace = 10.94351;   // 6.8 mph
    treadmill_pace[2].levels[7].speed = (treadmill_pace[2].levels[7].slow_pace + treadmill_pace[2].levels[7].fast_pace) / 2.0;

    treadmill_pace[2].levels[8].slow_pace = 11.74818;   // 7.3 mph
    treadmill_pace[2].levels[8].fast_pace = 12.55285;   // 7.8 mph
    treadmill_pace[2].levels[8].speed = (treadmill_pace[2].levels[8].slow_pace + treadmill_pace[2].levels[8].fast_pace) / 2.0;

    treadmill_pace[2].levels[9].slow_pace = 13.67939;   // 8.5 mph
    treadmill_pace[2].levels[9].fast_pace = 14.48406;   // 9.0 mph
    treadmill_pace[2].levels[9].speed = (treadmill_pace[2].levels[9].slow_pace + treadmill_pace[2].levels[9].fast_pace) / 2.0;

    // Challenging
    treadmill_pace[3].value = 3;
    treadmill_pace[3].display_name = QStringLiteral("Challenging");
    for (int i = 0; i < 10; i++) {
        treadmill_pace[3].levels[i].display_name = QStringLiteral("Level %1").arg(i+1);
        treadmill_pace[3].levels[i].slug = QStringLiteral("level_%1").arg(i+1);
    }

    treadmill_pace[3].levels[0].slow_pace = 5.95456;    // 3.7 mph
    treadmill_pace[3].levels[0].fast_pace = 6.43736;    // 4.0 mph
    treadmill_pace[3].levels[0].speed = (treadmill_pace[3].levels[0].slow_pace + treadmill_pace[3].levels[0].fast_pace) / 2.0;

    treadmill_pace[3].levels[1].slow_pace = 6.43736;    // 4.0 mph
    treadmill_pace[3].levels[1].fast_pace = 6.92016;    // 4.3 mph
    treadmill_pace[3].levels[1].speed = (treadmill_pace[3].levels[1].slow_pace + treadmill_pace[3].levels[1].fast_pace) / 2.0;

    treadmill_pace[3].levels[2].slow_pace = 6.92016;    // 4.3 mph
    treadmill_pace[3].levels[2].fast_pace = 7.40296;    // 4.6 mph
    treadmill_pace[3].levels[2].speed = (treadmill_pace[3].levels[2].slow_pace + treadmill_pace[3].levels[2].fast_pace) / 2.0;

    treadmill_pace[3].levels[3].slow_pace = 7.40296;    // 4.6 mph
    treadmill_pace[3].levels[3].fast_pace = 8.0467;     // 5.0 mph
    treadmill_pace[3].levels[3].speed = (treadmill_pace[3].levels[3].slow_pace + treadmill_pace[3].levels[3].fast_pace) / 2.0;

    treadmill_pace[3].levels[4].slow_pace = 8.0467;     // 5.0 mph
    treadmill_pace[3].levels[4].fast_pace = 8.69043;    // 5.4 mph
    treadmill_pace[3].levels[4].speed = (treadmill_pace[3].levels[4].slow_pace + treadmill_pace[3].levels[4].fast_pace) / 2.0;

    treadmill_pace[3].levels[5].slow_pace = 8.85137;    // 5.5 mph
    treadmill_pace[3].levels[5].fast_pace = 9.65604;    // 6.0 mph
    treadmill_pace[3].levels[5].speed = (treadmill_pace[3].levels[5].slow_pace + treadmill_pace[3].levels[5].fast_pace) / 2.0;

    treadmill_pace[3].levels[6].slow_pace = 9.81697;    // 6.1 mph
    treadmill_pace[3].levels[6].fast_pace = 10.78258;   // 6.7 mph
    treadmill_pace[3].levels[6].speed = (treadmill_pace[3].levels[6].slow_pace + treadmill_pace[3].levels[6].fast_pace) / 2.0;

    treadmill_pace[3].levels[7].slow_pace = 11.10445;   // 6.9 mph
    treadmill_pace[3].levels[7].fast_pace = 12.07005;   // 7.5 mph
    treadmill_pace[3].levels[7].speed = (treadmill_pace[3].levels[7].slow_pace + treadmill_pace[3].levels[7].fast_pace) / 2.0;

    treadmill_pace[3].levels[8].slow_pace = 12.71379;   // 7.9 mph
    treadmill_pace[3].levels[8].fast_pace = 13.84032;   // 8.6 mph
    treadmill_pace[3].levels[8].speed = (treadmill_pace[3].levels[8].slow_pace + treadmill_pace[3].levels[8].fast_pace) / 2.0;

    treadmill_pace[3].levels[9].slow_pace = 14.64499;   // 9.1 mph
    treadmill_pace[3].levels[9].fast_pace = 16.0934;    // 10.0 mph
    treadmill_pace[3].levels[9].speed = (treadmill_pace[3].levels[9].slow_pace + treadmill_pace[3].levels[9].fast_pace) / 2.0;

    // Hard
    treadmill_pace[4].value = 4;
    treadmill_pace[4].display_name = QStringLiteral("Hard");
    for (int i = 0; i < 10; i++) {
        treadmill_pace[4].levels[i].display_name = QStringLiteral("Level %1").arg(i+1);
        treadmill_pace[4].levels[i].slug = QStringLiteral("level_%1").arg(i+1);
    }

    treadmill_pace[4].levels[0].slow_pace = 6.59829;    // 4.1 mph
    treadmill_pace[4].levels[0].fast_pace = 7.08110;    // 4.4 mph
    treadmill_pace[4].levels[0].speed = (treadmill_pace[4].levels[0].slow_pace + treadmill_pace[4].levels[0].fast_pace) / 2.0;

    treadmill_pace[4].levels[1].slow_pace = 7.08110;    // 4.4 mph
    treadmill_pace[4].levels[1].fast_pace = 7.56390;    // 4.7 mph
    treadmill_pace[4].levels[1].speed = (treadmill_pace[4].levels[1].slow_pace + treadmill_pace[4].levels[1].fast_pace) / 2.0;

    treadmill_pace[4].levels[2].slow_pace = 7.56390;    // 4.7 mph
    treadmill_pace[4].levels[2].fast_pace = 8.20763;    // 5.1 mph
    treadmill_pace[4].levels[2].speed = (treadmill_pace[4].levels[2].slow_pace + treadmill_pace[4].levels[2].fast_pace) / 2.0;

    treadmill_pace[4].levels[3].slow_pace = 8.20763;    // 5.1 mph
    treadmill_pace[4].levels[3].fast_pace = 8.69043;    // 5.4 mph
    treadmill_pace[4].levels[3].speed = (treadmill_pace[4].levels[3].slow_pace + treadmill_pace[4].levels[3].fast_pace) / 2.0;

    treadmill_pace[4].levels[4].slow_pace = 8.85137;    // 5.5 mph
    treadmill_pace[4].levels[4].fast_pace = 9.65604;    // 6.0 mph
    treadmill_pace[4].levels[4].speed = (treadmill_pace[4].levels[4].slow_pace + treadmill_pace[4].levels[4].fast_pace) / 2.0;

    treadmill_pace[4].levels[5].slow_pace = 9.81697;    // 6.1 mph
    treadmill_pace[4].levels[5].fast_pace = 10.62164;   // 6.6 mph
    treadmill_pace[4].levels[5].speed = (treadmill_pace[4].levels[5].slow_pace + treadmill_pace[4].levels[5].fast_pace) / 2.0;

    treadmill_pace[4].levels[6].slow_pace = 10.94351;   // 6.8 mph
    treadmill_pace[4].levels[6].fast_pace = 11.74818;   // 7.3 mph
    treadmill_pace[4].levels[6].speed = (treadmill_pace[4].levels[6].slow_pace + treadmill_pace[4].levels[6].fast_pace) / 2.0;

    treadmill_pace[4].levels[7].slow_pace = 12.23098;   // 7.6 mph
    treadmill_pace[4].levels[7].fast_pace = 13.19659;   // 8.2 mph
    treadmill_pace[4].levels[7].speed = (treadmill_pace[4].levels[7].slow_pace + treadmill_pace[4].levels[7].fast_pace) / 2.0;

    treadmill_pace[4].levels[8].slow_pace = 14.00126;   // 8.7 mph
    treadmill_pace[4].levels[8].fast_pace = 15.12780;   // 9.4 mph
    treadmill_pace[4].levels[8].speed = (treadmill_pace[4].levels[8].slow_pace + treadmill_pace[4].levels[8].fast_pace) / 2.0;

    treadmill_pace[4].levels[9].slow_pace = 16.25433;   // 10.1 mph
    treadmill_pace[4].levels[9].fast_pace = 17.54180;   // 10.9 mph
    treadmill_pace[4].levels[9].speed = (treadmill_pace[4].levels[9].slow_pace + treadmill_pace[4].levels[9].fast_pace) / 2.0;

    // Very Hard
    treadmill_pace[5].value = 5;
    treadmill_pace[5].display_name = QStringLiteral("Very Hard");
    for (int i = 0; i < 10; i++) {
        treadmill_pace[5].levels[i].display_name = QStringLiteral("Level %1").arg(i+1);
        treadmill_pace[5].levels[i].slug = QStringLiteral("level_%1").arg(i+1);
    }

    treadmill_pace[5].levels[0].slow_pace = 7.24203;    // 4.5 mph
    treadmill_pace[5].levels[0].fast_pace = 7.88576;    // 4.9 mph
    treadmill_pace[5].levels[0].speed = (treadmill_pace[5].levels[0].slow_pace + treadmill_pace[5].levels[0].fast_pace) / 2.0;

    treadmill_pace[5].levels[1].slow_pace = 7.72483;    // 4.8 mph
    treadmill_pace[5].levels[1].fast_pace = 8.36857;    // 5.2 mph
    treadmill_pace[5].levels[1].speed = (treadmill_pace[5].levels[1].slow_pace + treadmill_pace[5].levels[1].fast_pace) / 2.0;

    treadmill_pace[5].levels[2].slow_pace = 8.36857;    // 5.2 mph
    treadmill_pace[5].levels[2].fast_pace = 9.01230;    // 5.6 mph
    treadmill_pace[5].levels[2].speed = (treadmill_pace[5].levels[2].slow_pace + treadmill_pace[5].levels[2].fast_pace) / 2.0;

    treadmill_pace[5].levels[3].slow_pace = 8.85137;    // 5.5 mph
    treadmill_pace[5].levels[3].fast_pace = 9.81697;    // 6.1 mph
    treadmill_pace[5].levels[3].speed = (treadmill_pace[5].levels[3].slow_pace + treadmill_pace[5].levels[3].fast_pace) / 2.0;

    treadmill_pace[5].levels[4].slow_pace = 9.81697;    // 6.1 mph
    treadmill_pace[5].levels[4].fast_pace = 10.62164;   // 6.6 mph
    treadmill_pace[5].levels[4].speed = (treadmill_pace[5].levels[4].slow_pace + treadmill_pace[5].levels[4].fast_pace) / 2.0;

    treadmill_pace[5].levels[5].slow_pace = 10.78258;   // 6.7 mph
    treadmill_pace[5].levels[5].fast_pace = 11.74818;   // 7.3 mph
    treadmill_pace[5].levels[5].speed = (treadmill_pace[5].levels[5].slow_pace + treadmill_pace[5].levels[5].fast_pace) / 2.0;

    treadmill_pace[5].levels[6].slow_pace = 11.90912;   // 7.4 mph
    treadmill_pace[5].levels[6].fast_pace = 13.03565;   // 8.1 mph
    treadmill_pace[5].levels[6].speed = (treadmill_pace[5].levels[6].slow_pace + treadmill_pace[5].levels[6].fast_pace) / 2.0;

    treadmill_pace[5].levels[7].slow_pace = 13.35752;   // 8.3 mph
    treadmill_pace[5].levels[7].fast_pace = 14.64499;   // 9.1 mph
    treadmill_pace[5].levels[7].speed = (treadmill_pace[5].levels[7].slow_pace + treadmill_pace[5].levels[7].fast_pace) / 2.0;

    treadmill_pace[5].levels[8].slow_pace = 15.28873;   // 9.5 mph
    treadmill_pace[5].levels[8].fast_pace = 16.73714;   // 10.4 mph
    treadmill_pace[5].levels[8].speed = (treadmill_pace[5].levels[8].slow_pace + treadmill_pace[5].levels[8].fast_pace) / 2.0;

    treadmill_pace[5].levels[9].slow_pace = 17.70274;   // 11.0 mph
    treadmill_pace[5].levels[9].fast_pace = 19.63395;   // 12.2 mph
    treadmill_pace[5].levels[9].speed = (treadmill_pace[5].levels[9].slow_pace + treadmill_pace[5].levels[9].fast_pace) / 2.0;

    // Max
    treadmill_pace[6].value = 6;
    treadmill_pace[6].display_name = QStringLiteral("Max");
    for (int i = 0; i < 10; i++) {
        treadmill_pace[6].levels[i].display_name = QStringLiteral("Level %1").arg(i+1);
        treadmill_pace[6].levels[i].slug = QStringLiteral("level_%1").arg(i+1);
    }

    treadmill_pace[6].levels[0].slow_pace = 8.0467;     // 5.0 mph
    treadmill_pace[6].levels[0].fast_pace = 20.11675;   // 12.5 mph
    treadmill_pace[6].levels[0].speed = (treadmill_pace[6].levels[0].slow_pace + treadmill_pace[6].levels[0].fast_pace) / 2.0;

    treadmill_pace[6].levels[1].slow_pace = 8.52950;    // 5.3 mph
    treadmill_pace[6].levels[1].fast_pace = 20.11675;   // 12.5 mph
    treadmill_pace[6].levels[1].speed = (treadmill_pace[6].levels[1].slow_pace + treadmill_pace[6].levels[1].fast_pace) / 2.0;

    treadmill_pace[6].levels[2].slow_pace = 9.17324;    // 5.7 mph
    treadmill_pace[6].levels[2].fast_pace = 20.11675;   // 12.5 mph
    treadmill_pace[6].levels[2].speed = (treadmill_pace[6].levels[2].slow_pace + treadmill_pace[6].levels[2].fast_pace) / 2.0;

    treadmill_pace[6].levels[3].slow_pace = 9.97791;    // 6.2 mph
    treadmill_pace[6].levels[3].fast_pace = 20.11675;   // 12.5 mph
    treadmill_pace[6].levels[3].speed = (treadmill_pace[6].levels[3].slow_pace + treadmill_pace[6].levels[3].fast_pace) / 2.0;

    treadmill_pace[6].levels[4].slow_pace = 10.78258;   // 6.7 mph
    treadmill_pace[6].levels[4].fast_pace = 20.11675;   // 12.5 mph
    treadmill_pace[6].levels[4].speed = (treadmill_pace[6].levels[4].slow_pace + treadmill_pace[6].levels[4].fast_pace) / 2.0;

    treadmill_pace[6].levels[5].slow_pace = 11.90912;   // 7.4 mph
    treadmill_pace[6].levels[5].fast_pace = 20.11675;   // 12.5 mph
    treadmill_pace[6].levels[5].speed = (treadmill_pace[6].levels[5].slow_pace + treadmill_pace[6].levels[5].fast_pace) / 2.0;

    treadmill_pace[6].levels[6].slow_pace = 13.19659;   // 8.2 mph
    treadmill_pace[6].levels[6].fast_pace = 20.11675;   // 12.5 mph
    treadmill_pace[6].levels[6].speed = (treadmill_pace[6].levels[6].slow_pace + treadmill_pace[6].levels[6].fast_pace) / 2.0;

    treadmill_pace[6].levels[7].slow_pace = 14.80593;   // 9.2 mph
    treadmill_pace[6].levels[7].fast_pace = 20.11675;   // 12.5 mph
    treadmill_pace[6].levels[7].speed = (treadmill_pace[6].levels[7].slow_pace + treadmill_pace[6].levels[7].fast_pace) / 2.0;

    treadmill_pace[6].levels[8].slow_pace = 16.89993;   // 10.5 mph
    treadmill_pace[6].levels[8].fast_pace = 20.11675;   // 12.5 mph
    treadmill_pace[6].levels[8].speed = (treadmill_pace[6].levels[8].slow_pace + treadmill_pace[6].levels[8].fast_pace) / 2.0;

    treadmill_pace[6].levels[9].slow_pace = 19.79488;   // 12.3 mph
    treadmill_pace[6].levels[9].fast_pace = 20.11675;   // 12.5 mph
    treadmill_pace[6].levels[9].speed = (treadmill_pace[6].levels[9].slow_pace + treadmill_pace[6].levels[9].fast_pace) / 2.0;

    // Walking pace targets initialization
    walking_pace[0].value = 0;
    walking_pace[0].display_name = QStringLiteral("Recovery");
    for (int i = 0; i < 10; i++) {
        walking_pace[0].levels[i].display_name = QStringLiteral("Level %1").arg(i+1);
        walking_pace[0].levels[i].slug = QStringLiteral("level_%1").arg(i+1);
    }
    // Recovery pace levels (1.0 mph to 1.3-5.0 mph)
    walking_pace[0].levels[0].slow_pace = 1.60934;  // 1.0 mph
    walking_pace[0].levels[0].fast_pace = 2.09214;  // 1.3 mph
    walking_pace[0].levels[0].speed = (walking_pace[0].levels[0].slow_pace + walking_pace[0].levels[0].fast_pace) / 2.0;

    walking_pace[0].levels[1].slow_pace = 1.60934;  // 1.0 mph
    walking_pace[0].levels[1].fast_pace = 2.89681;  // 1.8 mph
    walking_pace[0].levels[1].speed = (walking_pace[0].levels[1].slow_pace + walking_pace[0].levels[1].fast_pace) / 2.0;

    walking_pace[0].levels[2].slow_pace = 1.60934;  // 1.0 mph
    walking_pace[0].levels[2].fast_pace = 3.70148;  // 2.3 mph
    walking_pace[0].levels[2].speed = (walking_pace[0].levels[2].slow_pace + walking_pace[0].levels[2].fast_pace) / 2.0;

    walking_pace[0].levels[3].slow_pace = 1.60934;  // 1.0 mph
    walking_pace[0].levels[3].fast_pace = 4.50615;  // 2.8 mph
    walking_pace[0].levels[3].speed = (walking_pace[0].levels[3].slow_pace + walking_pace[0].levels[3].fast_pace) / 2.0;

    walking_pace[0].levels[4].slow_pace = 1.60934;  // 1.0 mph
    walking_pace[0].levels[4].fast_pace = 5.31082;  // 3.3 mph
    walking_pace[0].levels[4].speed = (walking_pace[0].levels[4].slow_pace + walking_pace[0].levels[4].fast_pace) / 2.0;

    walking_pace[0].levels[5].slow_pace = 1.60934;  // 1.0 mph
    walking_pace[0].levels[5].fast_pace = 5.95456;  // 3.7 mph
    walking_pace[0].levels[5].speed = (walking_pace[0].levels[5].slow_pace + walking_pace[0].levels[5].fast_pace) / 2.0;

    walking_pace[0].levels[6].slow_pace = 1.60934;  // 1.0 mph
    walking_pace[0].levels[6].fast_pace = 6.75923;  // 4.2 mph
    walking_pace[0].levels[6].speed = (walking_pace[0].levels[6].slow_pace + walking_pace[0].levels[6].fast_pace) / 2.0;

    walking_pace[0].levels[7].slow_pace = 1.60934;  // 1.0 mph
    walking_pace[0].levels[7].fast_pace = 7.40296;  // 4.6 mph
    walking_pace[0].levels[7].speed = (walking_pace[0].levels[7].slow_pace + walking_pace[0].levels[7].fast_pace) / 2.0;

    walking_pace[0].levels[8].slow_pace = 1.60934;  // 1.0 mph
    walking_pace[0].levels[8].fast_pace = 8.04670;  // 5.0 mph
    walking_pace[0].levels[8].speed = (walking_pace[0].levels[8].slow_pace + walking_pace[0].levels[8].fast_pace) / 2.0;

    walking_pace[1].value = 1;
    walking_pace[1].display_name = QStringLiteral("Easy");
    for (int i = 0; i < 10; i++) {
        walking_pace[1].levels[i].display_name = QStringLiteral("Level %1").arg(i+1);
        walking_pace[1].levels[i].slug = QStringLiteral("level_%1").arg(i+1);
    }
    // Easy pace levels (1.4-1.7 mph to 5.1-5.5 mph)
    walking_pace[1].levels[0].slow_pace = 2.25308;  // 1.4 mph
    walking_pace[1].levels[0].fast_pace = 2.73588;  // 1.7 mph
    walking_pace[1].levels[0].speed = (walking_pace[1].levels[0].slow_pace + walking_pace[1].levels[0].fast_pace) / 2.0;

    walking_pace[1].levels[1].slow_pace = 3.05775;  // 1.9 mph
    walking_pace[1].levels[1].fast_pace = 3.54055;  // 2.2 mph
    walking_pace[1].levels[1].speed = (walking_pace[1].levels[1].slow_pace + walking_pace[1].levels[1].fast_pace) / 2.0;

    walking_pace[1].levels[2].slow_pace = 3.86242;  // 2.4 mph
    walking_pace[1].levels[2].fast_pace = 4.34522;  // 2.7 mph
    walking_pace[1].levels[2].speed = (walking_pace[1].levels[2].slow_pace + walking_pace[1].levels[2].fast_pace) / 2.0;

    walking_pace[1].levels[3].slow_pace = 4.66709;  // 2.9 mph
    walking_pace[1].levels[3].fast_pace = 5.14989;  // 3.2 mph
    walking_pace[1].levels[3].speed = (walking_pace[1].levels[3].slow_pace + walking_pace[1].levels[3].fast_pace) / 2.0;

    walking_pace[1].levels[4].slow_pace = 5.47176;  // 3.4 mph
    walking_pace[1].levels[4].fast_pace = 5.95456;  // 3.7 mph
    walking_pace[1].levels[4].speed = (walking_pace[1].levels[4].slow_pace + walking_pace[1].levels[4].fast_pace) / 2.0;

    walking_pace[1].levels[5].slow_pace = 6.11549;  // 3.8 mph
    walking_pace[1].levels[5].fast_pace = 6.59829;  // 4.1 mph
    walking_pace[1].levels[5].speed = (walking_pace[1].levels[5].slow_pace + walking_pace[1].levels[5].fast_pace) / 2.0;

    walking_pace[1].levels[6].slow_pace = 6.92016;  // 4.3 mph
    walking_pace[1].levels[6].fast_pace = 7.40296;  // 4.6 mph
    walking_pace[1].levels[6].speed = (walking_pace[1].levels[6].slow_pace + walking_pace[1].levels[6].fast_pace) / 2.0;

    walking_pace[1].levels[7].slow_pace = 7.56390;  // 4.7 mph
    walking_pace[1].levels[7].fast_pace = 8.04670;  // 5.0 mph
    walking_pace[1].levels[7].speed = (walking_pace[1].levels[7].slow_pace + walking_pace[1].levels[7].fast_pace) / 2.0;

    walking_pace[1].levels[8].slow_pace = 8.20764;  // 5.1 mph
    walking_pace[1].levels[8].fast_pace = 8.85137;  // 5.5 mph
    walking_pace[1].levels[8].speed = (walking_pace[1].levels[8].slow_pace + walking_pace[1].levels[8].fast_pace) / 2.0;

    walking_pace[2].value = 2;
    walking_pace[2].display_name = QStringLiteral("Brisk");
    for (int i = 0; i < 10; i++) {
        walking_pace[2].levels[i].display_name = QStringLiteral("Level %1").arg(i+1);
        walking_pace[2].levels[i].slug = QStringLiteral("level_%1").arg(i+1);
    }
    // Brisk pace levels (1.8-2.1 mph to 5.6-5.9 mph)
    walking_pace[2].levels[0].slow_pace = 2.89681;  // 1.8 mph
    walking_pace[2].levels[0].fast_pace = 3.37961;  // 2.1 mph
    walking_pace[2].levels[0].speed = (walking_pace[2].levels[0].slow_pace + walking_pace[2].levels[0].fast_pace) / 2.0;

    walking_pace[2].levels[1].slow_pace = 3.70148;  // 2.3 mph
    walking_pace[2].levels[1].fast_pace = 4.18428;  // 2.6 mph
    walking_pace[2].levels[1].speed = (walking_pace[2].levels[1].slow_pace + walking_pace[2].levels[1].fast_pace) / 2.0;

    walking_pace[2].levels[2].slow_pace = 4.50615;  // 2.8 mph
    walking_pace[2].levels[2].fast_pace = 4.98895;  // 3.1 mph
    walking_pace[2].levels[2].speed = (walking_pace[2].levels[2].slow_pace + walking_pace[2].levels[2].fast_pace) / 2.0;

    walking_pace[2].levels[3].slow_pace = 5.31082;  // 3.3 mph
    walking_pace[2].levels[3].fast_pace = 5.79362;  // 3.6 mph
    walking_pace[2].levels[3].speed = (walking_pace[2].levels[3].slow_pace + walking_pace[2].levels[3].fast_pace) / 2.0;

    walking_pace[2].levels[4].slow_pace = 6.11549;  // 3.8 mph
    walking_pace[2].levels[4].fast_pace = 6.59829;  // 4.1 mph
    walking_pace[2].levels[4].speed = (walking_pace[2].levels[4].slow_pace + walking_pace[2].levels[4].fast_pace) / 2.0;

    walking_pace[2].levels[5].slow_pace = 6.75923;  // 4.2 mph
    walking_pace[2].levels[5].fast_pace = 7.24203;  // 4.5 mph
    walking_pace[2].levels[5].speed = (walking_pace[2].levels[5].slow_pace + walking_pace[2].levels[5].fast_pace) / 2.0;

    walking_pace[2].levels[6].slow_pace = 7.56390;  // 4.7 mph
    walking_pace[2].levels[6].fast_pace = 8.04670;  // 5.0 mph
    walking_pace[2].levels[6].speed = (walking_pace[2].levels[6].slow_pace + walking_pace[2].levels[6].fast_pace) / 2.0;

    walking_pace[2].levels[7].slow_pace = 8.20764;  // 5.1 mph
    walking_pace[2].levels[7].fast_pace = 8.69044;  // 5.4 mph
    walking_pace[2].levels[7].speed = (walking_pace[2].levels[7].slow_pace + walking_pace[2].levels[7].fast_pace) / 2.0;

    walking_pace[2].levels[8].slow_pace = 9.01231;  // 5.6 mph
    walking_pace[2].levels[8].fast_pace = 9.49511;  // 5.9 mph
    walking_pace[2].levels[8].speed = (walking_pace[2].levels[8].slow_pace + walking_pace[2].levels[8].fast_pace) / 2.0;

    walking_pace[3].value = 3;
    walking_pace[3].display_name = QStringLiteral("Power");
    for (int i = 0; i < 10; i++) {
        walking_pace[3].levels[i].display_name = QStringLiteral("Level %1").arg(i+1);
        walking_pace[3].levels[i].slug = QStringLiteral("level_%1").arg(i+1);
    }
    // Power pace levels (2.2-2.5 mph to 6.0-6.5 mph)
    walking_pace[3].levels[0].slow_pace = 3.54055;  // 2.2 mph
    walking_pace[3].levels[0].fast_pace = 4.02335;  // 2.5 mph
    walking_pace[3].levels[0].speed = (walking_pace[3].levels[0].slow_pace + walking_pace[3].levels[0].fast_pace) / 2.0;

    walking_pace[3].levels[1].slow_pace = 4.34522;  // 2.7 mph
    walking_pace[3].levels[1].fast_pace = 4.82802;  // 3.0 mph
    walking_pace[3].levels[1].speed = (walking_pace[3].levels[1].slow_pace + walking_pace[3].levels[1].fast_pace) / 2.0;

    walking_pace[3].levels[2].slow_pace = 5.14989;  // 3.2 mph
    walking_pace[3].levels[2].fast_pace = 5.63269;  // 3.5 mph
    walking_pace[3].levels[2].speed = (walking_pace[3].levels[2].slow_pace + walking_pace[3].levels[2].fast_pace) / 2.0;

    walking_pace[3].levels[3].slow_pace = 5.95456;  // 3.7 mph
    walking_pace[3].levels[3].fast_pace = 6.43736;  // 4.0 mph
    walking_pace[3].levels[3].speed = (walking_pace[3].levels[3].slow_pace + walking_pace[3].levels[3].fast_pace) / 2.0;

    walking_pace[3].levels[4].slow_pace = 6.75923;  // 4.2 mph
    walking_pace[3].levels[4].fast_pace = 7.24203;  // 4.5 mph
    walking_pace[3].levels[4].speed = (walking_pace[3].levels[4].slow_pace + walking_pace[3].levels[4].fast_pace) / 2.0;

    walking_pace[3].levels[5].slow_pace = 7.40296;  // 4.6 mph
    walking_pace[3].levels[5].fast_pace = 8.04670;  // 5.0 mph
    walking_pace[3].levels[5].speed = (walking_pace[3].levels[5].slow_pace + walking_pace[3].levels[5].fast_pace) / 2.0;

    walking_pace[3].levels[6].slow_pace = 8.20764;  // 5.1 mph
    walking_pace[3].levels[6].fast_pace = 8.85137;  // 5.5 mph
    walking_pace[3].levels[6].speed = (walking_pace[3].levels[6].slow_pace + walking_pace[3].levels[6].fast_pace) / 2.0;

    walking_pace[3].levels[7].slow_pace = 8.85137;  // 5.5 mph
    walking_pace[3].levels[7].fast_pace = 9.65605;  // 6.0 mph
    walking_pace[3].levels[7].speed = (walking_pace[3].levels[7].slow_pace + walking_pace[3].levels[7].fast_pace) / 2.0;

    walking_pace[3].levels[8].slow_pace = 9.65605;  // 6.0 mph
    walking_pace[3].levels[8].fast_pace = 10.46072; // 6.5 mph
    walking_pace[3].levels[8].speed = (walking_pace[3].levels[8].slow_pace + walking_pace[3].levels[8].fast_pace) / 2.0;

    walking_pace[4].value = 4;
    walking_pace[4].display_name = QStringLiteral("Max");
    for (int i = 0; i < 10; i++) {
        walking_pace[4].levels[i].display_name = QStringLiteral("Level %1").arg(i+1);
        walking_pace[4].levels[i].slug = QStringLiteral("level_%1").arg(i+1);
    }
    // Max pace levels (2.6-5.6 mph to 6.6-9.6 mph)
    walking_pace[4].levels[0].slow_pace = 4.18428;  // 2.6 mph
    walking_pace[4].levels[0].fast_pace = 9.01231;  // 5.6 mph
    walking_pace[4].levels[0].speed = (walking_pace[4].levels[0].slow_pace + walking_pace[4].levels[0].fast_pace) / 2.0;

    walking_pace[4].levels[1].slow_pace = 4.98895;  // 3.1 mph
    walking_pace[4].levels[1].fast_pace = 9.81698;  // 6.1 mph
    walking_pace[4].levels[1].speed = (walking_pace[4].levels[1].slow_pace + walking_pace[4].levels[1].fast_pace) / 2.0;

    walking_pace[4].levels[2].slow_pace = 5.79362;  // 3.6 mph
    walking_pace[4].levels[2].fast_pace = 10.62165; // 6.6 mph
    walking_pace[4].levels[2].speed = (walking_pace[4].levels[2].slow_pace + walking_pace[4].levels[2].fast_pace) / 2.0;

    walking_pace[4].levels[3].slow_pace = 6.59829;  // 4.1 mph
    walking_pace[4].levels[3].fast_pace = 11.42632; // 7.1 mph
    walking_pace[4].levels[3].speed = (walking_pace[4].levels[3].slow_pace + walking_pace[4].levels[3].fast_pace) / 2.0;

    walking_pace[4].levels[4].slow_pace = 7.40296;  // 4.6 mph
    walking_pace[4].levels[4].fast_pace = 12.23098; // 7.6 mph
    walking_pace[4].levels[4].speed = (walking_pace[4].levels[4].slow_pace + walking_pace[4].levels[4].fast_pace) / 2.0;

    walking_pace[4].levels[5].slow_pace = 8.20764;  // 5.1 mph
    walking_pace[4].levels[5].fast_pace = 13.03565; // 8.1 mph
    walking_pace[4].levels[5].speed = (walking_pace[4].levels[5].slow_pace + walking_pace[4].levels[5].fast_pace) / 2.0;

    walking_pace[4].levels[6].slow_pace = 9.01231;  // 5.6 mph
    walking_pace[4].levels[6].fast_pace = 13.84032; // 8.6 mph
    walking_pace[4].levels[6].speed = (walking_pace[4].levels[6].slow_pace + walking_pace[4].levels[6].fast_pace) / 2.0;

    walking_pace[4].levels[7].slow_pace = 9.81698;  // 6.1 mph
    walking_pace[4].levels[7].fast_pace = 14.64498; // 9.1 mph
    walking_pace[4].levels[7].speed = (walking_pace[4].levels[7].slow_pace + walking_pace[4].levels[7].fast_pace) / 2.0;

    walking_pace[4].levels[8].slow_pace = 10.62165; // 6.6 mph
    walking_pace[4].levels[8].fast_pace = 15.44965; // 9.6 mph
    walking_pace[4].levels[8].speed = (walking_pace[4].levels[8].slow_pace + walking_pace[4].levels[8].fast_pace) / 2.0;

    connect(timer, &QTimer::timeout, this, &peloton::checkWorkoutStatus);

    PZP = new powerzonepack(bl, this);
    HFB = new homefitnessbuddy(bl, this);

    connect(PZP, &powerzonepack::workoutStarted, this, &peloton::pzp_trainrows);
    connect(PZP, &powerzonepack::loginState, this, &peloton::pzp_loginState);
    connect(HFB, &homefitnessbuddy::workoutStarted, this, &peloton::hfb_trainrows);

    connect(this, &peloton::workoutStarted, this, [this]() { loadingWorkout = false; });

    // Connect signal for user profile changes. Not queued: a reply for the user before could come first
    if (homeform::singleton()) {
        connect(homeform::singleton(), &homeform::userProfileChanged, this, &peloton::onUserProfileChanged);
    }

    // homeform creates this object while the app starts: the login goes on when the reply is here
    peloton_refreshtoken();
}

QNetworkAccessManager *peloton::newNetwork() { return network ? network(this) : new QNetworkAccessManager(this); }

// Drops the login, the polling and the class on their way: what comes back later is of the user or of the login before
void peloton::cancelRequests() {
    timer->stop();
    needsReauth = false;
    mgr->disconnect(this);
    mgr->deleteLater(); // with its replies and the retries that wait for it
    mgr = newNetwork();
    if (loadingWorkout) {
        // not given to homeform yet: the next workout list finds it again
        loadingWorkout = false;
        current_workout_status.clear();
    }
}

void peloton::startWithSavedToken() {
    QSettings settings;
    QString userId = settings.value(QZSettings::peloton_current_user_id, QZSettings::default_peloton_current_user_id).toString();
    qDebug() << "userId" << userId;

    if (!getPelotonTokenForUser(QZSettings::peloton_accesstoken, userId, QZSettings::default_peloton_accesstoken).toString().length()) {
        qDebug() << QStringLiteral("invalid peloton credentials");
        return;
    }

    startEngine();
}

void peloton::pzp_loginState(bool ok) { emit pzpLoginState(ok); }

void peloton::hfb_trainrows(QList<trainrow> *list) {
    if (!loadingWorkout) {
        return;
    }
    trainrows.clear();
    for (const trainrow r : qAsConst(*list)) {

        trainrows.append(r);
    }
    if (trainrows.isEmpty()) {
        current_api = no_metrics;
    }

    emit workoutStarted(current_workout_name, current_instructor_name);
}

void peloton::pzp_trainrows(QList<trainrow> *list) {
    if (!loadingWorkout) {
        return;
    }

    trainrows.clear();
    for (const trainrow &r : qAsConst(*list)) {

        trainrows.append(r);
    }
    if (trainrows.isEmpty()) {
        current_api = no_metrics;
    }

    emit workoutStarted(current_workout_name, current_instructor_name);
}

void peloton::startEngine() {
    if (peloton_credentials_wrong) {
        return;
    }

    QSettings settings;
    QString userId = settings.value(QZSettings::peloton_current_user_id).toString();
    cancelRequests(); // one login at a time
    connect(mgr, &QNetworkAccessManager::finished, this, &peloton::login_onfinish);
        
    QUrl url(QStringLiteral("https://api-3p.onepeloton.com/api/v1/me"));
    qDebug() << "peloton::getMe" << url;
    QNetworkRequest request(url);

    RAWHEADER
    
    //qDebug() << getPelotonTokenForUser(QZSettings::peloton_accesstoken, userId, QZSettings::default_peloton_accesstoken).toString().toLatin1() << request.rawHeader(QByteArray("authorization"));
    
    mgr->get(request);
}

void peloton::checkWorkoutStatus() {
    if (peloton_credentials_wrong) {
        return;
    }
    
    // Controllo prioritario per re-auth
    if (needsReauth) {
        needsReauth = false;
        startEngine(); // Re-autenticazione sicura
        return;
    }
    
    timer->stop();
    getWorkoutList(1);
}

void peloton::login_onfinish(QNetworkReply *reply) {
    disconnect(mgr, &QNetworkAccessManager::finished, this, &peloton::login_onfinish);

    QByteArray payload = reply->readAll(); // JSON
    QJsonParseError parseError;
    QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    QJsonObject json = document.object();
    int status = json[QStringLiteral("status")].toInt();

    if (log_request) {
        qDebug() << QStringLiteral("login_onfinish") << document << payload;
    } else {
        qDebug() << QStringLiteral("login_onfinish");
    }
    
    // Check if document is empty, and if so, retry after 5 seconds
    if (document.isEmpty()) {
        qDebug() << QStringLiteral("login_onfinish: Empty document received, retrying in 5 seconds");
        refreshTried = false; // probably no network: a refresh that failed may not have reached the server
        QTimer::singleShot(5000, mgr, [this]() { startEngine(); });
        return;
    }

    if ((status == 401 || status == 403) && tempAccessToken.isEmpty() && !refreshTried) {
        // the saved access token is not accepted any more, whatever its age says: once with a new one
        qDebug() << QStringLiteral("login_onfinish: saved access token refused, refreshing it");
        requestNewToken();
        return;
    }

    if (status != 0) {

        peloton_credentials_wrong = true;
        qDebug() << QStringLiteral("invalid peloton credentials during login ") << status;
        if (homeform::singleton()) {
            homeform::singleton()->setToastRequested(QObject::tr("Peloton Auth Failed!"));
        }
        emit loginState(false);
        return;
    }

    const QString newUserId = document[QStringLiteral("id")].toString();
    // logged in with the saved token alone; after a refresh the message comes below
    if (!refreshTried && tempAccessToken.isEmpty() && newUserId != user_id && homeform::singleton()) {
        homeform::singleton()->setToastRequested(
            QObject::tr("Welcome %1").arg(document[QStringLiteral("username")].toString()));
    }
    refreshTried = false;
    user_id = newUserId;
    total_workout = document[QStringLiteral("total_workouts")].toInt();

    QSettings settings;
    // if it's a new user
    if(user_id.compare(settings.value(QZSettings::peloton_current_user_id, QZSettings::default_peloton_current_user_id).toString()) || !tempAccessToken.isEmpty()) {
        qDebug() << "new peloton user id, saving information..." << user_id;
        settings.setValue(QZSettings::peloton_current_user_id, user_id);
        if (!tempAccessToken.isEmpty()) {
            savePelotonTokenForUser(QZSettings::peloton_accesstoken, tempAccessToken, user_id);
            savePelotonTokenForUser(QZSettings::peloton_refreshtoken, tempRefreshToken, user_id);
            savePelotonTokenForUser(QZSettings::peloton_expires, tempExpiresAt, user_id);
            tempAccessToken.clear();
            tempRefreshToken.clear();
            qDebug() << "Assigned temporary tokens to new user:" << user_id;
            if(homeform::singleton()) {
                homeform::singleton()->setToastRequested(QObject::tr("Welcome %1").arg(document[QStringLiteral("username")].toString()));
            }
        } else {
            settings.setValue(getPelotonSettingKey(QZSettings::peloton_refreshtoken, user_id), settings.value(QZSettings::peloton_refreshtoken, QZSettings::default_peloton_refreshtoken).toString());
            settings.setValue(getPelotonSettingKey(QZSettings::peloton_accesstoken, user_id), settings.value(QZSettings::peloton_accesstoken, QZSettings::default_peloton_accesstoken).toString());
        }
    }
    

    qDebug() << "user_id" << user_id << "total workout" << total_workout;
    
    emit loginState(!user_id.isEmpty());

    getWorkoutList(1);
}

void peloton::workoutlist_onfinish(QNetworkReply *reply) {
    disconnect(mgr, &QNetworkAccessManager::finished, this, &peloton::workoutlist_onfinish);

    QByteArray payload = reply->readAll(); // JSON
    QJsonParseError parseError;
    current_workout = QJsonDocument::fromJson(payload, &parseError);
    QJsonObject json = current_workout.object();
    QJsonArray data = json[QStringLiteral("data")].toArray();
    qDebug() << QStringLiteral("peloton::workoutlist_onfinish data") << payload << data;

    if (data.isEmpty()) {
        qDebug() << QStringLiteral(
            "peloton::workoutlist_onfinish Peloton API doesn't answer, triggering re-auth");
        needsReauth = true;  // Forza re-auth al prossimo ciclo
        timer->start(10s);   // Mantiene timing originale
        return;
    }

    QString id = data.at(0)[QStringLiteral("id")].toString();
    QString status = data.at(0)[QStringLiteral("status")].toString();
    start_time = data.at(0)[QStringLiteral("start_time")].toInt();

    if ((status.contains(QStringLiteral("IN_PROGRESS"),
                         Qt::CaseInsensitive) && // NOTE: removed toUpper because of qstring-insensitive-allocation
         !current_workout_status.contains(QStringLiteral("IN_PROGRESS"))) ||
        (status.contains(QStringLiteral("IN_PROGRESS"), Qt::CaseInsensitive) && id != current_workout_id) ||
        testMode) { // NOTE: removed toUpper because of qstring-insensitive-allocation

        if (testMode)
            id = "eaa6f381891443b995f68f89f9a178be";
        current_workout_id = id;

        // starting a workout
        qDebug() << QStringLiteral("peloton::workoutlist_onfinish workoutlist_onfinish IN PROGRESS!");

        if ((bluetoothManager && bluetoothManager->device()) || testMode) {
            loadingWorkout = true;
            getSummary(id);
            timer->start(1min); // timeout request
            current_workout_status = status;
        } else {
            timer->start(10s); // check for a status changed
            // I don't need to set current_workout_status because the bike was missing and then I didn't set the
            // workout
        }
    } else {

        // getSummary(current_workout_id); // debug
        timer->start(10s); // check for a status changed
        current_workout_status = status;
        current_workout_id = id;
    }

    if (log_request) {
        qDebug() << QStringLiteral("peloton::workoutlist_onfinish") << current_workout;
    }
    qDebug() << QStringLiteral("peloton::workoutlist_onfinish current workout id") << current_workout_id;
}

void peloton::summary_onfinish(QNetworkReply *reply) {
    disconnect(mgr, &QNetworkAccessManager::finished, this, &peloton::summary_onfinish);

    QByteArray payload = reply->readAll(); // JSON
    QJsonParseError parseError;
    current_workout_summary = QJsonDocument::fromJson(payload, &parseError);

    if (log_request) {
        qDebug() << QStringLiteral("peloton::summary_onfinish") << current_workout_summary;
    } else {
        qDebug() << QStringLiteral("peloton::summary_onfinish");
    }

    workout_retry_count = 0;

    getWorkout(current_workout_id);
}

void peloton::instructor_onfinish(QNetworkReply *reply) {
    disconnect(mgr, &QNetworkAccessManager::finished, this, &peloton::instructor_onfinish);

    QSettings settings;
    QByteArray payload = reply->readAll(); // JSON
    QJsonParseError parseError;
    instructor = QJsonDocument::fromJson(payload, &parseError);
    current_instructor_name = instructor.object()[QStringLiteral("name")].toString();

    if (log_request) {
        qDebug() << QStringLiteral("instructor_onfinish") << instructor;
    } else {
        qDebug() << QStringLiteral("instructor_onfinish");
    }

    QString air_time = current_original_air_time.toString(settings.value(QZSettings::peloton_date_format, QZSettings::default_peloton_date_format).toString());
    qDebug() << QStringLiteral("air_time ") + air_time;
    if (settings.value(QZSettings::peloton_date, QZSettings::default_peloton_date)
            .toString()
            .contains(QStringLiteral("Before"))) {
        current_workout_name = air_time + QStringLiteral(" ") + current_workout_name;
    } else if (settings.value(QZSettings::peloton_date, QZSettings::default_peloton_date)
                   .toString()
                   .contains(QStringLiteral("After"))) {
        current_workout_name = current_workout_name + QStringLiteral(" ") + air_time;
    }
    emit workoutChanged(current_workout_name, current_instructor_name);

    /*
    if (workout_name.toUpper().contains(QStringLiteral("POWER ZONE"))) {
        qDebug() << QStringLiteral("!!Peloton Power Zone Ride Override!!");
        getPerformance(current_workout_id);
    } else*/
    { getRide(current_ride_id); }
}

void peloton::downloadImage() {
    if (current_image_downloaded) {
        delete current_image_downloaded;
        current_image_downloaded = 0;
    }
    if (!current_image_url.isEmpty()) {
        current_image_downloaded = new fileDownloader(current_image_url);
    }
}

void peloton::workout_onfinish(QNetworkReply *reply) {
    disconnect(mgr, &QNetworkAccessManager::finished, this, &peloton::workout_onfinish);

    QByteArray payload = reply->readAll(); // JSON
    QJsonParseError parseError;
    workout = QJsonDocument::fromJson(payload, &parseError);

    if (workout.isNull() && workout_retry_count < 3) {
        workout_retry_count++;
        qDebug() << "Empty JSON document received, retry attempt" << workout_retry_count;
        QTimer::singleShot(2000, mgr, [this]() {
            getWorkout(current_workout_id);
        });
        return;
    } else if (workout.isNull() && workout_retry_count >= 3) {
        if(homeform::singleton())
            homeform::singleton()->setToastRequested(QObject::tr("Error: Failed to load workout data after 3 attempts"));
    }
    workout_retry_count = 0;

    QJsonObject ride = workout.object()[QStringLiteral("ride")].toObject();
    current_workout_name = ride[QStringLiteral("title")].toString();
    current_instructor_id = ride[QStringLiteral("instructor_id")].toString();
    current_ride_id = ride[QStringLiteral("id")].toString();
    current_workout_type = ride[QStringLiteral("fitness_discipline")].toString();
    current_pedaling_duration = ride[QStringLiteral("duration")].toInt();
    current_image_url = ride[QStringLiteral("image_url")].toString();

    qint64 time = ride[QStringLiteral("scheduled_start_time")].toInt();
    qDebug() << QStringLiteral("scheduled_start_time") << time;
    qDebug() << QStringLiteral("duration") << current_pedaling_duration;

    current_original_air_time = QDateTime::fromSecsSinceEpoch(time, Qt::UTC);

    if (log_request) {
        qDebug() << QStringLiteral("peloton::workout_onfinish") << workout;
        if (isWalkingWorkout()) {
            qDebug() << "Detected walking-based workout:" << current_workout_name << "Type:" << current_workout_type;
        }
    } else {
        qDebug() << QStringLiteral("peloton::workout_onfinish");
    }

    getInstructor(current_instructor_id);
}

int peloton::getIntroOffset() {
    return first_target_metrics_start_offset;
}

void peloton::ride_onfinish(QNetworkReply *reply) {
    disconnect(mgr, &QNetworkAccessManager::finished, this, &peloton::ride_onfinish);

    first_target_metrics_start_offset = 60; // default value

    QByteArray payload = reply->readAll(); // JSON
    QJsonParseError parseError;
    QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
    QJsonObject ride = document.object();
    current_spotify_tracks = spotifyTracksFromRide(ride);

    // ride.pedaling_start_offset and instructor_cues[0].offset.start is
    // generally 60s for the intro, but let's ignore this since we assume
    // people are starting the workout after the intro
    QJsonArray instructor_cues = ride[QStringLiteral("instructor_cues")].toArray();

    trainrows.clear();
    if (instructor_cues.count() > 0)
        trainrows.reserve(instructor_cues.count() + 1);

    QSettings settings;
    QString difficulty =
        settings.value(QZSettings::peloton_difficulty, QZSettings::default_peloton_difficulty).toString();
    QJsonObject segments = ride[QStringLiteral("segments")].toObject();
    QJsonArray segments_segment_list = segments[QStringLiteral("segment_list")].toArray();

    for (int i = 0; i < instructor_cues.count(); i++) {
        QJsonObject instructor_cue = instructor_cues.at(i).toObject();
        QJsonObject offsets = instructor_cue[QStringLiteral("offsets")].toObject();
        QJsonObject resistance_range = instructor_cue[QStringLiteral("resistance_range")].toObject();
        QJsonObject cadence_range = instructor_cue[QStringLiteral("cadence_range")].toObject();

        if (resistance_range.count() == 0 && cadence_range.count() == 0) {
            qDebug() << "no resistance and cadence found!";
            continue;
        }

        trainrow r;
        int duration = offsets[QStringLiteral("end")].toInt() - offsets[QStringLiteral("start")].toInt();
        if (i != 0) {
            // offsets have a 1s gap
            duration++;
        }

        r.lower_requested_peloton_resistance = resistance_range[QStringLiteral("lower")].toInt();
        r.upper_requested_peloton_resistance = resistance_range[QStringLiteral("upper")].toInt();

        r.lower_cadence = cadence_range[QStringLiteral("lower")].toInt();
        r.upper_cadence = cadence_range[QStringLiteral("upper")].toInt();

        r.average_requested_peloton_resistance =
            (r.lower_requested_peloton_resistance + r.upper_requested_peloton_resistance) / 2;
        r.average_cadence = (r.lower_cadence + r.upper_cadence) / 2;

        if (bluetoothManager && bluetoothManager->device()) {
            if (bluetoothManager->device()->deviceType() == BIKE) {
                r.lower_resistance = ((bike *)bluetoothManager->device())
                                         ->pelotonToBikeResistance(resistance_range[QStringLiteral("lower")].toInt());
                r.upper_resistance = ((bike *)bluetoothManager->device())
                                         ->pelotonToBikeResistance(resistance_range[QStringLiteral("upper")].toInt());
                r.average_resistance = ((bike *)bluetoothManager->device())
                                           ->pelotonToBikeResistance(r.average_requested_peloton_resistance);
            } else if (bluetoothManager->device()->deviceType() == ELLIPTICAL) {
                r.lower_resistance =
                    ((elliptical *)bluetoothManager->device())
                        ->pelotonToEllipticalResistance(resistance_range[QStringLiteral("lower")].toInt());
                r.upper_resistance =
                    ((elliptical *)bluetoothManager->device())
                        ->pelotonToEllipticalResistance(resistance_range[QStringLiteral("upper")].toInt());
                r.average_resistance = ((elliptical *)bluetoothManager->device())
                                           ->pelotonToEllipticalResistance(r.average_requested_peloton_resistance);
            }
        }

        // Set for compatibility
        if (difficulty == QStringLiteral("average")) {
            r.resistance = r.average_resistance;
            r.requested_peloton_resistance = r.average_requested_peloton_resistance;
            r.cadence = r.average_cadence;
        } else if (difficulty == QStringLiteral("upper")) {
            r.resistance = r.upper_resistance;
            r.requested_peloton_resistance = r.upper_requested_peloton_resistance;
            r.cadence = r.upper_cadence;
        } else { // lower
            r.resistance = r.lower_resistance;
            r.requested_peloton_resistance = r.lower_requested_peloton_resistance;
            r.cadence = r.lower_cadence;
        }

        // in order to have compact rows in the training program to have an Remaining Time tile set correctly
        if (i == 0 ||
            (r.lower_requested_peloton_resistance != trainrows.last().lower_requested_peloton_resistance ||
             r.upper_requested_peloton_resistance != trainrows.last().upper_requested_peloton_resistance ||
             r.lower_cadence != trainrows.last().lower_cadence || r.upper_cadence != trainrows.last().upper_cadence)) {
            r.duration = QTime(0, 0, 0).addSecs(duration);
            trainrows.append(r);
        } else {
            trainrows.last().duration = trainrows.last().duration.addSecs(duration);
        }
    }

    bool atLeastOnePower = false;
    if (trainrows.empty() && !segments_segment_list.isEmpty() &&
        bluetoothManager->device()->deviceType() != ROWING &&
        bluetoothManager->device()->deviceType() != TREADMILL) {
        foreach (QJsonValue o, segments_segment_list) {
            QJsonArray subsegments_v2 = o["subsegments_v2"].toArray();
            if (!subsegments_v2.isEmpty()) {
                foreach (QJsonValue s, subsegments_v2) {
                    trainrow r;
                    QString zone = s["display_name"].toString();
                    int len = s["length"].toInt();
                    if (!zone.toUpper().compare(QStringLiteral("SPIN UPS")) ||
                        !zone.toUpper().compare(QStringLiteral("SPIN-UPS"))) {
                        bool peloton_spinups_autoresistance =
                            settings
                                .value(QZSettings::peloton_spinups_autoresistance,
                                       QZSettings::default_peloton_spinups_autoresistance)
                                .toBool();
                        uint32_t Duration = len;
                        if (peloton_spinups_autoresistance) {
                            double PowerLow = 0.5;
                            double PowerHigh = 0.83;
                            for (uint32_t i = 0; i < Duration; i++) {
                                trainrow row;
                                row.duration = QTime(0, 0, 1, 0);
                                row.rampDuration =
                                    QTime((Duration - i) / 3600, (Duration - i) / 60, (Duration - i) % 60, 0);
                                row.rampElapsed = QTime(i / 3600, i / 60, i % 60, 0);
                                if (PowerHigh > PowerLow) {
                                    row.power = (PowerLow + (((PowerHigh - PowerLow) / Duration) * i)) *
                                                settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble();
                                } else {
                                    row.power = (PowerLow - (((PowerLow - PowerHigh) / Duration) * i)) *
                                                settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble();
                                }
                                qDebug() << row.duration << "power" << row.power << row.rampDuration << row.rampElapsed;
                                trainrows.append(row);
                            }
                        } else {
                            r.duration = QTime(0, len / 60, len % 60, 0);
                            r.power = -1;
                            trainrows.append(r);
                        }
                    } else if (!zone.toUpper().compare(QStringLiteral("DESCENDING RECOVERY"))) {
                        uint32_t Duration = len;
                        double PowerLow = 0.5;
                        double PowerHigh = 0.45;
                        for (uint32_t i = 0; i < Duration; i++) {
                            trainrow row;
                            row.duration = QTime(0, 0, 1, 0);
                            row.rampDuration =
                                QTime((Duration - i) / 3600, (Duration - i) / 60, (Duration - i) % 60, 0);
                            row.rampElapsed = QTime(i / 3600, i / 60, i % 60, 0);
                            if (PowerHigh > PowerLow) {
                                row.power = (PowerLow + (((PowerHigh - PowerLow) / Duration) * i)) *
                                            settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble();
                            } else {
                                row.power = (PowerLow - (((PowerLow - PowerHigh) / Duration) * i)) *
                                            settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble();
                            }
                            qDebug() << row.duration << "power" << row.power << row.rampDuration << row.rampElapsed;
                            trainrows.append(row);
                        }
                    } else if (!zone.toUpper().compare(QStringLiteral("RECOVERY"))) {
                        r.duration = QTime(0, len / 60, len % 60, 0);
                        r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 0.45;
                        trainrows.append(r);
                        qDebug() << r.duration << "power" << r.power;
                    } else if (!zone.toUpper().compare(QStringLiteral("FLAT ROAD"))) {
                        r.duration = QTime(0, len / 60, len % 60, 0);
                        r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 0.50;
                        trainrows.append(r);
                        qDebug() << r.duration << "power" << r.power;
                    } else if (!zone.toUpper().compare(QStringLiteral("SWEET SPOT"))) {
                        r.duration = QTime(0, len / 60, len % 60, 0);
                        r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 0.91;
                        trainrows.append(r);
                        qDebug() << r.duration << "power" << r.power;
                    } else if (!zone.toUpper().compare(QStringLiteral("INTERVALS"))) {
                        r.duration = QTime(0, len / 60, len % 60, 0);
                        r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 0.75;
                        trainrows.append(r);
                        qDebug() << r.duration << "power" << r.power;
                    } else if (!zone.toUpper().compare(QStringLiteral("ZONE 1"))) {
                        r.duration = QTime(0, len / 60, len % 60, 0);
                        r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 0.50;
                        if (r.power != -1) {
                            atLeastOnePower = true;
                        }
                        trainrows.append(r);
                        qDebug() << r.duration << "power" << r.power;
                    } else if (!zone.toUpper().compare(QStringLiteral("ZONE 2"))) {
                        r.duration = QTime(0, len / 60, len % 60, 0);
                        r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 0.66;
                        if (r.power != -1) {
                            atLeastOnePower = true;
                        }
                        trainrows.append(r);
                        qDebug() << r.duration << "power" << r.power;
                    } else if (!zone.toUpper().compare(QStringLiteral("ZONE 3"))) {
                        r.duration = QTime(0, len / 60, len % 60, 0);
                        r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 0.83;
                        if (r.power != -1) {
                            atLeastOnePower = true;
                        }
                        trainrows.append(r);
                        qDebug() << r.duration << "power" << r.power;
                    } else if (!zone.toUpper().compare(QStringLiteral("ZONE 4"))) {
                        r.duration = QTime(0, len / 60, len % 60, 0);
                        r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 0.98;
                        if (r.power != -1) {
                            atLeastOnePower = true;
                        }
                        trainrows.append(r);
                        qDebug() << r.duration << "power" << r.power;
                    } else if (!zone.toUpper().compare(QStringLiteral("ZONE 5"))) {
                        r.duration = QTime(0, len / 60, len % 60, 0);
                        r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 1.13;
                        if (r.power != -1) {
                            atLeastOnePower = true;
                        }
                        trainrows.append(r);
                        qDebug() << r.duration << "power" << r.power;
                    } else if (!zone.toUpper().compare(QStringLiteral("ZONE 6"))) {
                        r.duration = QTime(0, len / 60, len % 60, 0);
                        r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 1.35;
                        if (r.power != -1) {
                            atLeastOnePower = true;
                        }
                        trainrows.append(r);
                        qDebug() << r.duration << "power" << r.power;
                    } else if (!zone.toUpper().compare(QStringLiteral("ZONE 7"))) {
                        r.duration = QTime(0, len / 60, len % 60, 0);
                        r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 1.5;
                        if (r.power != -1) {
                            atLeastOnePower = true;
                        }
                        trainrows.append(r);
                        qDebug() << r.duration << "power" << r.power;
                    } else {
                        if(len > 0 && atLeastOnePower) {
                            r.duration = QTime(0, len / 60, len % 60, 0);
                            r.power = -1;
                            qDebug() << "ERROR not handled!" << zone;
                            trainrows.append(r);
                        }
                    }
                }
            }
        }
        // this list doesn't have nothing useful for this session
        if (!atLeastOnePower) {
            trainrows.clear();
        }
    } else if (bluetoothManager->device()->deviceType() == ROWING) {
        QJsonObject target_metrics_data_list = ride[QStringLiteral("target_metrics_data")].toObject();
        QJsonArray pace_intensities_list = target_metrics_data_list[QStringLiteral("pace_intensities")].toArray();

        int pace_count = 0;        
        rower_pace_offset = 1;

        foreach (QJsonValue o, pace_intensities_list) {
            if(o["value"].toInt() < 0) {
                if(abs(o["value"].toInt()) > rower_pace_offset)
                    rower_pace_offset = abs(o["value"].toInt());
            }
        }
        
        qDebug() << "rower_pace_offset" << rower_pace_offset;

        foreach (QJsonValue o, pace_intensities_list) {
            qDebug() << o;
            pace_count = o["value"].toInt() + rower_pace_offset;
            if (pace_count < 5 && pace_count >= 0) {
                rower_pace[pace_count].display_name = o["display_name"].toString();
                rower_pace[pace_count].value = o["value"].toInt();

                QJsonArray levels = o["pace_levels"].toArray();
                if (levels.count() > 10) {
                    qDebug() << "peloton pace levels had been changed!";
                }
                int count = 0;
                foreach (QJsonValue level, levels) {
                    if(level["slug"].toString().split("_").count() > 1 ) {
                        count = level["slug"].toString().split("_")[1].toInt() - 1;
                        if (count >= 0 && count < 11) {
                            rower_pace[pace_count].levels[count].fast_pace = level["fast_pace"].toDouble();
                            rower_pace[pace_count].levels[count].slow_pace = level["slow_pace"].toDouble();
                            rower_pace[pace_count].levels[count].display_name = level["display_name"].toString();
                            rower_pace[pace_count].levels[count].slug = level["slug"].toString();
                            
                            qDebug() << count << level << rower_pace[pace_count].levels[count].display_name
                            << rower_pace[pace_count].levels[count].fast_pace
                            << rower_pace[pace_count].levels[count].slow_pace
                            << rower_pace[pace_count].levels[count].slug;
                        } else {
                            qDebug() << level["slug"].toString() << "slug error";
                        }
                    } else {
                        qDebug() << level["slug"].toString() << "slug count error";
                    }
                }
                qDebug() << pace_count << rower_pace[pace_count].display_name << rower_pace[pace_count].value;
            } else {
                qDebug() << "pace_count error!";
            }
        }
    }

    QJsonObject target_metrics_data_list = ride[QStringLiteral("target_metrics_data")].toObject();
    if (!target_metrics_data_list.isEmpty()) {
        QJsonArray target_metrics = target_metrics_data_list["target_metrics"].toArray();
        if (!target_metrics.isEmpty()) {
            // Find the minimum start offset instead of assuming first element is chronologically first
            int min_start_offset = INT_MAX;
            for (const QJsonValue &metric : target_metrics) {
                QJsonObject metric_obj = metric.toObject();
                QJsonObject offsets = metric_obj["offsets"].toObject();
                if (!offsets.isEmpty()) {
                    int start = offsets["start"].toInt();
                    if (start < min_start_offset) {
                        min_start_offset = start;
                    }
                }
            }
            if (min_start_offset != INT_MAX) {
                first_target_metrics_start_offset = min_start_offset;
                qDebug() << "First target metrics start offset (minimum found):" << first_target_metrics_start_offset;
            }
        }
    }
    if (trainrows.empty() && !target_metrics_data_list.isEmpty() &&
        bluetoothManager->device()->deviceType() != ROWING &&
        bluetoothManager->device()->deviceType() != TREADMILL) {
        QJsonArray target_metrics = target_metrics_data_list["target_metrics"].toArray();

        bool atLeastOnePower = false;
        int lastEnd = 60; // Starting offset, similar to performance_onfinish

        // Convert QJsonArray to QList for sorting by start time
        QList<QJsonValue> sortedMetrics;
        for (const QJsonValue &metric : target_metrics) {
            sortedMetrics.append(metric);
        }

               // Sort the list by "start" time to ensure proper order
        std::sort(sortedMetrics.begin(), sortedMetrics.end(), [](const QJsonValue &a, const QJsonValue &b) {
            int startA = a.toObject()[QStringLiteral("offsets")].toObject()[QStringLiteral("start")].toInt();
            int startB = b.toObject()[QStringLiteral("offsets")].toObject()[QStringLiteral("start")].toInt();
            return startA < startB;
        });

        for (const QJsonValue& segment : sortedMetrics) {
            QJsonObject segmentObj = segment.toObject();
            QJsonObject offsets = segmentObj["offsets"].toObject();
            QJsonArray metrics = segmentObj["metrics"].toArray();
            QString segment_type = segmentObj["segment_type"].toString();

            int start = offsets["start"].toInt();
            int end = offsets["end"].toInt();

            // Check if there's a gap from previous segment and add filler if needed
            if (!trainrows.isEmpty()) {
                int expectedStart = lastEnd + 1;
                if (start > expectedStart) {
                    // Add gap row for missing time
                    trainrow gapRow;
                    int gapDuration = start - expectedStart;
                    gapRow.duration = QTime(0, gapDuration / 60, gapDuration % 60, 0);
                    gapRow.power = -1; // No power target for gap
                    qDebug() << "Adding gap row of" << gapDuration << "seconds from" << expectedStart << "to" << (start - 1);
                    trainrows.append(gapRow);
                }
            }

            lastEnd = end;

            // Handle floor segments (bootcamp workouts)
            if (segment_type.contains("floor") || segment_type.contains("free_mode")) {
                trainrow r;
                r.duration = QTime(0, 0, 0).addSecs(end - start + 1);
                r.power = -1; // No power target for floor segments
                trainrows.append(r);
                qDebug() << r.duration << "floor segment - no cycling metrics" << "time range" << start << "-" << end;
                continue;
            }

            trainrow r;
            r.duration = QTime(0, 0, 0).addSecs(end - start + 1);

            bool isPowerZone = false;
            bool hasResistanceCadence = false;
            int powerZone = 0;
            int lowerResistance = 0, upperResistance = 0;
            int lowerCadence = 0, upperCadence = 0;

            // Analyze metrics to determine workout type
            for (const QJsonValue& metricValue : metrics) {
                QJsonObject metric = metricValue.toObject();
                QString name = metric["name"].toString();

                if (name == "power_zone") {
                    isPowerZone = true;
                    int lower = metric["lower"].toInt();
                    int upper = metric["upper"].toInt();

                    // Use difficulty setting for power zone
                    if (difficulty == QStringLiteral("average")) {
                        powerZone = (lower + upper) / 2;
                    } else if (difficulty == QStringLiteral("upper")) {
                        powerZone = upper;
                    } else { // lower
                        powerZone = lower;
                    }
                } else if (name == "resistance") {
                    hasResistanceCadence = true;
                    lowerResistance = metric["lower"].toInt();
                    upperResistance = metric["upper"].toInt();
                } else if (name == "cadence") {
                    hasResistanceCadence = true;
                    lowerCadence = metric["lower"].toInt();
                    upperCadence = metric["upper"].toInt();
                }
            }

            if (isPowerZone) {
                // Handle power zone workout
                switch(powerZone) {
                case 1:
                    r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 0.50;
                    break;
                case 2:
                    r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 0.66;
                    break;
                case 3:
                    r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 0.83;
                    break;
                case 4:
                    r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 0.98;
                    break;
                case 5:
                    r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 1.13;
                    break;
                case 6:
                    r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 1.35;
                    break;
                case 7:
                    r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 1.5;
                    break;
                default:
                    qDebug() << "ERROR: Unhandled power zone!" << powerZone;
                    r.power = -1;
                    break;
                }
                if (r.power != -1) {
                    atLeastOnePower = true;
                }
                qDebug() << r.duration << "power zone" << powerZone << "power" << r.power << "time range" << start << "-" << end;
            } else if (hasResistanceCadence) {
                // Handle resistance/cadence workout
                r.lower_requested_peloton_resistance = lowerResistance;
                r.upper_requested_peloton_resistance = upperResistance;
                r.lower_cadence = lowerCadence;
                r.upper_cadence = upperCadence;

                r.average_requested_peloton_resistance = (lowerResistance + upperResistance) / 2;
                r.average_cadence = (lowerCadence + upperCadence) / 2;

                if (bluetoothManager && bluetoothManager->device()) {
                    if (bluetoothManager->device()->deviceType() == BIKE) {
                        r.lower_resistance = ((bike *)bluetoothManager->device())
                                                 ->pelotonToBikeResistance(lowerResistance);
                        r.upper_resistance = ((bike *)bluetoothManager->device())
                                                 ->pelotonToBikeResistance(upperResistance);
                        r.average_resistance = ((bike *)bluetoothManager->device())
                                                   ->pelotonToBikeResistance(r.average_requested_peloton_resistance);
                    } else if (bluetoothManager->device()->deviceType() == ELLIPTICAL) {
                        r.lower_resistance = ((elliptical *)bluetoothManager->device())
                                                 ->pelotonToEllipticalResistance(lowerResistance);
                        r.upper_resistance = ((elliptical *)bluetoothManager->device())
                                                 ->pelotonToEllipticalResistance(upperResistance);
                        r.average_resistance = ((elliptical *)bluetoothManager->device())
                                                   ->pelotonToEllipticalResistance(r.average_requested_peloton_resistance);
                    }
                }

                       // Set values based on difficulty preference
                if (difficulty == QStringLiteral("average")) {
                    r.resistance = r.average_resistance;
                    r.requested_peloton_resistance = r.average_requested_peloton_resistance;
                    r.cadence = r.average_cadence;
                } else if (difficulty == QStringLiteral("upper")) {
                    r.resistance = r.upper_resistance;
                    r.requested_peloton_resistance = r.upper_requested_peloton_resistance;
                    r.cadence = r.upper_cadence;
                } else { // lower
                    r.resistance = r.lower_resistance;
                    r.requested_peloton_resistance = r.lower_requested_peloton_resistance;
                    r.cadence = r.lower_cadence;
                }

                qDebug() << r.duration << "resistance" << r.lower_requested_peloton_resistance << "-" << r.upper_requested_peloton_resistance
                         << "cadence" << r.lower_cadence << "-" << r.upper_cadence << "time range" << start << "-" << end;
            }

            if (isPowerZone || hasResistanceCadence) {
                trainrows.append(r);
            }
        }

               // Check duration consistency
        QTime duration(0,0,0,0);
        foreach(trainrow r, trainrows) {
            duration = duration.addSecs(QTime(0,0,0,0).secsTo(r.duration));
            qDebug() << duration << r.duration;
        }

        if (current_workout_type.contains("bootcamp", Qt::CaseInsensitive)) {
            qDebug() << "Skipping pedaling duration check due to bootcamp workout type:" << current_workout_type;
        } else {
            int diff = current_pedaling_duration - QTime(0,0,0,0).secsTo(duration);
            if (diff > 0 && diff < 10) {
                qDebug() << "WARNING: The difference between expected and actual duration is positive but less than 10 seconds:" << diff << "seconds";
            } else if(diff > 0) {
                qDebug() << "peloton sends less metrics than expected, let's remove this and fallback on HFB" << diff << current_pedaling_duration;
                trainrows.clear();
            }
        }

        // this list doesn't have nothing useful for this session
        if (!atLeastOnePower && trainrows.isEmpty()) {
            trainrows.clear();
        }
    }
    
    if (trainrows.empty() && !target_metrics_data_list.isEmpty() && bluetoothManager->device()->deviceType() == TREADMILL) {
        QJsonObject target_metrics_data = ride["target_metrics_data"].toObject();
        QJsonArray target_metrics = target_metrics_data["target_metrics"].toArray();
        
        if (!target_metrics.isEmpty()) {
            bool treadmill_force_speed = settings.value(QZSettings::treadmill_force_speed,
                                                      QZSettings::default_treadmill_force_speed).toBool();
            int peloton_treadmill_level = settings.value(QZSettings::peloton_treadmill_level,
                                                       QZSettings::default_peloton_treadmill_level).toInt() - 1;
            int peloton_treadmill_walk_level = settings.value(QZSettings::peloton_treadmill_walk_level,
                                                       QZSettings::default_peloton_treadmill_walk_level).toInt() - 1;
            double peloton_treadmill_walking_min_speed = settings.value(QZSettings::peloton_treadmill_walking_min_speed,
                                                       QZSettings::default_peloton_treadmill_walking_min_speed).toDouble();
            double peloton_treadmill_running_min_speed = settings.value(QZSettings::peloton_treadmill_running_min_speed,
                                                       QZSettings::default_peloton_treadmill_running_min_speed).toDouble();

            if (peloton_treadmill_level < 0 || peloton_treadmill_level > 9)
                peloton_treadmill_level = 0;
            if (peloton_treadmill_walk_level < 0 || peloton_treadmill_walk_level > 9)
                peloton_treadmill_walk_level = 0;

            double miles = 1.0;
            if (settings.value(QZSettings::miles_unit, QZSettings::default_miles_unit).toBool()) { // i didn't find the unit in the json
                miles = 1.60934;
            }

            for (const QJsonValue& segment : target_metrics) {
                QJsonObject segmentObj = segment.toObject();
                QJsonArray metrics = segmentObj["metrics"].toArray();
                QJsonObject offsets = segmentObj["offsets"].toObject();
                QString segment_type = segmentObj["segment_type"].toString();
                bool floorSegment = false;

                if(segment_type.startsWith("floor")) { // bootcamp
                    floorSegment = true;
                }
                
                // Skip if no metrics or invalid offsets
                if ((metrics.isEmpty() || offsets.isEmpty()) && !floorSegment)
                    continue;

                double speed_lower = -1;
                double speed_upper = -1;
                double inc_lower = -100;
                double inc_upper = -100;
                int pace_intensity_lower = -1;
                int pace_intensity_upper = -1;

                // Process metrics (speed, incline, pace_intensity)
                for (const QJsonValue& metric : metrics) {
                    QJsonObject metricObj = metric.toObject();
                    QString metricName = metricObj["name"].toString().toLower();

                    if (metricName == "pace_intensity") {
                        pace_intensity_lower = metricObj["lower"].toInt();
                        pace_intensity_upper = metricObj["upper"].toInt();

                        if (isWalkingWorkout()) {
                            speed_lower = walking_pace[pace_intensity_lower].levels[peloton_treadmill_walk_level].slow_pace;
                            speed_upper = walking_pace[pace_intensity_upper].levels[peloton_treadmill_walk_level].fast_pace;

                            // Apply walking min speed if set
                            if (peloton_treadmill_walking_min_speed > 0.0) {
                                if (speed_lower < peloton_treadmill_walking_min_speed)
                                    speed_lower = peloton_treadmill_walking_min_speed;
                                if (speed_upper < peloton_treadmill_walking_min_speed)
                                    speed_upper = peloton_treadmill_walking_min_speed;
                            }
                        } else {
                            speed_lower = treadmill_pace[pace_intensity_lower].levels[peloton_treadmill_level].slow_pace;
                            speed_upper = treadmill_pace[pace_intensity_upper].levels[peloton_treadmill_level].fast_pace;

                            // Apply running min speed if set
                            if (peloton_treadmill_running_min_speed > 0.0) {
                                if (speed_lower < peloton_treadmill_running_min_speed)
                                    speed_lower = peloton_treadmill_running_min_speed;
                                if (speed_upper < peloton_treadmill_running_min_speed)
                                    speed_upper = peloton_treadmill_running_min_speed;
                            }
                        }

                        miles = 1; // the pace intensity are always in km/h
                    }
                    else if (metricName == "speed") {
                        speed_lower = metricObj["lower"].toDouble();
                        speed_upper = metricObj["upper"].toDouble();

                        // Apply min speed based on workout type
                        if (isWalkingWorkout() && peloton_treadmill_walking_min_speed > 0.0) {
                            if (speed_lower < peloton_treadmill_walking_min_speed)
                                speed_lower = peloton_treadmill_walking_min_speed;
                            if (speed_upper < peloton_treadmill_walking_min_speed)
                                speed_upper = peloton_treadmill_walking_min_speed;
                        } else if (!isWalkingWorkout() && peloton_treadmill_running_min_speed > 0.0) {
                            if (speed_lower < peloton_treadmill_running_min_speed)
                                speed_lower = peloton_treadmill_running_min_speed;
                            if (speed_upper < peloton_treadmill_running_min_speed)
                                speed_upper = peloton_treadmill_running_min_speed;
                        }
                    }
                    else if (metricName == "incline") {
                        inc_lower = metricObj["lower"].toDouble();
                        inc_upper = metricObj["upper"].toDouble();
                    }
                }

                // Create training row
                trainrow row;
                if (speed_lower != -1)
                    row.forcespeed = treadmill_force_speed;

                // Set duration
                int start = offsets["start"].toInt();
                int end = offsets["end"].toInt();
                row.duration = QTime(0, 0, 0).addSecs(end - start + 1);

                // Apply difficulty settings
                if (difficulty.toUpper() == "LOWER") {
                    if (speed_lower != -1)
                        row.speed = speed_lower * miles;
                    if (inc_lower != -100)
                        row.inclination = inc_lower;
                    if (pace_intensity_lower != -1)
                        row.pace_intensity = pace_intensity_lower;
                }
                else if (difficulty.toUpper() == "UPPER") {
                    if (speed_lower != -1)
                        row.speed = speed_upper * miles;
                    if (inc_lower != -100)
                        row.inclination = inc_upper;
                    if (pace_intensity_upper != -1)
                        row.pace_intensity = pace_intensity_upper;
                }
                else { // AVERAGE
                    if (speed_lower != -1)
                        row.speed = (speed_lower + speed_upper) / 2.0 * miles;
                    if (inc_lower != -100)
                        row.inclination = (inc_lower + inc_upper) / 2.0;
                    if (pace_intensity_lower != -1)
                        row.pace_intensity = (pace_intensity_lower + pace_intensity_upper) / 2;
                }

                // Store range values
                if (speed_lower != -1) {
                    row.lower_speed = speed_lower * miles;
                    row.average_speed = (speed_lower + speed_upper) / 2.0 * miles;
                    row.upper_speed = speed_upper * miles;
                }

                if (inc_lower != -100) {
                    // Apply inclination adjustments
                    double offset = settings.value(QZSettings::zwift_inclination_offset,
                                                QZSettings::default_zwift_inclination_offset).toDouble();
                    double gain = settings.value(QZSettings::zwift_inclination_gain,
                                              QZSettings::default_zwift_inclination_gain).toDouble();

                    row.lower_inclination = inc_lower * gain + offset;
                    row.average_inclination = (inc_lower + inc_upper) / 2.0 * gain + offset;
                    row.upper_inclination = inc_upper * gain + offset;
                    row.inclination = row.inclination * gain + offset;
                }

                qDebug() << row.duration << row.speed << row.inclination;
                trainrows.append(row);
            }
            
            QTime duration(0,0,0,0);
            foreach(trainrow r, trainrows) {
                duration = duration.addSecs(QTime(0,0,0,0).secsTo(r.duration));
                qDebug() << duration << r.duration;
            }
            if (current_workout_type.contains("bootcamp", Qt::CaseInsensitive)) {
                qDebug() << "Skipping pedaling duration check due to bootcamp workout type:" << current_workout_type;
            } else {
                int diff = current_pedaling_duration - QTime(0,0,0,0).secsTo(duration);
                if (diff > 0 && diff < 10) {
                    qDebug() << "WARNING: The difference between expected and actual duration is positive but less than 10 seconds:" << diff << "seconds";
                } else if(diff > 0) {
                    qDebug() << "peloton sends less metrics than expected, let's remove this and fallback on HFB" << diff << current_pedaling_duration;
                    trainrows.clear();
                }
            }
        }
    }


    if (log_request) {
        qDebug() << "peloton::ride_onfinish" << trainrows.length() << ride;
    } else {
        qDebug() << "peloton::ride_onfinish" << trainrows.length();
    }

    if (!trainrows.isEmpty()) {
        emit workoutStarted(current_workout_name, current_instructor_name);
        timer->start(30s); // check for a status changed
    } else {
        // fallback
        getPerformance(current_workout_id);
    }
}

void peloton::performance_onfinish(QNetworkReply *reply) {
    disconnect(mgr, &QNetworkAccessManager::finished, this, &peloton::performance_onfinish);

    QSettings settings;
    QString difficulty =
        settings.value(QZSettings::peloton_difficulty, QZSettings::default_peloton_difficulty).toString();

    QByteArray payload = reply->readAll(); // JSON
    QJsonParseError parseError;
    performance = QJsonDocument::fromJson(payload, &parseError);
    current_api = peloton_api;

    QJsonObject json = performance.object();
    QJsonObject target_performance_metrics = json[QStringLiteral("target_performance_metrics")].toObject();
    QJsonObject target_metrics_performance_data = json[QStringLiteral("target_metrics_performance_data")].toObject();
    QJsonArray segment_list = json[QStringLiteral("segment_list")].toArray();
    trainrows.clear();

    if(!target_metrics_performance_data.isEmpty() && bluetoothManager->device() &&
        bluetoothManager->device()->deviceType() == BIKE) {
        QJsonArray targetMetrics = target_metrics_performance_data[QStringLiteral("target_metrics")].toArray();

        if (targetMetrics.count() > 0)
            trainrows.reserve(targetMetrics.count());

        QSettings settings;
        QString difficulty =
            settings.value(QZSettings::peloton_difficulty, QZSettings::default_peloton_difficulty).toString();
        bool powerZoneFound = false;
        
        for (int i = 0; i < targetMetrics.count(); i++) {
            QJsonObject targetMetric = targetMetrics.at(i).toObject();
            QJsonObject offsets = targetMetric[QStringLiteral("offsets")].toObject();
            QJsonArray metrics = targetMetric[QStringLiteral("metrics")].toArray();
            QString segment_type = targetMetric[QStringLiteral("segment_type")].toString();

            // Handle floor segments (bootcamp workouts)
            if (segment_type.contains("floor") || segment_type.contains("free_mode")) {
                trainrow r;
                int offset_start = offsets[QStringLiteral("start")].toInt();
                int offset_end = offsets[QStringLiteral("end")].toInt();
                int duration = offset_end - offset_start;
                if (i != 0) {
                    duration++;
                }
                r.duration = QTime(0, 0, 0).addSecs(duration);
                r.power = -1; // No power target for floor segments
                trainrows.append(r);
                qDebug() << i << r.duration << "floor segment - no cycling metrics";
                continue;
            }

                   // Find resistance and cadence metrics
            int lowerResistance = 0, upperResistance = 0, lowerCadence = 0, upperCadence = 0;
            for (QJsonValue metricValue : metrics) {
                QJsonObject metric = metricValue.toObject();
                QString name = metric[QStringLiteral("name")].toString();

                if (name == QStringLiteral("resistance")) {
                        lowerResistance = metric[QStringLiteral("lower")].toInt();
                        upperResistance = metric[QStringLiteral("upper")].toInt();
                } else if (name == QStringLiteral("cadence")) {
                        lowerCadence = metric[QStringLiteral("lower")].toInt();
                        upperCadence = metric[QStringLiteral("upper")].toInt();
                } else if (name == QStringLiteral("power_zone")) {
                    powerZoneFound = true;
                    break;
                }
            }

            if(powerZoneFound == true)
                break;
            
            trainrow r;
            int duration = offsets[QStringLiteral("end")].toInt() - offsets[QStringLiteral("start")].toInt();
            if (i != 0) {
                // offsets have a 1s gap
                duration++;
            }

            r.lower_requested_peloton_resistance = lowerResistance;
            r.upper_requested_peloton_resistance = upperResistance;
            r.lower_cadence = lowerCadence;
            r.upper_cadence = upperCadence;

            r.average_requested_peloton_resistance =
                (r.lower_requested_peloton_resistance + r.upper_requested_peloton_resistance) / 2;
            r.average_cadence = (r.lower_cadence + r.upper_cadence) / 2;

            if (bluetoothManager && bluetoothManager->device()) {
                if (bluetoothManager->device()->deviceType() == BIKE) {
                        r.lower_resistance = ((bike *)bluetoothManager->device())
                                                 ->pelotonToBikeResistance(lowerResistance);
                        r.upper_resistance = ((bike *)bluetoothManager->device())
                                                 ->pelotonToBikeResistance(upperResistance);
                        r.average_resistance = ((bike *)bluetoothManager->device())
                                                   ->pelotonToBikeResistance(r.average_requested_peloton_resistance);
                } else if (bluetoothManager->device()->deviceType() == ELLIPTICAL) {
                        r.lower_resistance =
                            ((elliptical *)bluetoothManager->device())
                                ->pelotonToEllipticalResistance(lowerResistance);
                        r.upper_resistance =
                            ((elliptical *)bluetoothManager->device())
                                ->pelotonToEllipticalResistance(upperResistance);
                        r.average_resistance = ((elliptical *)bluetoothManager->device())
                                                   ->pelotonToEllipticalResistance(r.average_requested_peloton_resistance);
                }
            }

                   // Set for compatibility
            if (difficulty == QStringLiteral("average")) {
                r.resistance = r.average_resistance;
                r.requested_peloton_resistance = r.average_requested_peloton_resistance;
                r.cadence = r.average_cadence;
            } else if (difficulty == QStringLiteral("upper")) {
                r.resistance = r.upper_resistance;
                r.requested_peloton_resistance = r.upper_requested_peloton_resistance;
                r.cadence = r.upper_cadence;
            } else { // lower
                r.resistance = r.lower_resistance;
                r.requested_peloton_resistance = r.lower_requested_peloton_resistance;
                r.cadence = r.lower_cadence;
            }

                   // Compact rows in the training program
            if (i == 0 ||
                (r.lower_requested_peloton_resistance != trainrows.last().lower_requested_peloton_resistance ||
                 r.upper_requested_peloton_resistance != trainrows.last().upper_requested_peloton_resistance ||
                 r.lower_cadence != trainrows.last().lower_cadence ||
                 r.upper_cadence != trainrows.last().upper_cadence)) {
                r.duration = QTime(0, 0, 0).addSecs(duration);
                trainrows.append(r);
            } else {
                trainrows.last().duration = trainrows.last().duration.addSecs(duration);
            }
        }
        
        foreach(trainrow r, trainrows) {
            qDebug() << r.duration << r.average_cadence << r.average_resistance;
        }

        QJsonArray targetMetricsList = target_metrics_performance_data[QStringLiteral("target_metrics")].toArray();
        
        bool atLeastOnePower = false;
        if (trainrows.empty() && !targetMetricsList.isEmpty() &&
            bluetoothManager->device()->deviceType() != ROWING &&
            bluetoothManager->device()->deviceType() != TREADMILL) {

            int lastEnd = 60;
            
            // Convert QJsonArray in QList for sorting
            QList<QJsonValue> sortedMetrics;
            for (const QJsonValue &metric : targetMetricsList) {
                sortedMetrics.append(metric);
            }

            // sort the list for "start"
            std::sort(sortedMetrics.begin(), sortedMetrics.end(), [](const QJsonValue &a, const QJsonValue &b) {
                int startA = a.toObject()[QStringLiteral("offsets")].toObject()[QStringLiteral("start")].toInt();
                int startB = b.toObject()[QStringLiteral("offsets")].toObject()[QStringLiteral("start")].toInt();
                return startA < startB;
            });

            for (QJsonValue metric : sortedMetrics) {
                QJsonObject metricObj = metric.toObject();
                QJsonObject offsets = metricObj[QStringLiteral("offsets")].toObject();
                QString segment_type = metricObj[QStringLiteral("segment_type")].toString();
                int start = offsets[QStringLiteral("start")].toInt();
                int end = offsets[QStringLiteral("end")].toInt();
                int len = end - start + 1;

                // Check if there's a gap from previous segment
                if (!trainrows.isEmpty()) {
                   int prevEnd = start - 1; // Expected previous end
                   if (lastEnd < prevEnd) {
                       // Add gap row
                       trainrow gapRow;
                       gapRow.duration = QTime(0, (prevEnd - lastEnd + 1) / 60, (prevEnd - lastEnd + 1) % 60, 0);
                       gapRow.power = -1;
                       qDebug() << "adding a gap row of " << gapRow.duration << " seconds because start was " << start << " and end " << lastEnd;
                       trainrows.append(gapRow);
                   }
                }

                lastEnd = end;

                // Handle floor segments (bootcamp workouts)
                if (segment_type.contains("floor") || segment_type.contains("free_mode")) {
                    trainrow r;
                    r.duration = QTime(0, len / 60, len % 60, 0);
                    r.power = -1; // No power target for floor segments
                    trainrows.append(r);
                    qDebug() << r.duration << "floor segment - no cycling metrics" << "time range" << start << "-" << end;
                    continue;
                }

                QJsonArray metricsArray = metricObj[QStringLiteral("metrics")].toArray();
                if (!metricsArray.isEmpty()) {
                        QJsonObject powerMetric = metricsArray[0].toObject();
                        int zone = powerMetric[QStringLiteral("lower")].toInt();

                        trainrow r;
                        r.duration = QTime(0, len / 60, len % 60, 0);

                        switch(zone) {
                        case 1: // Zone 1 / Recovery
                            r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 0.50;
                        break;
                        case 2: // Zone 2
                            r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 0.66;
                        break;
                        case 3: // Zone 3
                            r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 0.83;
                        break;
                        case 4: // Zone 4 / Sweet Spot
                            r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 0.98;
                        break;
                        case 5: // Zone 5
                            r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 1.13;
                        break;
                        case 6: // Zone 6
                            r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 1.35;
                        break;
                        case 7: // Zone 7
                            r.power = settings.value(QZSettings::ftp, QZSettings::default_ftp).toDouble() * 1.5;
                        break;
                        default:
                            r.power = -1;
                        break;
                        }

                        if (r.power != -1) {
                            atLeastOnePower = true;
                        }
                        trainrows.append(r);
                        qDebug() << r.duration << "power" << r.power << "zone" << zone;
                }
            }

            // If this list doesn't have anything useful for this session
            if (!atLeastOnePower) {
                trainrows.clear();
            }
        }
    } else if (!target_metrics_performance_data.isEmpty() && bluetoothManager->device() &&
        bluetoothManager->device()->deviceType() == TREADMILL) {
        double miles = 1;
        bool treadmill_force_speed =
            settings.value(QZSettings::treadmill_force_speed, QZSettings::default_treadmill_force_speed).toBool();
        int peloton_treadmill_level =
            settings.value(QZSettings::peloton_treadmill_level, QZSettings::default_peloton_treadmill_level).toInt() -
            1;
        int peloton_treadmill_walk_level =
            settings.value(QZSettings::peloton_treadmill_walk_level, QZSettings::default_peloton_treadmill_walk_level).toInt() -
            1;
        double peloton_treadmill_walking_min_speed = settings.value(QZSettings::peloton_treadmill_walking_min_speed,
                                                   QZSettings::default_peloton_treadmill_walking_min_speed).toDouble();
        double peloton_treadmill_running_min_speed = settings.value(QZSettings::peloton_treadmill_running_min_speed,
                                                   QZSettings::default_peloton_treadmill_running_min_speed).toDouble();

        if(peloton_treadmill_level < 0 || peloton_treadmill_level > 9)
            peloton_treadmill_level = 0;
        if(peloton_treadmill_walk_level < 0 || peloton_treadmill_walk_level > 9)
            peloton_treadmill_walk_level = 0;
        QJsonArray target_metrics = target_metrics_performance_data[QStringLiteral("target_metrics")].toArray();
        QJsonObject splits_data = json[QStringLiteral("splits_data")].toObject();
        if (!splits_data[QStringLiteral("distance_marker_display_unit")].toString().toUpper().compare("MI"))
            miles = 1.60934;
        trainrows.reserve(target_metrics.count() + 2);
        for (int i = 0; i < target_metrics.count(); i++) {
            QJsonObject metrics = target_metrics.at(i).toObject();
            QJsonArray metrics_ar = metrics[QStringLiteral("metrics")].toArray();
            QJsonObject offset = metrics[QStringLiteral("offsets")].toObject();
            QString segment_type = metrics[QStringLiteral("segment_type")].toString();
            qDebug() << metrics << metrics_ar << offset;
            if (metrics_ar.count() > 0 && !offset.isEmpty()) {
                double speed_lower = -1;
                double speed_upper = -1;
                double speed_average = -1;
                double inc_lower = -100;
                double inc_upper = -100;
                double inc_average = -100;
                int paceintensity_lower = -1;
                int paceintensity_upper = -1;
                int paceintensity_avg = -1;

                for(int metrics=0; metrics<metrics_ar.count(); metrics++) {
                    QJsonObject oo = metrics_ar.at(metrics).toObject();
                    if(oo[QStringLiteral("name")].toString().toLower() == "speed") {
                        speed_lower = oo[QStringLiteral("lower")].toDouble();
                        speed_upper = oo[QStringLiteral("upper")].toDouble();

                        // Apply min speed based on workout type
                        if (isWalkingWorkout() && peloton_treadmill_walking_min_speed > 0.0) {
                            if (speed_lower < peloton_treadmill_walking_min_speed)
                                speed_lower = peloton_treadmill_walking_min_speed;
                            if (speed_upper < peloton_treadmill_walking_min_speed)
                                speed_upper = peloton_treadmill_walking_min_speed;
                        } else if (!isWalkingWorkout() && peloton_treadmill_running_min_speed > 0.0) {
                            if (speed_lower < peloton_treadmill_running_min_speed)
                                speed_lower = peloton_treadmill_running_min_speed;
                            if (speed_upper < peloton_treadmill_running_min_speed)
                                speed_upper = peloton_treadmill_running_min_speed;
                        }

                        speed_average = (((speed_upper - speed_lower) / 2.0) + speed_lower) * miles;
                    } else if(oo[QStringLiteral("name")].toString().toLower() == "incline") {
                        inc_lower = oo[QStringLiteral("lower")].toDouble();
                        inc_upper = oo[QStringLiteral("upper")].toDouble();
                        inc_average = ((inc_upper - inc_lower) / 2.0) + inc_lower;
                    } else if(oo[QStringLiteral("name")].toString().toLower() == "pace_intensity") {
                        paceintensity_lower = oo[QStringLiteral("lower")].toInt();
                        paceintensity_upper = oo[QStringLiteral("upper")].toInt();
                        paceintensity_avg = ((paceintensity_upper - paceintensity_lower) / 2.0) + paceintensity_lower;
                        if(paceintensity_lower < 7) {
                            if (isWalkingWorkout()) {
                                speed_lower = walking_pace[paceintensity_lower].levels[peloton_treadmill_walk_level].slow_pace;
                                speed_upper = walking_pace[paceintensity_upper].levels[peloton_treadmill_walk_level].fast_pace;

                                // Apply walking min speed if set
                                if (peloton_treadmill_walking_min_speed > 0.0) {
                                    if (speed_lower < peloton_treadmill_walking_min_speed)
                                        speed_lower = peloton_treadmill_walking_min_speed;
                                    if (speed_upper < peloton_treadmill_walking_min_speed)
                                        speed_upper = peloton_treadmill_walking_min_speed;
                                }
                            } else {
                                speed_lower = treadmill_pace[paceintensity_lower].levels[peloton_treadmill_level].slow_pace;
                                speed_upper = treadmill_pace[paceintensity_upper].levels[peloton_treadmill_level].fast_pace;

                                // Apply running min speed if set
                                if (peloton_treadmill_running_min_speed > 0.0) {
                                    if (speed_lower < peloton_treadmill_running_min_speed)
                                        speed_lower = peloton_treadmill_running_min_speed;
                                    if (speed_upper < peloton_treadmill_running_min_speed)
                                        speed_upper = peloton_treadmill_running_min_speed;
                                }
                            }
                            speed_average = (((speed_upper - speed_lower) / 2.0) + speed_lower) * miles;
                            miles = 1; // the pace intensity are always in km/h
                        }
                    }
                }
                int offset_start = offset[QStringLiteral("start")].toInt();
                int offset_end = offset[QStringLiteral("end")].toInt();
                // keeping the same bike behaviour
                /*if(i == 0 && offset_start > 0) {
                    trainrow r;
                    r.forcespeed = false;
                    r.duration = QTime(0, 0, 0, 0);
                    r.duration = r.duration.addSecs(offset_start);
                    trainrows.append(r);
                    qDebug() << i << r.duration << r.speed << r.inclination;
                }*/
                trainrow r;
                if(speed_lower != -1)
                    r.forcespeed = treadmill_force_speed;
                r.duration = QTime(0, 0, 0, 0);
                r.duration = r.duration.addSecs((offset_end - offset_start) + 1);

                if (!difficulty.toUpper().compare(QStringLiteral("LOWER"))) {
                    if(speed_lower != -1)
                        r.speed = speed_lower * miles;
                    if(inc_lower != -100)
                        r.inclination = inc_lower;
                    if(paceintensity_avg != -1) {
                        r.pace_intensity = paceintensity_lower;
                    }
                } else if (!difficulty.toUpper().compare(QStringLiteral("UPPER"))) {
                    if(speed_lower != -1)
                        r.speed = speed_upper * miles;
                    if(inc_lower != -100)
                        r.inclination = inc_upper;
                    if(paceintensity_avg != -1) {
                        r.pace_intensity = paceintensity_upper;
                    }
                } else {
                    if(speed_lower != -1)
                        r.speed = (((speed_upper - speed_lower) / 2.0) + speed_lower) * miles;
                    if(inc_lower != -100)
                        r.inclination = ((inc_upper - inc_lower) / 2.0) + inc_lower;
                    if(paceintensity_avg != -1) {
                        r.pace_intensity = paceintensity_avg;
                    }
                }

                double offset =
                    settings.value(QZSettings::zwift_inclination_offset, QZSettings::default_zwift_inclination_offset)
                        .toDouble();
                double gain =
                    settings.value(QZSettings::zwift_inclination_gain, QZSettings::default_zwift_inclination_gain)
                        .toDouble();

                if(inc_lower != -100) {
                    r.lower_inclination = inc_lower;
                    r.average_inclination = inc_average;
                    r.upper_inclination = inc_upper;
                    r.inclination *= gain;
                    r.inclination += offset;
                    r.lower_inclination *= gain;
                    r.lower_inclination += offset;
                    r.average_inclination *= gain;
                    r.average_inclination += offset;
                    r.upper_inclination *= gain;
                    r.upper_inclination += offset;
                }

                if(speed_lower != -1) {
                    r.lower_speed = speed_lower * miles;
                    r.average_speed = speed_average * miles;
                    r.upper_speed = speed_upper * miles;
                }
                trainrows.append(r);
                qDebug() << i << r.duration << r.speed << r.inclination;
            } else if (segment_type.contains("floor") || segment_type.contains("free_mode")) {
                int offset_start = offset[QStringLiteral("start")].toInt();
                int offset_end = offset[QStringLiteral("end")].toInt();
                trainrow r;
                r.duration = QTime(0, 0, 0, 0);
                r.duration = r.duration.addSecs((offset_end - offset_start) + 1);
                trainrows.append(r);
                qDebug() << i << r.duration << r.speed << r.inclination;
            }
        }
    } else if (!target_metrics_performance_data.isEmpty() && bluetoothManager->device() &&
               bluetoothManager->device()->deviceType() == ROWING) {
        QJsonArray target_metrics = target_metrics_performance_data[QStringLiteral("target_metrics")].toArray();
        trainrows.reserve(target_metrics.count() + 2);
        for (int i = 0; i < target_metrics.count(); i++) {
            QJsonObject metrics = target_metrics.at(i).toObject();
            QJsonArray metrics_ar = metrics[QStringLiteral("metrics")].toArray();
            QJsonObject offset = metrics[QStringLiteral("offsets")].toObject();
            QString segment_type = metrics[QStringLiteral("segment_type")].toString();
            if (metrics_ar.count() > 1 && !offset.isEmpty()) {
                QJsonObject strokes_rate = metrics_ar.at(0).toObject();
                QJsonObject pace_intensity = metrics_ar.at(1).toObject();
                int peloton_rower_level = qBound(1, settings.value(QZSettings::peloton_rower_level, QZSettings::default_peloton_rower_level).toInt(), 10) - 1;
                double strokes_rate_lower = strokes_rate[QStringLiteral("lower")].toDouble();
                double strokes_rate_upper = strokes_rate[QStringLiteral("upper")].toDouble();
                int pace_intensity_lower = pace_intensity[QStringLiteral("lower")].toInt() + rower_pace_offset;
                int pace_intensity_upper = pace_intensity[QStringLiteral("upper")].toInt() + rower_pace_offset;
                int offset_start = offset[QStringLiteral("start")].toInt();
                int offset_end = offset[QStringLiteral("end")].toInt();
                double strokes_rate_average = ((strokes_rate_upper - strokes_rate_lower) / 2.0) + strokes_rate_lower;
                trainrow r;
                r.duration = QTime(0, 0, 0, 0);
                r.duration = r.duration.addSecs((offset_end - offset_start) + 1);
                if (!difficulty.toUpper().compare(QStringLiteral("LOWER"))) {
                    r.cadence = strokes_rate_lower;
                } else if (!difficulty.toUpper().compare(QStringLiteral("UPPER"))) {
                    r.cadence = strokes_rate_upper;
                } else {
                    r.cadence = ((strokes_rate_upper - strokes_rate_lower) / 2.0) + strokes_rate_lower;
                }

                if (pace_intensity_lower >= 0 && pace_intensity_lower < 5) {
                    r.peloton_rower_intensity = pace_intensity_lower;
                    r.peloton_rower_difficulty = !difficulty.toUpper().compare(QStringLiteral("LOWER")) ? -1 :
                                                !difficulty.toUpper().compare(QStringLiteral("UPPER")) ? 1 : 0;
                    applyRowingPace(r,
                        rowerpaceToSpeed(rower_pace[pace_intensity_lower].levels[peloton_rower_level].slow_pace),
                        rowerpaceToSpeed(rower_pace[pace_intensity_lower].levels[peloton_rower_level].fast_pace));

                    if (!difficulty.toUpper().compare(QStringLiteral("LOWER"))) {
                        r.pace_intensity = pace_intensity_lower;
                        r.speed = r.lower_speed;
                    } else if (!difficulty.toUpper().compare(QStringLiteral("UPPER"))) {
                        r.pace_intensity = pace_intensity_upper;
                        r.speed = r.upper_speed;
                    } else {
                        r.pace_intensity = (pace_intensity_upper + pace_intensity_lower) / 2;
                        r.speed = r.average_speed;
                    }
                    r.forcespeed = 1;
                }                

                r.lower_cadence = strokes_rate_lower;
                r.average_cadence = strokes_rate_average;
                r.upper_cadence = strokes_rate_upper;

                trainrows.append(r);
                qDebug() << i << r.duration << r.cadence << r.speed << r.upper_speed << r.lower_speed;
            } else if (segment_type.contains("floor") || segment_type.contains("free_mode")) {
                int offset_start = offset[QStringLiteral("start")].toInt();
                int offset_end = offset[QStringLiteral("end")].toInt();
                trainrow r;
                r.duration = QTime(0, 0, 0, 0);
                r.duration = r.duration.addSecs((offset_end - offset_start) + 1);
                trainrows.append(r);
                qDebug() << i << r.duration << r.cadence;
            }
        }
    }
    // Target METS it's quite useless so I removed, no one use this
    /* else if (!segment_list.isEmpty() && bluetoothManager->device()->deviceType() != BIKE) {
        trainrows.reserve(segment_list.count() + 1);
        foreach (QJsonValue o, segment_list) {
            int len = o["length"].toInt();
            int mets = o["intensity_in_mets"].toInt();
            if (len > 0) {
                trainrow r;
                r.duration = QTime(0, len / 60, len % 60, 0);
                r.mets = mets;
                trainrows.append(r);
            }
        }
    }*/

    if (log_request) {
        qDebug() << QStringLiteral("peloton::performance_onfinish") << trainrows.length() << performance;
    } else {
        qDebug() << QStringLiteral("peloton::performance_onfinish") << trainrows.length();
    }

    if (!trainrows.isEmpty()) {

        emit workoutStarted(current_workout_name, current_instructor_name);
    } else {

        if (!PZP->searchWorkout(current_ride_id)) {
            current_api = homefitnessbuddy_api;
            HFB->searchWorkout(current_original_air_time.date(), current_instructor_name, current_pedaling_duration,
                               current_ride_id);
        } else {
            current_api = powerzonepack_api;
        }
    }

    timer->start(30s); // check for a status changed
}

int peloton::rowingLevelStep(int level, int delta) {
    return qBound(1, qBound(1, level, 10) + delta, 10);
}

void peloton::applyRowingPace(trainrow &row, double slowSpeed, double fastSpeed) {
    row.lower_speed = slowSpeed;
    row.upper_speed = fastSpeed;
    row.average_speed = (slowSpeed + fastSpeed) / 2.0;
    row.speed = row.peloton_rower_difficulty < 0 ? slowSpeed :
                row.peloton_rower_difficulty > 0 ? fastSpeed : row.average_speed;
}

bool peloton::updateRowingLevel(QList<trainrow> &rows, int level) {
    const int index = qBound(1, level, 10) - 1;
    bool changed = false;
    for (trainrow &row : rows) {
        const int intensity = row.peloton_rower_intensity;
        if (intensity < 0 || intensity >= 5)
            continue;
        const auto &pace = rower_pace[intensity].levels[index];
        applyRowingPace(row, rowerpaceToSpeed(pace.slow_pace), rowerpaceToSpeed(pace.fast_pace));
        changed = true;
    }
    return changed;
}

double peloton::rowerpaceToSpeed(double pace) {
    float whole, fractional;

    fractional = std::modf(pace, &whole);
    double seconds = whole * 60.0;
    seconds += (fractional * 100.0);
    seconds *= 2.0;

    return 3600.0 / seconds;
}

void peloton::getInstructor(const QString &instructor_id) {
    QSettings settings;
    QString userId = settings.value(QZSettings::peloton_current_user_id).toString();
    connect(mgr, &QNetworkAccessManager::finished, this, &peloton::instructor_onfinish);

    QUrl url(QStringLiteral("https://api-3p.onepeloton.com/api/v1/instructor/") + instructor_id);
    qDebug() << "peloton::getInstructor" << url;
    QNetworkRequest request(url);

    RAWHEADER

    mgr->get(request);
}

void peloton::getRide(const QString &ride_id) {
    QSettings settings;
    QString userId = settings.value(QZSettings::peloton_current_user_id).toString();
    connect(mgr, &QNetworkAccessManager::finished, this, &peloton::ride_onfinish);

    QUrl url(QStringLiteral("https://api-3p.onepeloton.com/api/v1/ride/") + ride_id +
             QStringLiteral("/details?stream_source=multichannel"));
    qDebug() << "peloton::getRide" << url;
    QNetworkRequest request(url);

    RAWHEADER

    mgr->get(request);
}

void peloton::getPerformance(const QString &workout) {
    QSettings settings;
    QString userId = settings.value(QZSettings::peloton_current_user_id).toString();
    connect(mgr, &QNetworkAccessManager::finished, this, &peloton::performance_onfinish);

    QUrl url(QStringLiteral("https://api-3p.onepeloton.com/api/v1/workout/") + workout +
             QStringLiteral("/performance_graph?every_n=") + QString::number(peloton_workout_second_resolution));
    qDebug() << "peloton::getPerformance" << url;
    QNetworkRequest request(url);

    RAWHEADER

    mgr->get(request);
}

void peloton::getWorkout(const QString &workout) {
    QSettings settings;
    QString userId = settings.value(QZSettings::peloton_current_user_id).toString();
    connect(mgr, &QNetworkAccessManager::finished, this, &peloton::workout_onfinish);

    QUrl url(QStringLiteral("https://api-3p.onepeloton.com/api/v1/workout/") + workout);
    qDebug() << "peloton::getWorkout" << url;
    QNetworkRequest request(url);

    RAWHEADER

    mgr->get(request);
}

void peloton::getSummary(const QString &workout) {
    QSettings settings;
    QString userId = settings.value(QZSettings::peloton_current_user_id).toString();
    connect(mgr, &QNetworkAccessManager::finished, this, &peloton::summary_onfinish);

    QUrl url(QStringLiteral("https://api-3p.onepeloton.com/api/v1/workout/") + workout + QStringLiteral("/summary"));
    qDebug() << "peloton::getSummary" << url;
    QNetworkRequest request(url);

    RAWHEADER

    mgr->get(request);
}

void peloton::getWorkoutList(int num) {
    Q_UNUSED(num)
    QSettings settings;
    QString userId = settings.value(QZSettings::peloton_current_user_id).toString();
    //    if (num == 0) { //NOTE: clang-analyzer-deadcode.DeadStores
    //        num = this->total_workout;
    //    }

    int limit = 1; // for now we don't need more than 1 workout
    // int pages = num / limit; //NOTE: clang-analyzer-deadcode.DeadStores
    // int rem = num % limit; //NOTE: clang-analyzer-deadcode.DeadStores

    connect(mgr, &QNetworkAccessManager::finished, this, &peloton::workoutlist_onfinish);

    int current_page = 0;

    QUrl url(QStringLiteral("https://api-3p.onepeloton.com/api/v1/user") +
             QStringLiteral("/workouts?sort_by=-created&page=") + QString::number(current_page) +
             QStringLiteral("&limit=") + QString::number(limit));
    qDebug() << "peloton::getWorkoutList" << url;
    QNetworkRequest request(url);

    RAWHEADER

    mgr->get(request);
}

void peloton::setTestMode(bool test) { testMode = test; }

void peloton::onPelotonGranted() {

    pelotonAuthWebVisible = false;
    emit pelotonWebVisibleChanged(pelotonAuthWebVisible);
    QSettings settings;
    QString userId = settings.value(QZSettings::peloton_current_user_id).toString();
    tempAccessToken = pelotonOAuth->token();
    tempRefreshToken = pelotonOAuth->refreshToken();
    tempExpiresAt = QDateTime::currentDateTime();

    qDebug() << QStringLiteral("peloton authenticathed");
    
    peloton_connect();
    
    if(homeform::singleton())
        homeform::singleton()->setPelotonPopupVisible(true);
    startLogin();
}

// With the tokens the user has just got: a refresh on its way does not go on with the login any more
void peloton::startLogin() {
    loginRefresh = nullptr;
    peloton_credentials_wrong = false;
    startEngine();
}

void peloton::onUserProfileChanged() {
    qDebug() << "User profile changed, logging in again";
    cancelRequests();
    // of the user before
    tempAccessToken.clear();
    tempRefreshToken.clear();
    refreshTried = false;
    peloton_credentials_wrong = false;
    // the access token saved with the profile may have expired
    peloton_refreshtoken();
}

void peloton::onPelotonAuthorizeWithBrowser(const QUrl &url) {

    // ui->textBrowser->append(tr("Open with browser:") + url.toString());
    QSettings settings;
    bool strava_auth_external_webbrowser =
        settings.value(QZSettings::strava_auth_external_webbrowser, QZSettings::default_strava_auth_external_webbrowser)
            .toBool();
#if defined(Q_OS_WIN) || (defined(Q_OS_MAC) && !defined(Q_OS_IOS))
    strava_auth_external_webbrowser = true;
#endif
    pelotonAuthUrl = url.toString();
    emit pelotonAuthUrlChanged(pelotonAuthUrl);

    if (strava_auth_external_webbrowser) {
#if !defined(Q_OS_ANDROID)
        if (!ensureDesktopRelayServer()) {
            if (homeform::singleton()) {
                homeform::singleton()->setToastRequested(QObject::tr("Peloton desktop relay failed!"));
            }
            return;
        }
#endif
        QDesktopServices::openUrl(url);
    } else {
        pelotonAuthWebVisible = true;
        emit pelotonWebVisibleChanged(pelotonAuthWebVisible);
    }
}

void peloton::replyDataReceived(const QByteArray &v) {

    // The OAuth body contains access and refresh tokens; avoid logging it.
    qDebug() << QStringLiteral("Peloton reply received:") << v.size() << QStringLiteral("bytes");

    QByteArray data;
    QSettings settings;
    QString userId = settings.value(QZSettings::peloton_current_user_id).toString();
    QString s(v);
    QJsonDocument jsonResponse = QJsonDocument::fromJson(s.toUtf8());

    tempAccessToken = jsonResponse[QStringLiteral("access_token")].toString();
    tempRefreshToken = jsonResponse[QStringLiteral("refresh_token")].toString();

    qDebug() << "Peloton tokens received successfully, expires at:" << jsonResponse[QStringLiteral("expires_at")];

    QString urlstr = QStringLiteral("https://www.peloton.com/oauth/token?");
    QUrlQuery params;
    params.addQueryItem(QStringLiteral("client_id"), QStringLiteral(PELOTON_CLIENT_ID_S));
#ifdef PELOTON_SECRET_KEY
#define _STR(x) #x
#define STRINGIFY(x) _STR(x)
    params.addQueryItem("client_secret", STRINGIFY(PELOTON_SECRET_KEY));
#endif

    params.addQueryItem(QStringLiteral("code"), peloton_code);
    data.append(params.query(QUrl::FullyEncoded).toUtf8());

    // trade-in the temporary access code retrieved by the Call-Back URL for the finale token
    QUrl url = QUrl(urlstr);

    QNetworkRequest request = QNetworkRequest(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));

    // now get the final token - but ignore errors
    if (manager) {

        delete manager;
        manager = 0;
    }
    manager = new QNetworkAccessManager(this);
    // connect(manager, SIGNAL(sslErrors(QNetworkReply*, const QList<QSslError> & )), this,
    // SLOT(onSslErrors(QNetworkReply*, const QList<QSslError> & ))); connect(manager,
    // SIGNAL(finished(QNetworkReply*)), this, SLOT(networkRequestFinished(QNetworkReply*)));
    manager->post(request, data);
}

void peloton::onSslErrors(QNetworkReply *reply, const QList<QSslError> &error) {

    reply->ignoreSslErrors();
    qDebug() << QStringLiteral("peloton::onSslErrors") << error;
}

void peloton::networkRequestFinished(QNetworkReply *reply) {

    QSettings settings;
    QString userId = settings.value(QZSettings::peloton_current_user_id).toString();

    // we can handle SSL handshake errors, if we got here then some kind of protocol was agreed
    if (reply->error() == QNetworkReply::NoError || reply->error() == QNetworkReply::SslHandshakeFailedError) {

        QByteArray payload = reply->readAll(); // JSON
        QString refresh_token;
        QString access_token;

        // parse the response and extract the tokens, pretty much the same for all services
        // although polar choose to also pass a user id, which is needed for future calls
        QJsonParseError parseError;
        QJsonDocument document = QJsonDocument::fromJson(payload, &parseError);
        if (parseError.error == QJsonParseError::NoError) {
            refresh_token = document[QStringLiteral("refresh_token")].toString();
            access_token = document[QStringLiteral("access_token")].toString();
        }

        tempAccessToken = access_token;
        tempRefreshToken = refresh_token;
        tempExpiresAt = QDateTime::currentDateTime();

        qDebug() << "Peloton tokens refreshed successfully";

    } else {

        // general error getting response
        QString error =
            QString(tr("Error retrieving access token, %1 (%2)")).arg(reply->errorString()).arg(reply->error());
        qDebug() << error << reply->url() << reply->readAll();
    }
}

void peloton::callbackReceived(const QVariantMap &values) {
    QVariantMap sanitizedValues = values;
    if (sanitizedValues.contains(QZSettings::peloton_code)) {
        sanitizedValues.insert(QZSettings::peloton_code, QStringLiteral("XXXX"));
    }
    if (sanitizedValues.contains(QStringLiteral("state"))) {
        sanitizedValues.insert(QStringLiteral("state"), QStringLiteral("XXXX"));
    }
    qDebug() << QStringLiteral("peloton::callbackReceived") << sanitizedValues;
    if (!values.value(QZSettings::peloton_code).toString().isEmpty()) {
        peloton_code = values.value(QZSettings::peloton_code).toString();
        qDebug() << "Peloton authorization code received: XXXX";
    }
}

void peloton::handleOAuthCallbackUrl(const QUrl &url) {
    if (!url.isValid()) {
        return;
    }

    if (!isAcceptedCallbackUrl(url)) {
        return;
    }

    QUrlQuery query(url);
    const QString code = query.queryItemValue(QStringLiteral("code"));
    const QString state = query.queryItemValue(QStringLiteral("state"));
    if (code.isEmpty()) {
        return;
    }

    if (!pelotonPendingState.isEmpty() && state != pelotonPendingState) {
        qDebug() << "Peloton OAuth callback state mismatch" << "received=XXXX expected=XXXX";
        if (homeform::singleton()) {
            homeform::singleton()->setToastRequested(QObject::tr("Peloton Auth Failed!"));
        }
        return;
    }

    qDebug() << "Peloton OAuth callback URL received" << sanitizedOAuthCallbackUrl(url);

    QVariantMap values;
    values.insert(QZSettings::peloton_code, code);
    callbackReceived(values);
    exchangeAuthorizationCode(code);
}

QOAuth2AuthorizationCodeFlow *peloton::peloton_connect() {
    if (manager) {

        delete manager;
        manager = nullptr;
    }
    if (pelotonOAuth) {

        delete pelotonOAuth;
        pelotonOAuth = nullptr;
    }
    if (pelotonReplyHandler) {

        delete pelotonReplyHandler;
        pelotonReplyHandler = nullptr;
    }
    manager = new QNetworkAccessManager(this);
    OAuth2Parameter parameter;
    pelotonOAuth = new QOAuth2AuthorizationCodeFlow(manager, this);
    pelotonOAuth->setScope(QStringLiteral("openid offline_access 3p.profile:r 3p.workout:r"));
    pelotonOAuth->setClientIdentifier(QStringLiteral(PELOTON_CLIENT_ID_S));
    pelotonOAuth->setAuthorizationUrl(QUrl(QStringLiteral("https://auth.onepeloton.com/oauth/authorize")));
    pelotonOAuth->setAccessTokenUrl(QUrl(QStringLiteral("https://auth.onepeloton.com/oauth/token")));
    pelotonOAuth->setModifyParametersFunction(
        buildModifyParametersFunction(QUrl(QLatin1String("")), QUrl(QLatin1String(""))));

    return pelotonOAuth;
}

void peloton::peloton_logout() {
    qDebug() << "Peloton logout";
    QSettings settings;
    // Clear base token keys
    settings.setValue(QZSettings::peloton_accesstoken, QStringLiteral(""));
    settings.setValue(QZSettings::peloton_refreshtoken, QStringLiteral(""));
    settings.setValue(QZSettings::peloton_lastrefresh, QStringLiteral(""));
    settings.setValue(QZSettings::peloton_expires, QStringLiteral(""));
    settings.setValue(QZSettings::peloton_code, QStringLiteral(""));
    // Clear user-specific tokens
    QString userId = settings.value(QZSettings::peloton_current_user_id).toString();
    if (!userId.isEmpty()) {
        settings.remove(getPelotonSettingKey(QZSettings::peloton_accesstoken, userId));
        settings.remove(getPelotonSettingKey(QZSettings::peloton_refreshtoken, userId));
        settings.remove(getPelotonSettingKey(QZSettings::peloton_expires, userId));
    }
    settings.setValue(QZSettings::peloton_current_user_id, QStringLiteral(""));
    // A login by hand on its way does not come after the logout
    delete codeReply;
    // A refresh on its way finds that its token is not the saved one any more and saves nothing
    loginRefresh = nullptr;
    cancelRequests();
    // Clear in-memory tokens
    tempAccessToken.clear();
    tempRefreshToken.clear();
    // Reset OAuth cookie jar
    if (pelotonOAuth) {
        pelotonOAuth->setToken(QStringLiteral(""));
        pelotonOAuth->setRefreshToken(QStringLiteral(""));
    }
    if (manager) {
        manager->setCookieJar(new QNetworkCookieJar(manager));
    }
#if !defined(Q_OS_ANDROID)
    stopDesktopRelayServer();
#endif
    qDebug() << "Peloton: tokens cleared";
}

void peloton::peloton_connect_clicked() {
    loginRefresh = nullptr;
    cancelRequests();

    QLoggingCategory::setFilterRules(QStringLiteral("qt.networkauth.*=true"));

    peloton_connect();
    connect(pelotonOAuth, &QOAuth2AuthorizationCodeFlow::authorizeWithBrowser, this, &peloton::onPelotonAuthorizeWithBrowser);
    connect(pelotonOAuth, &QOAuth2AuthorizationCodeFlow::granted, this, &peloton::onPelotonGranted);

    pelotonOAuth->grant();
    // qDebug() <<
    // QAbstractOAuth2::post("https://www.peloton.com/oauth/authorize?client_id=7976&scope=activity:read_all,activity:write&redirect_uri=http://127.0.0.1&response_type=code&approval_prompt=force");
}

QAbstractOAuth::ModifyParametersFunction peloton::buildModifyParametersFunction(const QUrl &clientIdentifier, const QUrl &clientIdentifierSharedKey) {
    return [this, clientIdentifier, clientIdentifierSharedKey](QAbstractOAuth::Stage stage, QVariantMap *parameters) {
        if (stage == QAbstractOAuth::Stage::RequestingAuthorization) {
            parameters->insert(QStringLiteral("audience"), QStringLiteral("https://api-3p.onepeloton.com/"));
            parameters->insert(QStringLiteral("responseType"), QStringLiteral("code")); /* Request refresh token*/
            parameters->insert(QStringLiteral("approval_prompt"),
                               QStringLiteral("force")); /* force user check scope again */
            parameters->insert(QStringLiteral("redirect_uri"), kPelotonRedirectUri);
            pelotonPendingState = parameters->value(QStringLiteral("state")).toString();
            QByteArray code = parameters->value(QStringLiteral("code")).toByteArray();
            // DON'T TOUCH THIS LINE, THANKS Roberto Viola
            (*parameters)[QStringLiteral("code")] = QUrl::fromPercentEncoding(code); // NOTE: Old code replaced by
        }
        if (stage == QAbstractOAuth::Stage::RequestingAccessToken) {
            parameters->insert(QStringLiteral("redirect_uri"), kPelotonRedirectUri);
        }
        if (stage == QAbstractOAuth::Stage::RefreshingAccessToken) {
            parameters->insert(QStringLiteral("client_id"), clientIdentifier);
            parameters->insert(QStringLiteral("client_secret"), clientIdentifierSharedKey);
        }
    };
}

void peloton::exchangeAuthorizationCode(const QString &code) {
    QNetworkRequest request(QUrl(QStringLiteral("https://auth.onepeloton.com/oauth/token?")));
    request.setRawHeader("Content-Type", "application/x-www-form-urlencoded");
    // As for the refresh: Qt itself waits without a limit for a server that does not answer
    request.setTransferTimeout(30000);

    QUrlQuery body;
    body.addQueryItem(QStringLiteral("client_id"), QStringLiteral(PELOTON_CLIENT_ID_S));
    body.addQueryItem(QStringLiteral("code"), code);
    body.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("authorization_code"));
    body.addQueryItem(QStringLiteral("redirect_uri"), kPelotonRedirectUri);

    if (manager) {
        delete manager;
        manager = nullptr;
    }
    manager = newNetwork();
    QNetworkReply *reply = manager->post(request, body.toString(QUrl::FullyEncoded).toUtf8());
    codeReply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply]() { authorizationCode_onfinish(reply); });
}

void peloton::authorizationCode_onfinish(QNetworkReply *reply) {
    codeReply.clear();
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        if (homeform::singleton()) {
            homeform::singleton()->setToastRequested(QObject::tr("Peloton Auth Failed!"));
        }
        qDebug() << QStringLiteral("Got error") << qUtf8Printable(reply->errorString());
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(reply->readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        qDebug() << tr("JSON parser error") << parseError.errorString();
        return;
    }

    tempAccessToken = document[QStringLiteral("access_token")].toString();
    tempRefreshToken = document[QStringLiteral("refresh_token")].toString();
    tempExpiresAt = QDateTime::currentDateTime();

    if (tempAccessToken.isEmpty()) {
        if (homeform::singleton()) {
            homeform::singleton()->setToastRequested(QObject::tr("Peloton Auth Failed!"));
        }
        return;
    }

    pelotonPendingState.clear();
    completeOAuthLogin();
}

bool peloton::isAcceptedCallbackUrl(const QUrl &url) const {
    if (!url.path().startsWith(QStringLiteral("/peloton/callback"))) {
        return false;
    }

    if (url.host() == QStringLiteral("www.qzfitness.com")) {
        return true;
    }

#if !defined(Q_OS_ANDROID)
    return url.host() == QStringLiteral("127.0.0.1") || url.host() == QStringLiteral("localhost");
#else
    return false;
#endif
}

void peloton::completeOAuthLogin() {
#if !defined(Q_OS_ANDROID)
    stopDesktopRelayServer();
#endif
    if(homeform::singleton()) {
        homeform::singleton()->setPelotonPopupVisible(true);
        homeform::singleton()->setToastRequested(QObject::tr("Peloton Login OK!"));
    }

    startLogin();
}

#if !defined(Q_OS_ANDROID)
bool peloton::ensureDesktopRelayServer() {
    if (!pelotonDesktopRelayServer) {
        pelotonDesktopRelayServer = new QTcpServer(this);
        connect(pelotonDesktopRelayServer, &QTcpServer::newConnection, this, &peloton::handleDesktopRelayConnection);
    }

    if (pelotonDesktopRelayServer->isListening() &&
        pelotonDesktopRelayServer->serverPort() == kPelotonDesktopRelayPort) {
        return true;
    }

    const bool listening =
        pelotonDesktopRelayServer->listen(QHostAddress(QStringLiteral("127.0.0.1")), kPelotonDesktopRelayPort);
    if (!listening) {
        qDebug() << "Peloton desktop relay failed to listen on port" << kPelotonDesktopRelayPort
                 << pelotonDesktopRelayServer->errorString();
        return false;
    }

    qDebug() << "Peloton desktop relay listening on 127.0.0.1:" << pelotonDesktopRelayServer->serverPort();
    return true;
}

void peloton::stopDesktopRelayServer() {
    if (pelotonDesktopRelayServer) {
        if (pelotonDesktopRelayServer->isListening()) {
            pelotonDesktopRelayServer->close();
        }
        delete pelotonDesktopRelayServer;
        pelotonDesktopRelayServer = nullptr;
    }
}

void peloton::handleDesktopRelayConnection() {
    while (pelotonDesktopRelayServer && pelotonDesktopRelayServer->hasPendingConnections()) {
        QTcpSocket *socket = pelotonDesktopRelayServer->nextPendingConnection();
        if (!socket) {
            continue;
        }

        socket->setProperty("pelotonRelayBuffer", QByteArray());
        connect(socket, &QTcpSocket::readyRead, this, &peloton::handleDesktopRelaySocketReadyRead);
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    }
}

void peloton::handleDesktopRelaySocketReadyRead() {
    QTcpSocket *socket = qobject_cast<QTcpSocket *>(sender());
    if (!socket) {
        return;
    }

    QByteArray buffer = socket->property("pelotonRelayBuffer").toByteArray();
    buffer += socket->readAll();
    socket->setProperty("pelotonRelayBuffer", buffer);

    if (!buffer.contains("\r\n\r\n")) {
        return;
    }

    const QList<QByteArray> lines = buffer.split('\n');
    if (lines.isEmpty()) {
        socket->disconnectFromHost();
        return;
    }

    const QByteArray requestLine = lines.first().trimmed();
    const QList<QByteArray> parts = requestLine.split(' ');
    QByteArray method;
    QByteArray target = "/";
    if (parts.size() >= 2) {
        method = parts.at(0).trimmed();
        target = parts.at(1).trimmed();
    }

    QByteArray responseBody;
    QByteArray statusLine;

    if (method == "OPTIONS") {
        statusLine = "HTTP/1.1 204 No Content\r\n";
        responseBody.clear();
    } else if (method == "GET") {
        const QUrl requestUrl = QUrl(QStringLiteral("http://127.0.0.1:%1%2")
                                         .arg(kPelotonDesktopRelayPort)
                                         .arg(QString::fromUtf8(target)));
        QMetaObject::invokeMethod(this, [this, requestUrl]() {
            handleOAuthCallbackUrl(requestUrl);
        }, Qt::QueuedConnection);

        statusLine = "HTTP/1.1 200 OK\r\n";
        responseBody = QByteArrayLiteral("<html><body><h2>QZ received the Peloton callback.</h2><p>You can close this tab.</p></body></html>");
    } else {
        statusLine = "HTTP/1.1 405 Method Not Allowed\r\n";
        responseBody = QByteArrayLiteral("Method Not Allowed");
    }

    QByteArray response = statusLine;
    response += "Access-Control-Allow-Origin: https://www.qzfitness.com\r\n";
    response += "Access-Control-Allow-Methods: GET, OPTIONS\r\n";
    response += "Access-Control-Allow-Headers: Content-Type\r\n";
    response += "Access-Control-Allow-Private-Network: true\r\n";
    response += "Cache-Control: no-store\r\n";
    response += "Connection: close\r\n";
    if (method == "GET") {
        response += "Content-Type: text/html; charset=utf-8\r\n";
    } else if (method == "OPTIONS") {
        response += "Content-Length: 0\r\n";
    } else {
        response += "Allow: GET, OPTIONS\r\n";
        response += "Content-Type: text/plain; charset=utf-8\r\n";
    }
    if (method != "OPTIONS") {
        response += "Content-Length: " + QByteArray::number(responseBody.size()) + "\r\n";
    }
    response += "\r\n";
    response += responseBody;

    socket->write(response);
    socket->disconnectFromHost();
}
#endif

// An access token is good for 24 hours. After a refresh Peloton does not accept the old refresh token any more, and the
// new one is lost when QZ is closed or killed before the answer is here. So there is no refresh at every start, only when
// the access token is half used or refused
bool peloton::savedTokenIsFresh(const QString &userId) {
    QSettings settings;
    if (getPelotonTokenForUser(QZSettings::peloton_accesstoken, userId).toString().isEmpty()) {
        return false;
    }
    // despite its name, the time when the token came
    const QDateTime saved = settings.value(getPelotonSettingKey(QZSettings::peloton_expires, userId)).toDateTime();
    if (!saved.isValid()) {
        return false;
    }
    const qint64 age = saved.secsTo(QDateTime::currentDateTime());
    return age >= 0 && age < 12 * 60 * 60;
}

void peloton::peloton_refreshtoken() {

    QSettings settings;
    // QUrlQuery params; //NOTE: clazy-unuse-non-tirial-variable

    QString userId = settings.value(QZSettings::peloton_current_user_id).toString();

    // Back to a user whose refresh is still on its way: the login goes on with it
    loginRefresh = refreshReplies.value(userId);
    if (loginRefresh) {
        return;
    }

    // If no user is logged in yet, just use the regular method
    if (userId.isEmpty()) {
        if (settings.value(QZSettings::peloton_refreshtoken).toString().isEmpty()) {
            if (!pelotonOAuth) {
                peloton_connect();
            }
            startWithSavedToken();
            return;
        }
    }

    if (savedTokenIsFresh(userId)) {
        startWithSavedToken();
        return;
    }
    requestNewToken();
}

void peloton::requestNewToken() {
    refreshTried = true;
    const QString userId = QSettings().value(QZSettings::peloton_current_user_id).toString();
    QNetworkRequest request(QUrl(QStringLiteral("https://auth.onepeloton.com/oauth/token?")));
    request.setRawHeader("Content-Type", "application/x-www-form-urlencoded");
    // Qt itself waits without a limit for a server that took the connection and does not answer
    request.setTransferTimeout(30000);

    // set params
    const QString refreshToken = getPelotonTokenForUser(QZSettings::peloton_refreshtoken, userId).toString();
    QUrlQuery body;
    body.addQueryItem(QStringLiteral("client_id"), QStringLiteral(PELOTON_CLIENT_ID_S));
    body.addQueryItem(QStringLiteral("refresh_token"), refreshToken);
    body.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("refresh_token"));
    
    // With a manager of its own: a manual login and the refresh of another user do not drop this request, the server
    // may have changed the token already
    QNetworkAccessManager *refreshManager = newNetwork();
    QNetworkReply *reply = refreshManager->post(request, body.toString(QUrl::FullyEncoded).toUtf8());
    refreshReplies.insert(userId, reply);
    loginRefresh = reply;
    connect(reply, &QNetworkReply::finished, this, [this, refreshManager, reply, userId, refreshToken]() {
        refreshReplies.remove(userId);
        refreshManager->deleteLater();
        refreshtoken_onfinish(reply, userId, refreshToken);
    });
}

void peloton::refreshtoken_onfinish(QNetworkReply *reply, const QString &userId, const QString &sentRefreshToken) {
    const bool forTheLogin = reply == loginRefresh;
    const bool current = getPelotonTokenForUser(QZSettings::peloton_refreshtoken, userId).toString() == sentRefreshToken;
    if (forTheLogin) {
        loginRefresh = nullptr;
        if (!current) {
            // a login by hand came first and the user is chosen again: its new token now
            peloton_refreshtoken();
            return;
        }
    }
    int statusCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    qDebug() << QStringLiteral("HTTP response code: ") << statusCode;

    // oops, no dice
    if (reply->error() != 0) {
        qDebug() << QStringLiteral("Got error") << qUtf8Printable(reply->errorString());
        if (forTheLogin) {
            if (homeform::singleton()) {
                homeform::singleton()->setToastRequested(QObject::tr("Peloton Auth Failed!"));
            }
            startWithSavedToken();
        }
        return;
    }

    // lets extract the access token, and possibly a new refresh token
    QByteArray r = reply->readAll();
    // the body has the access and refresh tokens; users may attach logs to public issues
    qDebug() << QStringLiteral("Got response:") << r.size() << QStringLiteral("bytes");

    QJsonParseError parseError;
    QJsonDocument document = QJsonDocument::fromJson(r, &parseError);

    // failed to parse result !?
    if (parseError.error != QJsonParseError::NoError) {
        qDebug() << tr("JSON parser error") << parseError.errorString();
    }

    QString access_token = document[QStringLiteral("access_token")].toString();
    QString refresh_token = document[QStringLiteral("refresh_token")].toString();

    // Saved at once and for the user who asked, whoever is chosen now: the old token does not work any more. Not over
    // a logout or a new login that came first
    const bool refreshed = current && !access_token.isEmpty() && !refresh_token.isEmpty();
    if (refreshed) {
        savePelotonTokenForUser(QZSettings::peloton_accesstoken, access_token, userId);
        savePelotonTokenForUser(QZSettings::peloton_refreshtoken, refresh_token, userId);
        savePelotonTokenForUser(QZSettings::peloton_expires, QDateTime::currentDateTime(), userId);
    }
    if (!forTheLogin) {
        return;
    }
    if (refreshed) {
        tempAccessToken = access_token;
        tempRefreshToken = refresh_token;
        tempExpiresAt = QDateTime::currentDateTime();
        if (homeform::singleton()) {
            homeform::singleton()->setToastRequested(QObject::tr("Peloton Login OK!"));
        }
    }
    startWithSavedToken();
}

QString peloton::getPelotonWorkoutUrl() {
    if (current_ride_id.isEmpty()) {
        return "";
    }
    
    // Build Peloton workout URL
    QString workoutType = current_workout_type.toLower();
    if (workoutType.contains("cycling") || workoutType.contains("bike")) {
        return QString("https://members.onepeloton.com/classes/cycling?modal=classDetailsModal&classId=%1").arg(current_ride_id);
    } else if (workoutType.contains("running") || workoutType.contains("treadmill")) {
        return QString("https://members.onepeloton.com/classes/running?modal=classDetailsModal&classId=%1").arg(current_ride_id);
    } else if (workoutType.contains("rowing") || workoutType.contains("row")) {
        return QString("https://members.onepeloton.com/classes/rowing?modal=classDetailsModal&classId=%1").arg(current_ride_id);
    } else if (workoutType.contains("strength")) {
        return QString("https://members.onepeloton.com/classes/strength?modal=classDetailsModal&classId=%1").arg(current_ride_id);
    } else if (workoutType.contains("yoga")) {
        return QString("https://members.onepeloton.com/classes/yoga?modal=classDetailsModal&classId=%1").arg(current_ride_id);
    } else if (workoutType.contains("meditation")) {
        return QString("https://members.onepeloton.com/classes/meditation?modal=classDetailsModal&classId=%1").arg(current_ride_id);
    } else if (workoutType.contains("stretching")) {
        return QString("https://members.onepeloton.com/classes/stretching?modal=classDetailsModal&classId=%1").arg(current_ride_id);
    } else if (workoutType.contains("cardio")) {
        return QString("https://members.onepeloton.com/classes/cardio?modal=classDetailsModal&classId=%1").arg(current_ride_id);
    } else if (workoutType.contains("circuit")) {
        return QString("https://members.onepeloton.com/classes/circuit?modal=classDetailsModal&classId=%1").arg(current_ride_id);
    } else {
        // Default to cycling if type is not recognized
        return QString("https://members.onepeloton.com/classes/cycling?modal=classDetailsModal&classId=%1").arg(current_ride_id);
    }
}
