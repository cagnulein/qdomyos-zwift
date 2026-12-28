#include "sessionline.h"

SessionLine::SessionLine(double speed, double inclination, double distance, uint16_t watt, resistance_t resistance,
                         int8_t peloton_resistance, uint8_t heart, double pace, uint8_t cadence, double calories,
                         double elevationGain, double negativeElevationGain, uint32_t elapsed, bool lap, uint32_t totalStrokes, double avgStrokesRate,
                         double maxStrokesRate, double avgStrokesLength, const QGeoCoordinate coordinate,
                         double instantaneousStrideLengthCM, double groundContactMS, double verticalOscillationMM, double stepCount,
                         double target_cadence, double target_watt, double target_resistance,
                         double target_inclination, double target_speed,
                         double coreTemp, double bodyTemp, double heatStrainIndex, double hrv,
                         const QList<double> &rrIntervals,
                         const QDateTime &time) {
    this->speed = speed;
    this->inclination = inclination;
    this->distance = distance;
    this->watt = watt;
    this->resistance = resistance;
    this->peloton_resistance = peloton_resistance;
    this->heart = heart;
    this->pace = pace;
    this->time = time;
    this->cadence = cadence;
    this->calories = calories;
    this->elevationGain = elevationGain;
    this->negativeElevationGain = negativeElevationGain;
    this->elapsedTime = elapsed;
    this->lapTrigger = lap;
    this->totalStrokes = totalStrokes;
    this->avgStrokesLength = avgStrokesLength;
    this->avgStrokesRate = avgStrokesRate;
    this->maxStrokesRate = maxStrokesRate;
    this->coordinate = coordinate;
    this->instantaneousStrideLengthCM = instantaneousStrideLengthCM;
    this->groundContactMS = groundContactMS;
    this->verticalOscillationMM = verticalOscillationMM;
    this->target_cadence = target_cadence;
    this->target_watt = target_watt;
    this->target_resistance = target_resistance;
    this->target_inclination = target_inclination;
    this->target_speed = target_speed;
    this->stepCount = stepCount;
    this->coreTemp = coreTemp;
    this->bodyTemp = bodyTemp;
    this->heatStrainIndex = heatStrainIndex;
    this->hrv = hrv;
    this->rrIntervals = rrIntervals;
}

SessionLine::SessionLine() {}

QList<double> SessionLine::history(const QList<SessionLine> &session, const QString &metric, int seconds,
                                   bool miles) {
    QList<double> values;
    for (int i = qMax(0, session.size() - qMax(0, seconds)); i < session.size(); ++i) {
        const SessionLine &line = session.at(i);
        if (metric == QLatin1String("watt"))
            values.append(line.watt);
        else if (metric == QLatin1String("heart"))
            values.append(line.heart);
        else if (metric == QLatin1String("cadence"))
            values.append(line.cadence);
        else if (metric == QLatin1String("speed"))
            values.append(miles ? line.speed * 0.621371 : line.speed);
        else if (metric == QLatin1String("inclination"))
            values.append(line.inclination);
        else if (metric == QLatin1String("resistance"))
            values.append(line.resistance);
        else if (metric == QLatin1String("peloton_resistance"))
            values.append(line.peloton_resistance);
        else if (metric == QLatin1String("target_watt"))
            values.append(line.target_watt);
        else if (metric == QLatin1String("target_cadence"))
            values.append(line.target_cadence);
        else if (metric == QLatin1String("target_speed"))
            values.append(miles ? line.target_speed * 0.621371 : line.target_speed);
        else if (metric == QLatin1String("target_inclination"))
            values.append(line.target_inclination);
        else if (metric == QLatin1String("target_resistance"))
            values.append(line.target_resistance);
        else
            break;
    }
    return values;
}
