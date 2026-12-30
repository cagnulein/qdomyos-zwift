#ifndef DEVICEREGISTRY_H
#define DEVICEREGISTRY_H

#include "bluetoothdevicetype.h"

#include <QBluetoothDeviceInfo>
#include <QBluetoothUuid>
#include <QSettings>
#include <QString>

#include <functional>
#include <vector>

/**
 * @brief Which driver bluetooth::deviceDiscovered() would pick for an advertised device, without connecting
 * anything.
 *
 * The entries mirror the device chain in bluetooth::deviceDiscovered(), in the same order, so the first match
 * is the driver the chain would create. Predicates read only the advertisement (name, services, manufacturer
 * data) and the settings the chain reads; they leave out its connection-state guards (a driver already
 * created, the device filter), so the answer is the one for a fresh search.
 *
 * Drivers the chain creates from settings alone (fake devices, serial/USB, Wi-Fi, ANT+) have no entry.
 *
 * A new Bluetooth device needs its entry here, at the same place in the order as its branch in the chain:
 * BluetoothDeviceTestSuite compares the two for every device's test data and fails when they differ.
 */
class DeviceRegistry {
  public:
    /** @brief What a predicate reads: the device and the settings, read as deviceDiscovered() reads them. */
    struct Context {
        explicit Context(const QBluetoothDeviceInfo &device);
        bool hasService(const QBluetoothUuid &service) const;

        QBluetoothDeviceInfo info;
        QString name;
        QString upperName;
        QSettings settings;

        // Flags the chain derives from the name.
        bool cardiofitRower = false;
        bool isNumericRacerS = false;
        bool isConfiguredFtmsRowerDevice = false;
        bool isIonFitnessBike = false;
        bool isRI009R = false;
        bool isTrxAppGateUsbBikeTC = false;
        bool isDrumFit = false;

        // Settings, with the names of deviceDiscovered()'s locals.
        QString ftmsAccessoryName;
        QString cscName;
        QString speedSensorName;
        QString powerSensorName;
        QString ftms_rower;
        QString ftms_bike;
        QString ftms_treadmill;
        QString ftms_elliptical;
        bool toorx_ftms = false;
        bool toorx_ftms_treadmill = false;
        bool flow_fitness_runner_dtm2000i = false;
        bool toorx_bike = false;
        bool snode_bike = false;
        bool fitplus_bike = false;
        bool fitshow_rower = false;
        bool bh_spada_2 = false;
        bool csc_as_bike = false;
        bool speed_sensor_as_bike = false;
        bool csc_as_treadmill = false;
        bool power_as_bike = false;
        bool power_as_treadmill = false;
        bool hammerRacerS = false;
        bool flywheel_life_fitness_ic8 = false;
        bool life_fitness_ic5 = false;
        bool technogym_bike = false;
        bool pafers_treadmill = false;
        bool pafers_rower = false;
        bool pafers_treadmill_bh_iboxster_plus = false;
        bool gem_module_inclination = false;
        bool iconcept_elliptical = false;
        bool horizon_treadmill_force_ftms = false;
        bool sole_inclination = false;
        bool saris_trainer = false;
        bool iconsole_elliptical = false;
        bool iconsole_rower = false;
        bool trx_route_key = false;
        bool technogym_myrun_treadmill_experimental = false;
    };

    struct Entry {
        /** @brief The driver's class name; empty for a branch that stops the chain without creating a driver. */
        QString id;
        BLUETOOTH_TYPE type;
        std::function<bool(const Context &)> matches;
    };

    /** @brief The entries, in the chain's order. */
    static const std::vector<Entry> &entries();

    /** @brief The entry the chain would pick for this device, or nullptr if it would create no driver. */
    static const Entry *match(const QBluetoothDeviceInfo &device);

    // Rules the chain and the entries share.

    /** @brief Bikes that need FTMS-only subscriptions followed by Request Control and Start. */
    static bool requiresRestrictedFtmsBikeStartup(const QString &advertisedName, bool manuallyEnabled = false);

    /** @brief A KingSmith FTMS treadmill or walking pad, by its advertised name (from the KS Fit app model list). */
    static bool isKingsmithFtmsTreadmill(const QString &advertisedName);

    /** @brief A Kettler RUN treadmill's advertised name: RUN 7, or RUN and two digits, with an optional space. */
    static bool isKettlerRunBleName(const QString &advertisedName);

    /** @brief A Toorx protocol bike chosen in the settings (toorx_bike or one of its models), unless toorx_ftms. */
    static bool toorxBike(const QSettings &settings, bool toorx_ftms);

    /** Distinguish the Cardiofit rowing protocol from the bikes with the same advertised name. */
    static bool isCardiofitRower(const QString &advertisedName, const QSettings &settings);
};

#endif // DEVICEREGISTRY_H
