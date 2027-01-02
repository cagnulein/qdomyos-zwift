
#include "devices/bike.h"
#include "qdebugfixup.h"
#include "homeform.h"
#include "mywhooshlink.h"
#include <QSettings>
#include <QStringList>
#include <cmath>

bike::bike() { elapsed.setType(metric::METRIC_ELAPSED); }

double bike::powerZoneValueToFtpPercentage(double zoneValue) {
    if (zoneValue <= 1.9) {
        // Zone 1: 0-55% FTP range
        double targetPerc = zoneValue * 0.50; // zoneValue 1.0->50%, safely within Zone 1 boundary
        if (targetPerc > 0.55) {
            targetPerc = 0.55;
        }
        return targetPerc;
    }
    if (zoneValue <= 2.9) {
        // Zone 2: 56-75% FTP range
        return 0.56 + (zoneValue - 2.0) * 0.19; // zoneValue 2.0->56%, 3.0->75%
    }
    if (zoneValue <= 3.9) {
        // Zone 3: 76-90% FTP range
        return 0.76 + (zoneValue - 3.0) * 0.14; // zoneValue 3.0->76%, 4.0->90%
    }
    if (zoneValue <= 4.9) {
        // Zone 4: 91-105% FTP range
        return 0.91 + (zoneValue - 4.0) * 0.14; // zoneValue 4.0->91%, 5.0->105%
    }
    if (zoneValue <= 5.9) {
        // Zone 5: 106-120% FTP range
        return 1.06 + (zoneValue - 5.0) * 0.14; // zoneValue 5.0->106%, 6.0->120%
    }
    if (zoneValue <= 6.9) {
        // Zone 6: 121-150% FTP range
        return 1.21 + (zoneValue - 6.0) * 0.29; // zoneValue 6.0->121%, 7.0->150%
    }
    // Zone 7: 151%+ FTP range
    return 1.51 + (zoneValue - 7.0) * 0.19; // zoneValue 7.0->151%, 8.0->170%
}

int bike::powerZoneValueToWatts(double zoneValue, double ftp) {
    return qRound(ftp * powerZoneValueToFtpPercentage(zoneValue));
}

bool bike::targetPowerOverridesExternalApp(qint64 lastAppFrame, qint64 now, bool appErgMode,
                                           bool autoResistance) {
    // an app that sends its own target power (ERG) is followed by the tile, so there is nothing to warn about;
    // the conflict is an app driving slope or resistance while the tile keeps re-sending its power.
    // With auto resistance off the app's grade and resistance are dropped (changeInclination/changeResistance),
    // so the tile has nothing to fight.
    const bool externalControllerActive = lastAppFrame > 0 && now <= lastAppFrame + 2000;
    return autoResistance && externalControllerActive && !appErgMode;
}

bool bike::targetZoneTileHoldsTarget(bool overridePower, bool bikeHasOwnErg, bool appActive) {
    // T.Zone +/-: whether the last requested power is the target the tile set. Without its own ERG the
    // T.Power(W) loop in homeform::update() re-sends it over the app's commands. A bike with its own ERG keeps
    // the last power it was asked for, as T.Power(W) steps from it there, until the app sends a command: within
    // 2 s of the app's frame the bike may be following the app's grade instead.
    return overridePower && (!bikeHasOwnErg || !appActive);
}

bool bike::trainingProgramRuns(bool programStarted, bool programHasRows) {
    // Whether a training program with rows is running, so it, not T.Power(W) or T.Zone, drives the bike: the T.Power(W)
    // loop (homeform::updateTargetPowerOverride) and the T.Zone start (homeform.cpp, targetZoneBasePower). A
    // program without rows is no program: Start after Pause or Stop marks even the empty one as started
    // (trainprogram::restart()), and the loop would stay off until QZ is restarted.
    return programStarted && programHasRows;
}

int bike::targetZoneStartPower(bool tileHoldsTarget, bool programRuns, bool programRowHasPower,
                               bool appSendsPower, double lastRequestedPower, double ridden5s, double ftp) {
    // T.Zone +/-: the watts the step starts from, 0 when there is nothing to start from (the press is ignored).
    // The last requested power, when it is a real target: the tile holds it and no program runs
    // (trainingProgramRuns), the program row sets the power, or the app is in ERG and QZ keeps that power
    // on the bike. Otherwise the power ridden now: in free ride the app may send only a grade, the last requested
    // power is then 0 or an old value, and the tile would hold that.
    // Below 10% of FTP (coasting) there is no start: the tile would hold almost no load.
    const int requested = qRound(lastRequestedPower);
    // a held target is above 0, as the loop needs (homeform::updateTargetPowerOverride)
    if ((tileHoldsTarget && !programRuns && requested > 0) || programRowHasPower ||
        (appSendsPower && requested > 0)) {
        return requested;
    }
    const int ridden = qRound(ridden5s);
    return ridden >= qMax(1, qRound(ftp * 0.10)) ? ridden : 0;
}

// The T.Zone tile scale, as homeform::update() shows a target (requestedZone): zone N starts at
// targetZoneStartPerc[N-1] % of FTP and runs to the next start, 151% and above is a flat Z7.
// Not powerZoneValueToFtpPercentage(): that one places preset targets inside a zone (Z1.0 is 50% of FTP).
static const double targetZoneStartPerc[] = {0, 56, 76, 91, 106, 121, 151};

static double targetZonePercOfValue(double zone) {
    if (zone >= 7) {
        return targetZoneStartPerc[6];
    }
    const int i = qBound(0, int(zone) - 1, 5);
    return targetZoneStartPerc[i] + (zone - (i + 1)) * (targetZoneStartPerc[i + 1] - targetZoneStartPerc[i]);
}

double bike::targetZoneTileValue(double watts, double ftp) {
    // the zone homeform::update() shows on the T.Zone tile for this target, before its one-decimal rounding
    const double perc = (watts / ftp) * 100.0;
    if (perc >= targetZoneStartPerc[6]) {
        return 7;
    }
    int i = 5;
    while (i > 0 && perc < targetZoneStartPerc[i]) {
        i--;
    }
    const double zone =
        (i + 1) + (perc - targetZoneStartPerc[i]) / (targetZoneStartPerc[i + 1] - targetZoneStartPerc[i]);
    // as update(): the value stays below the next zone (double precision)
    return qMin(zone, i + 1.9999);
}

int bike::targetZoneStepWatts(int base, double ftp, int direction) {
    // T.Zone +/-: the new target for one press, 0.1 of a zone up (direction 1) or down (-1) from the value the
    // tile shows for base, so every press moves the shown zone by 0.1 (with whole watts: from an FTP of about
    // 65 W). The tile shows Z7.0 at any power from 151% of FTP: there a press is 1% of FTP both ways, so "-" from
    // a sprint does not drop to Z6.9 at once. Not below 1 W, as T.Power(W).
    const double value = targetZoneTileValue(base, ftp);
    // the same rounding as the tile text: QString::number(zone, 'f', 1)
    const double shown = QString::number(value, 'f', 1).toDouble();
    int watts;
    if ((direction > 0 && shown >= 7) || (direction < 0 && value >= 7)) {
        watts = base + direction * qMax(1, qRound(ftp * 0.01));
    } else {
        const double zone = qMax(1.0, shown + 0.1 * direction);
        watts = qRound(ftp * targetZonePercOfValue(zone) / 100.0);
        // a press always moves the target, even when rounding lands on the same watts
        watts = direction > 0 ? qMax(watts, base + 1) : qMin(watts, base - 1);
    }
    return qMax(1, watts);
}

bool bike::targetPowerReleaseAvailable() {
    return targetPowerReleaseSupported() && m_targetPowerOverrideActive && autoResistanceEnable &&
           m_lastAppCommand != AppCommand::None;
}

void bike::changeResistanceFromApp(resistance_t resistance) {
    const bool appErgActive = m_lastAppCommand == AppCommand::Power && m_lastAppPower > 0 &&
                              RequestedPower.value() == m_lastAppPower;
    m_lastAppCommand = AppCommand::Resistance;
    m_lastAppResistance = resistance;
    // with auto resistance off changeResistance() only records the request, as before
    if (targetPowerReleaseSupported() && m_targetPowerOverrideActive && autoResistanceEnable) {
        qDebug() << QStringLiteral("app resistance kept for Return to app, target power tile in control")
                 << resistance;
        return;
    }
    // A slope-based driver can already have queued power for the new grade.
    const bool slopePowerActive = m_slopeControlEnabled && m_lastSlopeTargetPower == RequestedPower.value();
    if (autoResistanceEnable && !m_targetPowerOverrideActive && appErgActive && !slopePowerActive) {
        // Release the outgoing ERG target before applying the app's new load.
        RequestedPower = 0;
        requestPower = -1;
    }
    changeResistance(resistance);
}

void bike::rememberAppPower(int32_t power) {
    m_lastSlopeTargetPower = -1;
    m_lastAppCommand = AppCommand::Power;
    m_lastAppPower = power;
}

bool bike::releaseTargetPowerToApp() {
    m_targetPowerOverrideActive = false;
    QSettings settings;
    if (m_lastAppCommand == AppCommand::Resistance) {
        qDebug() << QStringLiteral("Return to app: app resistance restored") << m_lastAppResistance;
        settings.setValue(QZSettings::zwift_erg, false);
        changeResistance(m_lastAppResistance);
        return true;
    }
    if (m_lastAppCommand == AppCommand::Power) {
        qDebug() << QStringLiteral("Return to app: app target power restored") << m_lastAppPower;
        settings.setValue(QZSettings::zwift_erg, true);
        changePower(m_lastAppPower);
        return true;
    }
    qDebug() << QStringLiteral("Return to app: no app command to restore");
    return false;
}

void bike::forgetAppCommand() {
    if (m_lastAppCommand != AppCommand::None) {
        qDebug() << QStringLiteral("app disconnected: stored app command dropped");
    }
    m_lastAppCommand = AppCommand::None;
}

virtualbike *bike::VirtualBike() { return dynamic_cast<virtualbike*>(this->VirtualDevice()); }

void bike::changeResistance(resistance_t resistance) {
    QSettings settings;
    double zwift_erg_resistance_up =
        settings.value(QZSettings::zwift_erg_resistance_up, QZSettings::default_zwift_erg_resistance_up).toDouble();
    double zwift_erg_resistance_down =
        settings.value(QZSettings::zwift_erg_resistance_down, QZSettings::default_zwift_erg_resistance_down).toDouble();

    qDebug() << QStringLiteral("bike::changeResistance") << autoResistanceEnable << resistance;

    lastRawRequestedResistanceValue = resistance;
    const double gearModifier = applyGearModifier() ? gearsModifier() : 0.0;
    if (autoResistanceEnable) {
        double v = (resistance * m_difficult) + gearModifier;
        if ((double)v > zwift_erg_resistance_up) {
            qDebug() << "zwift_erg_resistance_up filter enabled!";
            v = (resistance_t)zwift_erg_resistance_up;
        } else if ((double)v < zwift_erg_resistance_down) {
            qDebug() << "zwift_erg_resistance_down filter enabled!";
            v = (resistance_t)zwift_erg_resistance_down;
        }
        requestResistance = v;
        emit resistanceChanged(requestResistance);
    }
    RequestedResistance = resistance * m_difficult + gearModifier;
}

void bike::changeInclination(double grade, double percentage) {
    qDebug() << QStringLiteral("bike::changeInclination") << autoResistanceEnable << grade << percentage;
    lastRawRequestedInclinationValue = grade;
    if (autoResistanceEnable) {        
        requestInclination = grade;
    }
    emit inclinationChanged(grade, percentage);
}

// originally made for renphobike, but i guess it could be very generic
uint16_t bike::powerFromResistanceRequest(resistance_t requestResistance) {
    // this bike has resistance level to N.m so the formula is Power (kW) = Torque (N.m) x Speed (RPM) / 9.5488
    double cadence = RequestedCadence.value();
    if (cadence <= 0)
        cadence = Cadence.value();
    return (requestResistance * cadence) / 9.5488;
}

void bike::changeRequestedPelotonResistance(int8_t resistance) { RequestedPelotonResistance = resistance; }
void bike::changeCadence(int16_t cadence) { RequestedCadence = cadence; }
int32_t bike::powerTargetWithExternalSensorDelta(int32_t target, double referencePower,
                                                  double externalPower, double maxDifference) {
    if (target <= 0 || referencePower <= 0 || externalPower <= 0 || maxDifference <= 0 ||
        !std::isfinite(referencePower) || !std::isfinite(externalPower)) {
        return target;
    }

    const double delta = referencePower - externalPower;
    if (std::abs(delta) >= maxDifference)
        return target;
    return static_cast<int32_t>(target + delta);
}

void bike::changePower(int32_t power) {

    RequestedPower = power; // in order to paint in any case the request power on the charts

    if (!autoResistanceEnable) {
        qDebug() << QStringLiteral("changePower ignored because auto resistance is disabled");
        return;
    }

    QSettings settings;
    bool power_sensor = !settings.value(QZSettings::power_sensor_name, QZSettings::default_power_sensor_name)
                             .toString()
                             .startsWith(QStringLiteral("Disabled"));
    double erg_filter_upper =
        settings.value(QZSettings::zwift_erg_filter, QZSettings::default_zwift_erg_filter).toDouble();
    double erg_filter_lower =
        settings.value(QZSettings::zwift_erg_filter_down, QZSettings::default_zwift_erg_filter_down).toDouble();
    
    // Apply bike power offset
    int bike_power_offset = settings.value(QZSettings::bike_power_offset, QZSettings::default_bike_power_offset).toInt();
    power += bike_power_offset;
    qDebug() << QStringLiteral("changePower: original power with offset applied: ") + QString::number(power) + QStringLiteral(" (offset: ") + QString::number(bike_power_offset) + QStringLiteral(")");

    requestPower = power; // used by some bikes that have ERG mode builtin
    
    // With native ERG plus an external power meter, compensate the systematic
    // difference between the external meter and the trainer's own power reading.
    // Using external-vs-raw bias avoids chasing rider/transient power directly.
    // The existing ERG filters limit the correction in each direction and the
    // settling period prevents averages from the previous interval being used.
    const bool biasCompensation = settings.value(QZSettings::external_erg_bias_compensation,
                                                 QZSettings::default_external_erg_bias_compensation).toBool();
    if (power_sensor && ergModeSupported && m_rawWatt.value() > 0 && m_watt.value() > 0) {
        if (!biasCompensation) {
            // Preserve the original native ERG compensation exactly when disabled.
            const int32_t corrected = powerTargetWithExternalSensorDelta(
                requestPower, requestPower, m_watt.average5s(), qMax(erg_filter_upper, erg_filter_lower));
            if (corrected != requestPower) {
                qDebug() << "applying delta watt to power request m_rawWatt" << m_rawWatt.average5s()
                         << "watt" << m_watt.average5s() << "req" << requestPower;
                requestPower = corrected;
            }
        } else {
            const qint64 targetAgeMs = RequestedPower.valueChanged().msecsTo(QZClock::currentDateTime());
            const bool settling = targetAgeMs >= 0 && targetAgeMs < 3000;
            const double rawPower = m_rawWatt.average5s();
            const double externalPower = m_watt.average5s();

            if (!settling && rawPower > 0 && externalPower > 0) {
                const double sensorBias = externalPower - rawPower;
                const double maxCorrectionUp = qMax(0.0, erg_filter_upper);
                const double maxCorrectionDown = qMax(0.0, erg_filter_lower);
                const double correction = qBound(-maxCorrectionDown, -sensorBias, maxCorrectionUp);
                const double compensatedPower = qMax(0.0, requestPower + correction);

                qDebug() << "external ERG bias compensation"
                         << "target" << requestPower
                         << "raw" << rawPower
                         << "external" << externalPower
                         << "bias" << sensorBias
                         << "correction" << correction
                         << "final" << compensatedPower;

                requestPower = compensatedPower;
            } else {
                qDebug() << "external ERG bias settling"
                         << "target" << requestPower
                         << "raw" << rawPower
                         << "external" << externalPower
                         << "targetAgeMs" << targetAgeMs;
            }
        }
    }

    bool force_resistance =
        settings.value(QZSettings::virtualbike_forceresistance, QZSettings::default_virtualbike_forceresistance)
            .toBool();
    // bool erg_mode = settings.value(QZSettings::zwift_erg, QZSettings::default_zwift_erg).toBool(); //Not used
    // anywhere in code
    double deltaDown = wattsMetric().value() - ((double)power);
    double deltaUp = ((double)power) - wattsMetric().value();
    qDebug() << QStringLiteral("filter  ") + QString::number(deltaUp) + " " + QString::number(deltaDown) + " " +
                    QString::number(erg_filter_upper) + " " + QString::number(erg_filter_lower);
    if (!ergModeSupported && force_resistance /*&& erg_mode*/ &&
        (deltaUp > erg_filter_upper || deltaDown > erg_filter_lower)) {
        resistance_t r = (resistance_t)resistanceFromPowerRequest(power);
        changeResistance(r); // resistance start from 1
    }
}

double bike::gears() {
    QSettings settings;
    bool gears_zwift_ratio = settings.value(QZSettings::gears_zwift_ratio, QZSettings::default_gears_zwift_ratio).toBool();
    bool gears_custom_table_enabled = settings.value(QZSettings::gears_custom_table_enabled, QZSettings::default_gears_custom_table_enabled).toBool();
    double gears_offset = settings.value(QZSettings::gears_offset, QZSettings::default_gears_offset).toDouble();
    if(gears_zwift_ratio || gears_custom_table_enabled) {
        if(m_gears < 1)
            return 1.0;
        else if(m_gears > 24)
            return 24.0;
    }
    return m_gears + gears_offset;
}

double bike::gearsModifier() {
    QSettings settings;
    const bool gears_custom_table_enabled =
        settings.value(QZSettings::gears_custom_table_enabled, QZSettings::default_gears_custom_table_enabled).toBool();
    const bool zwift_gear_ui_aligned =
        settings.value(QZSettings::zwift_gear_ui_aligned, QZSettings::default_zwift_gear_ui_aligned).toBool();
    if (gears_custom_table_enabled && zwift_gear_ui_aligned && VirtualBike()) {
        const double zwiftGear = VirtualBike()->currentGear();
        if (zwiftGear > 0) {
            return gearsModifier(zwiftGear);
        }
    }
    return gearsModifier(m_gears);
}

double bike::gearsModifier(double requestedGear) {
    QSettings settings;
    if (!settings.value(QZSettings::gears_custom_table_enabled, QZSettings::default_gears_custom_table_enabled).toBool()) {
        const bool gears_zwift_ratio = settings.value(QZSettings::gears_zwift_ratio, QZSettings::default_gears_zwift_ratio).toBool();
        if (gears_zwift_ratio) {
            return qBound(1.0, requestedGear, 24.0);
        }
        return requestedGear + settings.value(QZSettings::gears_offset, QZSettings::default_gears_offset).toDouble();
    }

    int gear = qRound(requestedGear);
    if (gear < 1) {
        gear = 1;
    } else if (gear > 24) {
        gear = 24;
    }

    const QString table = settings.value(QZSettings::gears_custom_table, QZSettings::default_gears_custom_table).toString();
    const QStringList rows = table.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &row : rows) {
        const QStringList parts = row.split(QLatin1Char('|'));
        if (parts.length() < 2) {
            continue;
        }
        bool gearOk = false;
        bool valueOk = false;
        const int rowGear = parts.at(0).trimmed().toInt(&gearOk);
        const double value = parts.at(1).trimmed().toDouble(&valueOk);
        if (gearOk && valueOk && rowGear == gear) {
            return qBound(-100.0, value, 100.0);
        }
    }

    return gear;
}

void bike::setGears(double gears) {
    QSettings settings;
    bool gears_zwift_ratio = settings.value(QZSettings::gears_zwift_ratio, QZSettings::default_gears_zwift_ratio).toBool();
    bool gears_custom_table_enabled = settings.value(QZSettings::gears_custom_table_enabled, QZSettings::default_gears_custom_table_enabled).toBool();
    double gears_offset = settings.value(QZSettings::gears_offset, QZSettings::default_gears_offset).toDouble();
    const double previousGears = m_gears;
    if (!gears_custom_table_enabled) {
        gears -= gears_offset;
    }
    if (gears_zwift_ratio || gears_custom_table_enabled) {
        gears = qRound(gears);
    }
    qDebug() << "setGears" << gears;

    virtualbike *virtualBike = VirtualBike();
    const qint64 lastFtmsFrame = virtualBike ? virtualBike->whenLastFTMSFrameReceived() : 0;
    const bool externalControllerActive =
        lastFtmsFrame > 0 && QDateTime::currentMSecsSinceEpoch() <= lastFtmsFrame + 2000;
    const bool ergModeActive =
        settings.value(QZSettings::zwift_erg, QZSettings::default_zwift_erg).toBool();
    if (!cadenceDrivenSlope() && !externalControllerActive && ergModeActive &&
        RequestedPower.value() > 0 && homeform::singleton()) {
        if (gears > m_gears) {
            qDebug() << "Standalone ERG: translating gear up to target power jog";
            homeform::singleton()->keyboardPlus(QStringLiteral("target_power"));
            return;
        } else if (gears < m_gears) {
            qDebug() << "Standalone ERG: translating gear down to target power jog";
            homeform::singleton()->keyboardMinus(QStringLiteral("target_power"));
            return;
        }
    }

    // Gear boundary handling with smart clamping logic:
    // - If we're trying to set a gear outside valid range AND we're already at a valid gear,
    //   reject the change (normal case: user at gear 1 tries to go to 0.5, should fail)
    // - If we're trying to set a gear outside valid range BUT we're currently below minimum,
    //   clamp to valid range (startup case: system starts at 0, first gearUp with 0.5 gain 
    //   goes to 0.5, should be clamped to 1 to allow the system to reach valid state)
    // This prevents the system from getting stuck below minGears due to fractional gains
    // while preserving normal boundary rejection behavior for users at valid gear positions
    if((gears_zwift_ratio || gears_custom_table_enabled) && (gears > 24 || gears < 1)) {
        if(gears > 24) {
            if(m_gears >= 24) {
                qDebug() << "new gear value ignored - already at maximum: 24";
                emit gearFailedUp();
                return;
            } else {
                qDebug() << "gear value clamped to maximum: 24";
                gears = 24;
                emit gearFailedUp();
            }
        } else {
            if(m_gears >= 1) {
                qDebug() << "new gear value ignored - already at minimum: 1";
                emit gearFailedDown();
                return;
            } else {
                qDebug() << "gear value clamped to minimum: 1";
                gears = 1;
                emit gearFailedDown();
            }
        }
    }

    if(gears > maxGears()) {
        if(m_gears >= maxGears()) {
            qDebug() << "new gear value ignored - already at maxGears" << maxGears();
            emit gearFailedUp();
            return;
        } else {
            qDebug() << "gear value clamped to maxGears" << maxGears();
            gears = maxGears();
            emit gearFailedUp();
        }
    }

    if(gears < minGears()) {
        if(m_gears >= minGears()) {
            qDebug() << "new gear value ignored - already at or above minGears" << minGears();
            emit gearFailedDown();
            return;
        } else {
            qDebug() << "gear value clamped to minGears" << minGears();
            gears = minGears();
            emit gearFailedDown();
        }
    }

    if(m_gears > gears) {
        emit gearOkDown();
    } else {
        emit gearOkUp();
    }

    m_gears = gears;
    if(homeform::singleton()) {
        homeform::singleton()->updateGearsValue();
    }

    
    if (MyWhooshLink::instance() && MyWhooshLink::instance()->isEnabled() &&
        !qFuzzyCompare(previousGears + 1.0, m_gears + 1.0)) {
        const bool uiAligned = settings.value(QZSettings::zwift_gear_ui_aligned,
                                              QZSettings::default_zwift_gear_ui_aligned).toBool();
        if (uiAligned) {
            MyWhooshLink::instance()->syncGearValue(qRound(m_gears));
        } else {
            const int steps = qAbs(qRound(m_gears - previousGears));
            for (int i = 0; i < steps; ++i) {
                if (m_gears > previousGears) {
                    MyWhooshLink::instance()->handleGearUp(true);
                } else if (m_gears < previousGears) {
                    MyWhooshLink::instance()->handleGearDown(true);
                }
            }
        }
    }

    if (settings.value(QZSettings::gears_restore_value, QZSettings::default_gears_restore_value).toBool())
        settings.setValue(QZSettings::gears_current_value, m_gears);

    if (replayResistanceOnGearChange() && lastRawRequestedResistanceValue != -1) {
        changeResistance(lastRawRequestedResistanceValue);
    }
}

double bike::maxGears() {
    QSettings settings;
    return settings.value(QZSettings::gears_max, QZSettings::default_gears_max).toDouble();
}

double bike::minGears() {
    QSettings settings;
    return settings.value(QZSettings::gears_min, QZSettings::default_gears_min).toDouble();
}

double bike::currentCrankRevolutions() { return CrankRevs; }
uint16_t bike::lastCrankEventTime() { return LastCrankEventTime; }
metric bike::lastRequestedResistance() { return RequestedResistance; }
metric bike::lastRequestedPelotonResistance() { return RequestedPelotonResistance; }
metric bike::lastRequestedCadence() { return RequestedCadence; }
metric bike::lastRequestedPower() { return RequestedPower; }
metric bike::currentResistance() { return Resistance; }
uint8_t bike::fanSpeed() { return FanSpeed; }
bool bike::connected() { return false; }
uint16_t bike::watts() { return 0; }
metric bike::pelotonResistance() { return m_pelotonResistance; }
resistance_t bike::pelotonToBikeResistance(int pelotonResistance) { return pelotonResistance; }
resistance_t bike::resistanceFromPowerRequest(uint16_t power) { return power / 10; } // in order to have something
// a replayed workout is not overwritten by the sensors
void bike::cadenceSensor(uint8_t cadence) {
    if (!WorkoutReplay::instance()->running())
        Cadence.setValue(cadence);
}
void bike::powerSensor(uint16_t power) {
    if (!WorkoutReplay::instance()->running())
        m_watt.setValue(power, false);
}

BLUETOOTH_TYPE bike::deviceType() { return BIKE; }

QMap<QString, bluetoothdevice::WorkoutMetric> bike::workoutMetrics() {
    QMap<QString, WorkoutMetric> r = bluetoothdevice::workoutMetrics();
    r.insert(QStringLiteral("pelotonresistance"), {&m_pelotonResistance, metric::RESUME_AVERAGE});
    return r;
}

void bike::clearStats() {

    moving.clear(true);
    elapsed.clear(true);
    Speed.clear(false);
    KCal.clear(true);
    Distance.clear(true);
    Distance1s.clear(true);
    Heart.clear(false);
    m_jouls.clear(true);
    elevationAcc = 0;
    m_watt.clear(false);
    m_rawWatt.clear(false);
    WeightLoss.clear(false);

    RequestedPelotonResistance.clear(false);
    RequestedResistance.clear(false);
    RequestedCadence.clear(false);
    RequestedPower.clear(false);
    m_pelotonResistance.clear(false);
    Cadence.clear(false);
    Resistance.clear(false);
    WattKg.clear(false);
    for(int i=0; i<maxHeartZone(); i++) {
        hrZonesSeconds[i].clear(false);
        hrZonesSeconds[i].setValue(0);
    }    
}

void bike::setPaused(bool p) {

    paused = p;
    moving.setPaused(p);
    elapsed.setPaused(p);
    Speed.setPaused(p);
    KCal.setPaused(p);
    Distance.setPaused(p);
    Distance1s.setPaused(p);
    Heart.setPaused(p);
    m_jouls.setPaused(p);
    m_watt.setPaused(p);
    m_rawWatt.setPaused(p);
    WeightLoss.setPaused(p);
    m_pelotonResistance.setPaused(p);
    Cadence.setPaused(p);
    Resistance.setPaused(p);
    RequestedPelotonResistance.setPaused(p);
    RequestedResistance.setPaused(p);
    RequestedCadence.setPaused(p);
    RequestedPower.setPaused(p);
    WattKg.setPaused(p);
    for(int i=0; i<maxHeartZone(); i++) {
        hrZonesSeconds[i].setPaused(p);
    }    
}

void bike::setLap() {

    moving.setLap(true);
    elapsed.setLap(true);
    Speed.setLap(false);
    KCal.setLap(true);
    Distance.setLap(true);
    Distance1s.setLap(true);
    Heart.setLap(false);
    m_jouls.setLap(true);
    m_watt.setLap(false);
    m_rawWatt.setLap(false);
    WeightLoss.setLap(false);
    WattKg.setLap(false);

    RequestedPelotonResistance.setLap(false);
    RequestedResistance.setLap(false);
    RequestedCadence.setLap(false);
    RequestedPower.setLap(false);
    m_pelotonResistance.setLap(false);
    Cadence.setLap(false);
    Resistance.setLap(false);
    for(int i=0; i<maxHeartZone(); i++) {
        hrZonesSeconds[i].setLap(false);
    }    
}

int bike::metricValueForSetting(const QString &setting) {
    if (!setting.compare(QStringLiteral("Heart Rate"))) {
        return qRound(currentHeart().value());
    } else if (!setting.compare(QStringLiteral("Speed"))) {

        return qRound(currentSpeed().value());
    } else if (!setting.compare(QStringLiteral("Inclination"))) {

        return 0;
    } else if (!setting.compare(QStringLiteral("Cadence"))) {

        return qRound(Cadence.value());
    } else if (!setting.compare(QStringLiteral("Elevation"))) {

        return qRound(elevationGain().value());
    } else if (!setting.compare(QStringLiteral("Calories"))) {

        return qRound(calories().value());
    } else if (!setting.compare(QStringLiteral("Odometer"))) {

        return qRound(odometer());
    } else if (!setting.compare(QStringLiteral("Pace"))) {

        return currentPace().second();
    } else if (!setting.compare(QStringLiteral("Resistance"))) {

        return qRound(Resistance.value());
    } else if (!setting.compare(QStringLiteral("Watt"))) {

        return qRound(wattsMetric().value());
    } else if (!setting.compare(QStringLiteral("Weight Loss"))) {

        return qRound(weightLoss());
    } else if (!setting.compare(QStringLiteral("AVG Watt"))) {

        return qRound(wattsMetric().average());
    } else if (!setting.compare(QStringLiteral("FTP"))) {

        return 0;
    } else if (!setting.compare(QStringLiteral("Fan"))) {

        return FanSpeed;
    } else if (!setting.compare(QStringLiteral("Jouls"))) {

        return qRound(jouls().value());
    } else if (!setting.compare(QStringLiteral("Lap Elapsed"))) {

        return lapElapsedTime().second();
    } else if (!setting.compare(QStringLiteral("Elapsed"))) {

        return qRound(elapsed.value());
    } else if (!setting.compare(QStringLiteral("Moving Time"))) {

        return movingTime().second();
    } else if (!setting.compare(QStringLiteral("Peloton Offset"))) {

        return 0;
    } else if (!setting.compare(QStringLiteral("Peloton Resistance"))) {

        return qRound(pelotonResistance().value());
    } else if (!setting.compare(QStringLiteral("Date Time"))) {

        return 0;
    } else if (!setting.compare(QStringLiteral("Target Resistance"))) {

        return qRound(RequestedResistance.value());
    } else if (!setting.compare(QStringLiteral("Target Peloton Resistance"))) {

        return qRound(RequestedPelotonResistance.value());
    } else if (!setting.compare(QStringLiteral("Target Power"))) {

        return qRound(RequestedPower.value());
    } else if (!setting.compare(QStringLiteral("Gear"))) {

        return qRound(gears());
    } else if (!setting.compare(QStringLiteral("Watt/Kg"))) {
        return qRound(wattKg().value());
    } else if (!setting.compare(QStringLiteral("Target Cadence"))) {
        return qRound(RequestedCadence.value());
    }
    return qRound(currentHeart().value());
}

uint8_t bike::metrics_override_heartrate() {

    QSettings settings;
    QString setting =
        settings.value(QZSettings::peloton_heartrate_metric, QZSettings::default_peloton_heartrate_metric).toString();
    return static_cast<uint8_t>(qBound(0, metricValueForSetting(setting), 255));
}

bool bike::inclinationAvailableByHardware() { return false; }

bool bike::inclinationAvailableBySoftware() { return false; }

uint16_t bike::wattFromHR(bool useSpeedAndCadence) {
    QSettings settings;
    double watt = 0;
    if (currentCadence().value() == 0 && useSpeedAndCadence == true) {
        return 0;
    }
    if (Heart.value() > 0) {
        int avgP = ((settings.value(QZSettings::power_hr_pwr1, QZSettings::default_power_hr_pwr1).toDouble() *
                     settings.value(QZSettings::power_hr_hr2, QZSettings::default_power_hr_hr2).toDouble()) -
                    (settings.value(QZSettings::power_hr_pwr2, QZSettings::default_power_hr_pwr2).toDouble() *
                     settings.value(QZSettings::power_hr_hr1, QZSettings::default_power_hr_hr1).toDouble())) /
                       (settings.value(QZSettings::power_hr_hr2, QZSettings::default_power_hr_hr2).toDouble() -
                        settings.value(QZSettings::power_hr_hr1, QZSettings::default_power_hr_hr1).toDouble()) +
                   (Heart.value() *
                    ((settings.value(QZSettings::power_hr_pwr1, QZSettings::default_power_hr_pwr1).toDouble() -
                      settings.value(QZSettings::power_hr_pwr2, QZSettings::default_power_hr_pwr2).toDouble()) /
                     (settings.value(QZSettings::power_hr_hr1, QZSettings::default_power_hr_hr1).toDouble() -
                      settings.value(QZSettings::power_hr_hr2, QZSettings::default_power_hr_hr2).toDouble())));
        if (Speed.value() > 0 || useSpeedAndCadence == false) {
            if (avgP < 50) {
                avgP = 50;
            }
            watt = avgP;
        } else {
            watt = 0;
        }
    } else {
        watt = currentCadence().value() * 1.2; // random value cloned from Zwift when HR is not available
    }
    return watt;
}

double bike::gearsZwiftRatio() {
    if(m_gears <= 0)
        return 0.65;
    else if(m_gears > 24)
        return 6;
    switch((int)m_gears) {
        case 1:
            return 0.75;
        case 2:
            return 0.87;
        case 3:
            return 0.99;
        case 4:
            return 1.11;
        case 5:
            return 1.23;
        case 6:
            return 1.38;
        case 7:
            return 1.53;
        case 8:
            return 1.68;
        case 9:
            return 1.86;
        case 10:
            return 2.04;
        case 11:
            return 2.22;
        case 12:
            return 2.40;
        case 13:
            return 2.61;
        case 14:
            return 2.82;
        case 15:
            return 3.03;
        case 16:
            return 3.24;
        case 17:
            return 3.49;
        case 18:
            return 3.74;
        case 19:
            return 3.99;
        case 20:
            return 4.24;
        case 21:
            return 4.54;
        case 22:
            return 4.84;
        case 23:
            return 5.14;
        case 24:
            return 5.49;
    }
    return 1;
}

static double slopeMassKg(const QSettings &settings) {
    const double riderWeight = settings.value(QZSettings::weight, QZSettings::default_weight).toDouble();
    const double bikeWeight = settings.value(QZSettings::bike_weight, QZSettings::default_bike_weight).toDouble();
    const double totalMass = riderWeight + bikeWeight;
    return std::isfinite(totalMass) && totalMass >= 1.0 ? totalMass : 85.0;
}

// Sim mode support: Physics-based power calculation from slope gradient
double bike::computeSlopeTargetPower(double gradePercent, double speedKmh) {
    QSettings settings;
    const double totalMass = slopeMassKg(settings);
    const double rollingCoeff = settings.value(QZSettings::rolling_resistance, QZSettings::default_rolling_resistance).toDouble();

    double speedMs = speedKmh / 3.6; // convert km/h to m/s
    if (!std::isfinite(speedMs) || speedMs < 0.0) {
        speedMs = 0.0;
    }

    // Calculate slope angle components
    const double slope = gradePercent / 100.0;
    const double denom = std::sqrt(1.0 + slope * slope);
    const double sinTheta = (denom > 0.0) ? (slope / denom) : 0.0;
    const double cosTheta = (denom > 0.0) ? (1.0 / denom) : 1.0;

    const double g = 9.80665; // m/s² - gravitational acceleration

    // 1. Gravitational resistance (climbing/descending)
    double powerGravity = totalMass * g * speedMs * sinTheta;

    // 2. Rolling resistance
    double powerRolling = totalMass * g * rollingCoeff * speedMs * cosTheta;

    // 3. Aerodynamic resistance
    const double airDensity = 1.204;      // kg/m³ at 20°C
    const double dragCoefficient = 0.4;   // Cd - typical cycling position
    const double frontalArea = 1.0;       // m² - approximate frontal area
    double cda = dragCoefficient * frontalArea;
    double powerAerodynamic = 0.5 * airDensity * cda * std::pow(std::max(0.0, speedMs), 3);

    // Total power required
    double totalPower = powerGravity + powerRolling + powerAerodynamic;
    if (!std::isfinite(totalPower)) {
        totalPower = 0.0;
    }
    if (totalPower < 0.0) {
        totalPower = 0.0;
    }

    qDebug() << "computeSlopeTargetPower grade%:" << gradePercent
             << "speedKmh:" << speedKmh
             << "powerGravity:" << powerGravity
             << "powerRolling:" << powerRolling
             << "powerAero:" << powerAerodynamic
             << "total:" << totalPower;

    return totalPower;
}

// Helper: get current speed for slope calculations with fallback to cadence-based estimation
double bike::getCurrentSpeedForSlope() {
    double speedKmh = Speed.value();
    if (!std::isfinite(speedKmh) || speedKmh < 0.0) {
        speedKmh = 0.0;
    }

    // If speed is very low, estimate from cadence
    if (speedKmh < 5.0) {
        double cadence = Cadence.value();
        if (std::isfinite(cadence) && cadence > 0.0) {
            // Rough approximation: 90 RPM ≈ 27 km/h
            speedKmh = std::max(0.5, cadence * 0.3);
        }
    }

    return speedKmh;
}

double bike::kettlerLocalSlopeTarget(double gradePercent, double rpm, double gearModifier) {
    constexpr double referenceRpm = 80.0;
    constexpr double climbingRolloutMeters = 2.10; // 700c wheel and a 1:1 climbing gear
    constexpr double gearStepRatio = 1.06;
    QSettings settings;

    // Calibrate the flat-road torque to the existing model at 24 km/h and 80 rpm.
    // The reference speeds only set the torque curve. Neither drives the speed metric.
    const double flatHeadroom = std::max(1.0, computeSlopeTargetPower(0.0, 24.0) - kettlerMinimumPower);
    const double slope = gradePercent / 100.0;
    const double hillWatts = slopeMassKg(settings) * 9.80665 * (slope / std::hypot(1.0, slope)) *
                            climbingRolloutMeters * referenceRpm / 60.0;
    // Near flat, grade has the physical slope of the 1:1 gear. Progressively ease the
    // change on steep grades relative to the flat torque and keep headroom on descents.
    const double gradeLoad = hillWatts / (flatHeadroom + std::abs(hillWatts));

    const bool indexedGears = settings.value(QZSettings::gears_zwift_ratio, QZSettings::default_gears_zwift_ratio).toBool() ||
        settings.value(QZSettings::gears_custom_table_enabled, QZSettings::default_gears_custom_table_enabled).toBool();
    const double neutral = indexedGears ? gearsModifier(12.0) : 0.0;
    const double shift = std::isfinite(gearModifier) ? qBound(-12.0, gearModifier - neutral, 12.0) : 0.0;
    const double cadenceScale = std::min(rpm, 90.0) / referenceRpm;
    const double offset = settings.value(QZSettings::bike_power_offset, QZSettings::default_bike_power_offset).toInt();
    return kettlerMinimumPower + flatHeadroom * (1.0 + gradeLoad) * std::pow(gearStepRatio, shift) *
           cadenceScale + offset;
}

// metric::lastChanged advances on every sample, even at constant RPM.
// The sequence fence rejects readings retained from a previous connection.
bool bike::freshSlopeCadence(quint64 sequence, quint64 baseline, qint64 ageMs) {
    return sequence != baseline && ageMs >= 0 && ageMs < 2000;
}

// Limit increases to 10 W/s, never banking more than one second.
// Repeated grade callbacks (including forced updates) share the same budget.
int bike::limitSlopeRise(int watts, int previous, qint64 elapsedMs) {
    if (previous <= 0)
        return std::min(watts, kettlerMinimumPower);
    return std::min(watts, previous + int(qBound<qint64>(0, elapsedMs, 1000) / 100));
}

// Update power target based on current slope and speed
void bike::updateSlopeTargetPower(bool force) {
    qDebug() << "updateSlopeTargetPower called - force:" << force
             << "autoRes:" << autoResistance()
             << "slopeEnabled:" << m_slopeControlEnabled
             << "currentGrade:" << m_currentSlopePercent;

    if (!autoResistance()) {
        qDebug() << "updateSlopeTargetPower skipped: auto resistance disabled";
        return;
    }

    if (!m_slopeControlEnabled && !force) {
        qDebug() << "updateSlopeTargetPower skipped: slope control inactive";
        return;
    }

    // Keep existing grade-based gears for other drivers. For selected FTMS
    // bikes apply gears once, to the resulting target power instead.
    const double gearModifier = applyGearModifier() ? gearsModifier() : 0.0;
    const bool scalePower = slopeGearsScalePower();
    const double grade = m_currentSlopePercent + (scalePower ? 0.0 : gearModifier / 2.0);

    const bool cadenceDriven = cadenceDrivenSlope();
    const double rpm = cadenceDriven ? Cadence.value() : 0.0;
    const bool releaseLoad = cadenceDriven &&
        (isPaused() || requestStop != -1 || !std::isfinite(grade) || !std::isfinite(rpm) || rpm <= 0.0 ||
         !freshSlopeCadence(Cadence.updateSequence(), slopeCadenceBaseline,
                            Cadence.lastChanged().msecsTo(QZClock::currentDateTimeUtc())));

    int powerValue;
    if (cadenceDriven) {
        // Limit the actual FTMS command, including the configured fixed power offset.
        // ERG feedback compensation would put measured power back into the load loop.
        const int desired = releaseLoad ? 0 : qRound(qBound(double(kettlerMinimumPower),
            kettlerLocalSlopeTarget(grade, rpm, gearModifier), 2000.0));
        powerValue = limitSlopeRise(desired, m_lastSlopeTargetPower,
                                    m_lastSlopeTargetPower >= 0 ? slopeRiseClock.elapsed() : 0);
        if (!force && powerValue == m_lastSlopeTargetPower)
            return;
    } else {
        double targetPower = computeSlopeTargetPower(grade, getCurrentSpeedForSlope());
        if (scalePower) {
            // A step changes the physics target by 2%; keep extreme gear values finite and non-negative.
            const double factor = qBound(0.0, 1.0 + gearModifier * 0.02, 2.0);
            targetPower *= factor;
        }
        powerValue = qBound(0, static_cast<int>(std::round(targetPower)), 2000);
    }

    // Do not defer a transition to zero even from a 1 or 2 W target.
    if (!force && !(releaseLoad && m_lastSlopeTargetPower != 0)) {
        if (!m_slopePowerTimer.isValid()) {
            m_slopePowerTimer.start();
        }
        const bool recentTarget = m_lastSlopeTargetPower >= 0 &&
            (cadenceDriven ? slopeRiseClock.elapsed() : m_slopePowerTimer.elapsed()) < 500;
        if (recentTarget &&
            std::abs(powerValue - m_lastSlopeTargetPower) < 3) {
            qDebug() << "updateSlopeTargetPower skipped: within hysteresis"
                     << powerValue << "vs" << m_lastSlopeTargetPower;
            return;
        }
    }

    if (cadenceDriven && powerValue != m_lastSlopeTargetPower)
        slopeRiseClock.start();

    // Apply power change
    m_lastSlopeTargetPower = powerValue;
    m_slopePowerTimer.restart();
    if (cadenceDriven) {
        RequestedPower = powerValue;
        requestPower = powerValue;
        return;
    }
    m_slopePowerChangeInProgress = true;

    qDebug() << "updateSlopeTargetPower -> changePower:" << powerValue;
    changePower(powerValue);

    m_slopePowerChangeInProgress = false;
}
