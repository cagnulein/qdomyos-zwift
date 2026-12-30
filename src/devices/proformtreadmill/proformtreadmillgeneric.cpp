// SPDX-License-Identifier: GPL-3.0-or-later
#include "proformtreadmill.h"
#include "homeform.h"
#include <QSettings>
#include <algorithm>

using namespace FitProProtocol;
namespace {
QByteArray qbytes(const Bytes &b) { return QByteArray(reinterpret_cast<const char *>(b.data()), int(b.size())); }
Bytes bytes(const QByteArray &b) { return Bytes(b.begin(), b.end()); }
bool stoppedMode(int mode) { return mode==1 || mode==4; }
}
void proformtreadmill::genericClearRequests() {
    requestSpeed=-1; requestInclination=-100; requestStart=requestStop=requestPause=-1;
}
void proformtreadmill::genericReset() {
    genericFailed=genericReady=genericArmed=genericOwned=genericStartPending=false;
    genericStopping=genericPausing=genericAwaitRunning=genericArmPartial=false;
    genericReducedTelemetry=genericReducedPulse=genericReducedControl=genericAwaitChange=false;
    genericLegacyArm=false;
    genericExpectedSetpoints.clear();
    genericWorkoutMode=0; genericActualSpeed=genericTargetSpeed=0;
    genericMinSpeed=genericMaxSpeed=genericMinGrade=genericMaxGrade=0;
    genericPending=genericNext=GenericStep::None;
    genericDeadline.invalidate(); genericMotionDeadline.invalidate();
    genericWrites.clear(); genericReply.clear(); genericAssembler.reset();
    genericDeviceInfo.clear(); genericSystemInfo.clear(); genericVersionInfo.clear(); genericUnlock.clear();
    genericClearRequests(); initDone=false;
    lastRefreshCharacteristicChanged=QDateTime::currentDateTime();
}
void proformtreadmill::genericFail(const QString &reason) {
    if (genericFailed) return;
    emit debug(QStringLiteral("FitPro generic FAILED: ")+reason);
    genericFailed=true; genericReady=initDone=false;
    genericAwaitChange=false; genericExpectedSetpoints.clear();
    genericPending=genericNext=GenericStep::None;
    genericWrites.clear(); genericReply.clear(); genericAssembler.reset();
    genericClearRequests();
    // A timed-out motor command might have reached the console. Never retry,
    // switch protocols, or claim that communication failure stopped the belt.
    if (homeform::singleton()) homeform::singleton()->setToastUntilTapped(
        tr("FitPro generic communication failed. Use the treadmill's physical STOP button."));
}
void proformtreadmill::genericSend(GenericStep step, uint8_t device, uint8_t opcode, const Bytes &content) {
    if (genericFailed || genericPending!=GenericStep::None) return;
    genericWrites=encode(command(device,opcode,content));
    if (genericWrites.empty()) { genericFail(QStringLiteral("invalid outgoing frame")); return; }
    genericPending=step; genericExpectedOpcode=opcode; genericWriteIndex=0;
    genericReply.clear(); genericAssembler.reset(); genericDeadline.start();
    genericSendNextChunk();
}
void proformtreadmill::genericSendNextChunk() {
    if (genericFailed || genericPending==GenericStep::None || genericWriteIndex>=genericWrites.size()) return;
    if (!gattCommunicationChannelService || !gattWriteCharacteristic.isValid()) {
        genericFail(QStringLiteral("write characteristic unavailable")); return;
    }
    const QByteArray chunk=qbytes(genericWrites[genericWriteIndex]);
    emit debug(QStringLiteral("FitPro >> ")+chunk.toHex(' '));
    gattCommunicationChannelService->writeCharacteristic(gattWriteCharacteristic,chunk,QLowEnergyService::WriteWithResponse);
}
void proformtreadmill::genericWritten(const QByteArray &value) {
    if (genericFailed || genericPending==GenericStep::None || genericWriteIndex>=genericWrites.size()) return;
    if (value!=qbytes(genericWrites[genericWriteIndex])) { genericFail(QStringLiteral("unexpected BLE write acknowledgement")); return; }
    ++genericWriteIndex; genericSendNextChunk();
}
void proformtreadmill::genericNotification(const QByteArray &value) {
    if (genericFailed || genericPending==GenericStep::None) return;
    emit debug(QStringLiteral("FitPro << ")+value.toHex(' '));
    Bytes frame=genericAssembler.append(bytes(value));
    // A timed-out optional pulse probe may return after the core poll starts.
    // Its longer successful reply must never be treated as the core layout.
    if (genericPending==GenericStep::Poll && genericReducedTelemetry && !genericReducedPulse &&
        !genericReady && frame.size()==16 && successfulReply(frame,2,5)) return;
    if (!frame.empty() && genericWriteIndex+1>=genericWrites.size() &&
        frame[0]==4 && frame[2]==genericExpectedOpcode && genericReply.empty()) genericReply=frame;
}
void proformtreadmill::genericWriteFields(GenericStep step, const Fields &fields) {
    // Never attempt the absent 108 field, including during release.
    if (genericLegacyArm && fields.count(108)) {
        genericFail(QStringLiteral("legacy console does not advertise field 108")); return;
    }
    const Bytes content=writeFields(fields);
    if (content.empty()) { genericFail(QStringLiteral("invalid field write")); return; }
    genericSend(step,4,2,content);
}
FieldIds proformtreadmill::genericPollFields() const {
    if (!genericReducedTelemetry) return telemetryFields();
    return genericReducedPulse ? reducedPulseTelemetryFields() : requiredTelemetryFields();
}
bool proformtreadmill::genericRetryWithoutPulse(GenericStep step) {
    if (step!=GenericStep::Poll || !genericReducedTelemetry || !genericReducedPulse || genericReady) return false;
    genericReducedPulse=false;
    emit debug(QStringLiteral("FitPro optional pulse query unavailable; retaining essential telemetry"));
    genericNext=GenericStep::Poll;
    return true;
}
bool proformtreadmill::genericControlIdle() const {
    return genericReducedControl ? reducedControlIdle(genericWorkoutMode,genericTargetSpeed,genericActualSpeed)
                                 : stoppedMode(genericWorkoutMode)&&genericActualSpeed==0;
}
bool proformtreadmill::genericSpeedAllowed(double speed) const {
    QSettings s;
    const double userMin=s.value(QZSettings::treadmill_speed_min,QZSettings::default_treadmill_speed_min).toDouble();
    const double userMax=s.value(QZSettings::treadmill_speed_max,QZSettings::default_treadmill_speed_max).toDouble();
    if (!std::isfinite(userMin) || !std::isfinite(userMax)) return false;
    const double lo=std::max(genericMinSpeed,userMin);
    const double hi=std::min(std::min(genericMaxSpeed,22.0),userMax);
    return speed>0 && within(speed,lo,hi);
}
bool proformtreadmill::genericGradeAllowed(double grade) const {
    QSettings s;
    const double userMin=s.value(QZSettings::treadmill_incline_min,QZSettings::default_treadmill_incline_min).toDouble();
    const double userMax=s.value(QZSettings::treadmill_incline_max,QZSettings::default_treadmill_incline_max).toDouble();
    if (!std::isfinite(userMin) || !std::isfinite(userMax)) return false;
    const double lo=std::max(std::max(genericMinGrade,-3.0),userMin);
    const double hi=std::min(std::min(genericMaxGrade,15.0),userMax);
    return within(grade,lo,hi);
}
void proformtreadmill::genericStartBelt() {
    QSettings s;
    const double speed=std::max(std::max(genericMinSpeed,1.0),s.value(QZSettings::treadmill_speed_min,QZSettings::default_treadmill_speed_min).toDouble());
    genericStartPending=false; requestSpeed=-1; requestInclination=-100;
    if (!genericSpeedAllowed(speed) || speed>2.0 || !genericGradeAllowed(0.0)) {
        genericFail(QStringLiteral("safe initial speed/incline unavailable")); return;
    }
    if (genericReducedControl) genericExpectedSetpoints={{0,wireHundredths(speed)},{1,0}};
    genericWriteFields(GenericStep::Start,{{0,wireHundredths(speed)},{1,0},{12,2}});
}
void proformtreadmill::genericHandleReply(GenericStep step,const Bytes &frame) {
    if (!successfulReply(frame,genericExpectedOpcode,5)) {
        if (genericRetryWithoutPulse(step)) return;
        // A complete, explicit rejection during legacy preparation happened
        // before any motion command. Do not retry or continue arming; retain
        // the verified read-only polling path for the rest of this connection.
        if (genericLegacyArm && step==GenericStep::ArmLockout &&
            !genericOwned && explicitFieldWriteRejected(frame)) {
            genericReducedControl=genericLegacyArm=genericArmed=genericArmPartial=genericStartPending=false;
            genericClearRequests();
            emit debug(QStringLiteral("FitPro legacy arming field 95 rejected; retaining read-only telemetry"));
            if (homeform::singleton()) homeform::singleton()->setToastUntilTapped(
                tr("FitPro remote control rejected. Use the treadmill console."));
            genericNext=GenericStep::Poll; return;
        }
        genericFail(QStringLiteral("console rejected command 0x%1 status %2").arg(int(genericExpectedOpcode),2,16,QLatin1Char('0')).arg(int(frame[3]))); return;
    }
    // Read and write share opcode 02. A delayed telemetry frame cannot
    // satisfy a write acknowledgement (captured successful write is 04 05 02 02 0d).
    if (genericExpectedOpcode == 2 && step != GenericStep::Limits && step != GenericStep::RequiredLimits && step != GenericStep::Poll && frame.size() != 5) {
        genericFail(QStringLiteral("unexpected write response length")); return;
    }
    Fields v;
    switch(step) {
    case GenericStep::DeviceInfo: genericDeviceInfo=frame; genericNext=GenericStep::SupportedDevices; return;
    case GenericStep::SupportedDevices: genericNext=GenericStep::SupportedCommands; return;
    case GenericStep::SupportedCommands: genericNext=GenericStep::SystemInfo; return;
    case GenericStep::SystemInfo: genericSystemInfo=frame; genericNext=GenericStep::VersionInfo; return;
    case GenericStep::VersionInfo:
        genericVersionInfo=frame; genericUnlock=computeUnlock(genericDeviceInfo,genericSystemInfo,genericVersionInfo);
        if (genericUnlock.empty()) { genericFail(QStringLiteral("invalid discovery")); return; }
        genericNext=GenericStep::Limits; return;
    case GenericStep::Limits:
    case GenericStep::RequiredLimits:
        if (!decodeFields(frame,step == GenericStep::Limits ? limitFields() : requiredLimitFields(),v)) {
            if (step == GenericStep::Limits) {
                // A valid success frame can contain differently sized optional
                // fields on older consoles. Do not guess offsets or limits.
                emit debug(QStringLiteral("FitPro extended limits layout mismatch; retrying required limits only"));
                genericNext=GenericStep::RequiredLimits; return;
            }
            genericFail(QStringLiteral("invalid required limits reply")); return;
        }
        genericMinGrade=signedHundredths(v.at(28)); genericMaxGrade=signedHundredths(v.at(27));
        genericMinSpeed=v.at(31)/100.0; genericMaxSpeed=v.at(30)/100.0;
        if (genericMaxSpeed<=0 || genericMinSpeed>genericMaxSpeed || genericMinGrade>genericMaxGrade) {
            genericFail(QStringLiteral("invalid machine limits")); return;
        }
        emit debug(QStringLiteral("FitPro limits speed %1..%2 incline %3..%4").arg(genericMinSpeed).arg(genericMaxSpeed).arg(genericMinGrade).arg(genericMaxGrade));
        genericNext=GenericStep::SerialNumber; return;
    case GenericStep::SerialNumber: genericNext=GenericStep::Poll; return;
    case GenericStep::Poll: {
        if (!decodeFields(frame,genericPollFields(),v)) {
            if (genericRetryWithoutPulse(step)) return;
            // Only negotiate a different layout before the first valid poll,
            // never after arming or during a workout controlled by QZ.
            if (!genericReady && !genericReducedTelemetry) {
                genericReducedTelemetry=genericReducedPulse=true;
                genericClearRequests();
                emit debug(QStringLiteral("FitPro extended telemetry layout mismatch; probing reduced telemetry with optional pulse"));
                genericNext=GenericStep::Poll; return;
            }
            genericFail(QStringLiteral("invalid telemetry reply")); return;
        }
        const int mode=int(v.at(12));
        const double target=v.at(0)/100.0, incline=signedHundredths(v.at(1));
        genericActualSpeed=v.at(16)/100.0;
        if (target>genericMaxSpeed || genericActualSpeed>genericMaxSpeed || incline<genericMinGrade || incline>genericMaxGrade) {
            genericFail(QStringLiteral("telemetry outside machine limits")); return;
        }
        genericWorkoutMode=mode;
        genericTargetSpeed=target;
        // Keep the previous belt-speed estimate for distance/cadence.
        // Dashboard and relative speed buttons must instead follow the console
        // setpoint while running. Actual feedback remains independent for safety.
        const double speed=genericActualSpeed>0 ? genericActualSpeed : ((mode==2||mode==10||mode==11||mode==13)?target:0);
        QSettings settings;
        const double weight=settings.value(QZSettings::weight,QZSettings::default_weight).toDouble();
        const QDateTime now=QDateTime::currentDateTime();
        const qint64 dt=lastRefreshCharacteristicChanged.msecsTo(now);
        Speed=dashboardSpeed(mode,target,genericActualSpeed); Inclination=incline;
        if (genericReady && dt>0 && dt<=5000) {
            Distance+=speed*dt/3600000.0;
            if (watts(weight)) KCal+=((0.048*watts(weight)+1.19)*weight*3.5/200.0)*dt/60000.0;
        }
        lastRefreshCharacteristicChanged=now;
        const auto pulseField=v.find(10);
        const uint32_t pulse=pulseField==v.end() ? 0u : (pulseField->second&255u);
        // Share the normal HR routing (selected belt, Ignore built-in HR,
        // recent device samples and external sources) with other drivers.
        updateHeartFromDeviceOrExternal(pulse<=240 ? pulse : 0u);
        // An external cadence sensor wins over the estimate while its last value is recent, as in the other profiles.
        const bool sensorCadenceRecent=lastCadenceSensorMs>0 && QDateTime::currentMSecsSinceEpoch()-lastCadenceSensorMs<3000;
        if (!cadenceFromAppleWatch() && !sensorCadenceRecent && speed>0 && settings.value(QZSettings::power_sensor_name,QZSettings::default_power_sensor_name).toString().startsWith(QStringLiteral("Disabled"))) {
            const double cadence=calculateCadenceFromSpeed(speed);
            if (cadence>0) { evaluateStepCount(); Cadence=cadence; }
        }
        if (!genericReady) {
            genericClearRequests(); genericReady=initDone=true;
            // A 95-only preparation is already used by the legacy Z1300i
            // and L6.0S drivers. Restrict its experimental use to the exact
            // captured Power 545i fingerprint, not arbitrary absent fields.
            genericLegacyArm=genericReducedTelemetry &&
                power545iControlCandidate(genericDeviceInfo,genericVersionInfo,genericMinSpeed,genericMaxSpeed,
                                          genericMinGrade,genericMaxGrade) &&
                advertisedArmingSequence(genericDeviceInfo)==ArmingSequence::LockoutOnly;
            genericReducedControl=genericLegacyArm;
            if (genericReducedControl)
                emit debug(QStringLiteral("FitPro generic reduced telemetry ready (experimental 545i field 95 arming; field 108 absent; actual belt motion unverified)"));
            else
                emit debug(genericReducedTelemetry ? QStringLiteral("FitPro generic reduced telemetry ready (read-only)")
                                                   : QStringLiteral("FitPro generic telemetry ready"));
            emit connectedAndDiscovered();
        }
        if (genericReducedControl) {
            const bool running=reducedControlRunning(mode,target);
            const bool consoleAtZero=target==0 && genericActualSpeed==0;
            if (genericAwaitRunning && running && setpointsMatch(genericExpectedSetpoints,v)) {
                genericAwaitRunning=false; genericExpectedSetpoints.clear(); emit tapeStarted();
                emit debug(QStringLiteral("FitPro start setpoint confirmed by console (not belt motion)"));
            }
            if (genericAwaitChange && running && setpointsMatch(genericExpectedSetpoints,v)) {
                genericAwaitChange=false; genericExpectedSetpoints.clear();
                emit debug(QStringLiteral("FitPro change setpoint confirmed by console"));
            }
            if ((genericStopping && (stoppedMode(mode)||mode==3) && consoleAtZero) ||
                (genericPausing && mode==3 && consoleAtZero)) {
                genericStopping=genericPausing=genericOwned=false;
                genericAwaitChange=false; genericExpectedSetpoints.clear();
                emit debug(QStringLiteral("FitPro console reports zero setpoint and stopped/paused state; verify physical stop"));
            }
            // A physical STOP or unexpected mode revokes ownership. Never
            // resume from mode 3 on this firmware; require physical idle.
            if (genericOwned && !genericAwaitRunning && !genericStopping && !genericPausing && !running) {
                genericOwned=genericAwaitChange=false;
                genericExpectedSetpoints.clear(); genericClearRequests();
            }
        } else {
            if (genericAwaitRunning && mode==2) { genericAwaitRunning=false; emit tapeStarted(); }
            if (genericStopping && stoppedMode(mode) && genericActualSpeed==0) { genericStopping=false; genericOwned=false; }
            if (genericPausing && mode==3 && genericActualSpeed==0) genericPausing=false;
            if (genericOwned && !genericAwaitRunning && !genericStopping && stoppedMode(mode)) {
                genericOwned=false; genericClearRequests();
            }
        }
        if ((genericAwaitRunning||genericStopping||genericPausing||genericAwaitChange) &&
            genericMotionDeadline.isValid() && genericMotionDeadline.elapsed()>10000) {
            genericFail(QStringLiteral("requested workout state/setpoint not confirmed")); return;
        }
        return;
    }
    case GenericStep::Unlock:
        genericNext=genericLegacyArm ? GenericStep::ArmLockout : GenericStep::ArmStart; return;
    case GenericStep::ArmStart: genericArmPartial=true; genericNext=GenericStep::ArmLockout; return;
    case GenericStep::ArmLockout: genericArmPartial=false; genericArmed=true; genericNext=GenericStep::Poll; return;
    case GenericStep::ToIdle: genericNext=GenericStep::Poll; return;
    case GenericStep::Change:
        if (genericReducedControl) { genericAwaitChange=true; genericMotionDeadline.start(); }
        genericNext=GenericStep::Poll; return;
    case GenericStep::Start: genericOwned=true; genericAwaitRunning=true; genericMotionDeadline.start(); genericNext=GenericStep::Poll; return;
    case GenericStep::Stop: genericAwaitRunning=genericPausing=false; genericStopping=true; genericMotionDeadline.start(); genericNext=GenericStep::Poll; return;
    case GenericStep::Pause: genericAwaitRunning=false; genericPausing=true; genericMotionDeadline.start(); genericNext=GenericStep::Poll; return;
    case GenericStep::Release: genericArmed=genericArmPartial=false; genericNext=GenericStep::Poll; return;
    case GenericStep::None: return;
    }
}
void proformtreadmill::genericUpdate() {
    if (!m_control || m_control->state()!=QLowEnergyController::DiscoveredState || genericFailed) return;
    if (genericPending!=GenericStep::None) {
        if (!genericReply.empty() && genericWriteIndex==genericWrites.size()) {
            const GenericStep step=genericPending; const Bytes reply=genericReply;
            genericPending=GenericStep::None; genericReply.clear(); genericWrites.clear();
            genericHandleReply(step,reply);
        } else if (genericDeadline.elapsed()>5000) {
            // Only a fully acknowledged READ probe may be abandoned. Never
            // retry an unacknowledged BLE write or a motor/control transaction.
            if (genericWriteIndex==genericWrites.size() && genericRetryWithoutPulse(genericPending)) {
                genericPending=GenericStep::None; genericWrites.clear();
                genericReply.clear(); genericAssembler.reset();
            } else genericFail(QStringLiteral("transaction timeout"));
        }
        return;
    }
    // Unknown reduced-layout consoles remain read-only. Negotiate pulse
    // before initialization; only the captured firmware may enter control.
    if (genericReducedTelemetry && !genericReducedControl) {
        genericClearRequests();
        if (genericReady) {
            QSettings settings;
            update_metrics(true,watts(settings.value(QZSettings::weight,QZSettings::default_weight).toDouble()));
        }
        genericNext=GenericStep::None;
        genericSend(GenericStep::Poll,4,2,readFields(genericPollFields()));
        return;
    }
    if (genericReady) {
        QSettings settings;
        update_metrics(true,watts(settings.value(QZSettings::weight,QZSettings::default_weight).toDouble()));
        if (requestStop!=-1 || requestPause!=-1 || requestSpeed==0) {
            const bool pause=requestPause!=-1 && requestSpeed!=0;
            genericStartPending=false; genericClearRequests();
            if (genericOwned) {
                genericAwaitChange=false; genericExpectedSetpoints.clear();
                genericNext=GenericStep::None;
                genericWriteFields(pause?GenericStep::Pause:GenericStep::Stop,{{12,pause?3u:4u}}); return;
            }
            if (genericNext==GenericStep::ArmStart || genericNext==GenericStep::ArmLockout || genericNext==GenericStep::ToIdle)
                genericNext=GenericStep::Poll;
        }
    } else genericClearRequests();
    // On the 95-only console there is no 108 release. Clear local
    // authorization after cancel/stop; a subsequent Start must unlock/arm
    // again. Do not invent a console release write.
    if (genericLegacyArm && !genericOwned && !genericStartPending) genericArmed=false;
    const GenericStep next=genericNext; genericNext=GenericStep::None;
    switch(next) {
    case GenericStep::DeviceInfo: genericSend(next,2,0x81); return;
    case GenericStep::SupportedDevices: genericSend(next,4,0x80); return;
    case GenericStep::SupportedCommands: genericSend(next,4,0x88); return;
    case GenericStep::SystemInfo: genericSend(next,2,0x82,{0,0,0}); return;
    case GenericStep::VersionInfo: genericSend(next,2,0x84,{0,0}); return;
    case GenericStep::Limits: genericSend(next,4,2,readFields(limitFields())); return;
    case GenericStep::RequiredLimits: genericSend(next,4,2,readFields(requiredLimitFields())); return;
    case GenericStep::SerialNumber: genericSend(next,2,0x95); return;
    case GenericStep::Poll: genericSend(next,4,2,readFields(genericPollFields())); return;
    case GenericStep::Unlock: genericSend(next,4,0x90,genericUnlock); return;
    case GenericStep::ArmStart: if (genericStartPending) genericWriteFields(next,{{108,1}}); return;
    case GenericStep::ArmLockout: if (genericStartPending) genericWriteFields(next,{{95,0}}); return;
    default: break;
    }
    if (!genericReady) return;
    if (genericStopping||genericPausing||genericAwaitRunning||genericAwaitChange) {
        requestSpeed=-1; requestInclination=-100; requestStart=-1;
        genericSend(GenericStep::Poll,4,2,readFields(genericPollFields())); return;
    }
    // If Stop cancelled arming after the first write, release that partial
    // state before allowing another explicit Start.
    if (genericArmPartial && !genericStartPending && !genericOwned && genericControlIdle()) {
        genericWriteFields(GenericStep::Release,{{108,0}}); return;
    }
    if (requestStart!=-1) {
        requestStart=-1;
        if ((genericControlIdle()&&!genericOwned) ||
            (!genericReducedControl&&genericWorkoutMode==3&&genericOwned&&genericActualSpeed==0)) genericStartPending=true;
    }
    if (genericStartPending) {
        if (!genericArmed) { genericSend(GenericStep::Unlock,4,0x90,genericUnlock); return; }
        if (genericWorkoutMode==4&&genericControlIdle()) { genericWriteFields(GenericStep::ToIdle,{{12,1}}); return; }
        if ((genericWorkoutMode==1&&genericControlIdle()) ||
            (!genericReducedControl&&genericOwned&&genericWorkoutMode==3&&genericActualSpeed==0)) { genericStartBelt(); return; }
        genericStartPending=false;
    }
    if ((genericArmed||genericArmPartial)&&!genericOwned) {
        if (genericLegacyArm) genericArmed=genericArmPartial=false;
        else if (genericControlIdle()) { genericWriteFields(GenericStep::Release,{{108,0}}); return; }
    }
    Fields changes;
    const bool running=genericReducedControl ? reducedControlRunning(genericWorkoutMode,genericTargetSpeed)
                                             : genericWorkoutMode==2;
    if (genericArmed&&genericOwned&&running&&autoResistanceEnable) {
        if (requestSpeed!=-1&&genericSpeedAllowed(requestSpeed)) changes[0]=wireHundredths(requestSpeed);
        if (requestInclination!=-100&&genericGradeAllowed(requestInclination)) changes[1]=wireHundredths(requestInclination);
    }
    requestSpeed=-1; requestInclination=-100;
    if (!changes.empty()) {
        if (genericReducedControl) genericExpectedSetpoints=changes;
        genericWriteFields(GenericStep::Change,changes);
    } else genericSend(GenericStep::Poll,4,2,readFields(genericPollFields()));
}
