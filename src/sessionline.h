#ifndef SESSIONLINE_H
#define SESSIONLINE_H

#include <QDateTime>
#include <QGeoCoordinate>
#include <QTimer>
#include <QMetaType>
#include <QList>
#include <limits>

#include "definitions.h"

class SessionLine {

  public:
    double speed;
    int8_t inclination;
    double distance;
    uint16_t watt;
    resistance_t resistance;
    int8_t peloton_resistance;
    uint8_t heart;
    double pace;
    uint8_t cadence;
    QDateTime time;
    double calories;
    double elevationGain;
    double negativeElevationGain;
    uint32_t elapsedTime;
    bool lapTrigger = false;
    uint32_t totalStrokes;
    double avgStrokesRate;
    double maxStrokesRate;
    double avgStrokesLength;
    QGeoCoordinate coordinate;
    double instantaneousStrideLengthCM;
    double groundContactMS;
    double verticalOscillationMM;
    double target_cadence;
    double target_watt;
    double target_resistance;
    double target_inclination;
    double target_speed;
    double stepCount = 0;
    double coreTemp;
    double bodyTemp;
    double heatStrainIndex;
    double hrv;
    QList<double> rrIntervals;  // RR-intervals in milliseconds for HRV
    // The first line after a crash or a restart of QZ: the time since the line before it is no part of the workout
    bool afterInterruption = false;

    // Read-only FIT history metadata; never used by FIT export or live recording.
    double fitPreviewAltitude = std::numeric_limits<double>::quiet_NaN(); // metres
    double fitPreviewDistance = std::numeric_limits<double>::quiet_NaN(); // metres
    double fitPreviewGrade = std::numeric_limits<double>::quiet_NaN(); // percent
    double fitPreviewTotalAscent = std::numeric_limits<double>::quiet_NaN(); // metres, final record only

    SessionLine();
    SessionLine(double speed, int8_t inclination, double distance, uint16_t watt, resistance_t resistance,
                int8_t peloton_resistance, uint8_t heart, double pace, uint8_t cadence, double calories,
                double elevationGain, double negativeElevationGain, uint32_t elapsed, bool lap, uint32_t totalStrokes, double avgStrokesRate,
                double maxStrokesRate, double avgStrokesLength, const QGeoCoordinate coordinate,
                double instantaneousStrideLengthCM, double groundContactMS, double verticalOscillationMM, double stepCount,
                double target_cadence, double target_watt, double target_resistance,
                double target_inclination, double target_speed,
                double coreTemp, double bodyTemp, double heatStrainIndex, double hrv,
                const QList<double> &rrIntervals,
                const QDateTime &time = QDateTime::currentDateTime());

    // The values of one metric in the last `seconds` lines of the session (a line per second), oldest first.
    // Metrics: watt, heart, cadence, speed, inclination (whole percent), resistance, peloton_resistance and
    // target_watt, target_cadence, target_speed, target_inclination, target_resistance. Empty for any other
    // name. miles: speed and target_speed come in mph (they are stored in km/h).
    static QList<double> history(const QList<SessionLine> &session, const QString &metric, int seconds,
                                 bool miles = false);
};

// Make SessionLine known to Qt's meta-type system (required for queued connections/Q_ARG usage)
Q_DECLARE_METATYPE(SessionLine)

#endif // SESSIONLINE_H
