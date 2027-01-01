#ifndef WHEELCIRCUMFERENCE_H
#define WHEELCIRCUMFERENCE_H

#include <QtCore/qbytearray.h>

#ifndef Q_OS_ANDROID
#include <QtCore/qcoreapplication.h>
#else
#include <QtGui/qguiapplication.h>
#endif
#include <QtCore/qlist.h>
#include <QtCore/qmutex.h>
#include <QtCore/qscopedpointer.h>
#include <QtCore/qtimer.h>

#include <algorithm>
#include <functional>
#include <vector>

#include <QDateTime>
#include <QObject>
#include <QString>
#include <QSettings>
#include <QDebug>
#include <QVariantMap>

#include "qzsettings.h"
#include "rouvygearing.h"

class wheelCircumference : public QObject {

    Q_OBJECT

  public:
    static double gearsToWheelDiameter(double gear) {
        QSettings settings;
        GearTable table;
        if(gear < 1) gear = 1;
        else if(gear > table.maxGears) gear = table.maxGears;
        double original_ratio = ((double)settings.value(QZSettings::gear_crankset_size, QZSettings::default_gear_crankset_size).toDouble()) / ((double)settings.value(QZSettings::gear_cog_size, QZSettings::default_gear_cog_size).toDouble());
        GearTable::GearInfo g = table.getGear((int)gear);
        double current_ratio =  ((double)g.crankset / (double)g.rearCog);
        return (((double)settings.value(QZSettings::gear_circumference, QZSettings::default_gear_circumference).toDouble()) / original_ratio) * ((double)current_ratio);
    }

    static QString gearsInfo(int gear) {
        QSettings settings;
        // Rouvy sequential virtual gearing has 24 positions per profile. The user-defined
        // physical gear table below typically has only 12, and would show 0/0 from gear 13.
        // Keep this presentation lookup separate from the wheel-diameter/resistance logic.
        if (gear >= 1 && gear <= RouvyGearing::GearCount &&
            settings.value(QZSettings::rouvy_compatibility, QZSettings::default_rouvy_compatibility).toBool()) {
            const int profile = settings.value(QZSettings::rouvy_virtual_gearing_profile,
                                               QZSettings::default_rouvy_virtual_gearing_profile).toInt();
            const int protocolRatio = RouvyGearing::ratioForGear(profile, gear);
            if (protocolRatio > 0)
                return QString::number(protocolRatio / 10000.0, 'f', 4);
        }

        GearTable table;
        GearTable::GearInfo g = table.getGear((int)gear);
        return QString::number(g.crankset, 'f' , 0) + "/" + QString::number(g.rearCog, 'f' , 0);
    }

    // The table for the drawing on the Gears tile: rings (the smallest first), cogs (the largest first), count (its last
    // gear) and the teeth of the gear, ring and cog. These two are not there for a gear out of the table, before the first
    // shift for example: the tile keeps its layout then. Empty with the Rouvy gearing, and when a number of the table cannot
    // be teeth: the Reality Bender preset is ratios x 100, up to 549/100
    static QVariantMap gearsDrive(int gear) {
        QSettings settings;
        if (settings.value(QZSettings::rouvy_compatibility, QZSettings::default_rouvy_compatibility).toBool())
            return QVariantMap();
        const int mostRingTeeth = 80, mostCogTeeth = 60;
        const GearTable table;
        QList<int> rings, cogs;
        for (const GearTable::GearInfo &info : table.all()) {
            if (info.crankset <= 0 || info.crankset > mostRingTeeth || info.rearCog <= 0 || info.rearCog > mostCogTeeth)
                return QVariantMap();
            if (!rings.contains(info.crankset))
                rings.append(info.crankset);
            if (!cogs.contains(info.rearCog))
                cogs.append(info.rearCog);
        }
        if (rings.isEmpty())
            return QVariantMap();
        std::sort(rings.begin(), rings.end());
        std::sort(cogs.begin(), cogs.end(), std::greater<int>());
        QVariantList ringList, cogList;
        for (int teeth : rings)
            ringList.append(teeth);
        for (int teeth : cogs)
            cogList.append(teeth);
        QVariantMap drive;
        drive.insert(QStringLiteral("rings"), ringList);
        drive.insert(QStringLiteral("cogs"), cogList);
        drive.insert(QStringLiteral("count"), table.maxGears);
        const GearTable::GearInfo current = table.getGear(gear);
        if (current.crankset > 0) {
            drive.insert(QStringLiteral("ring"), current.crankset);
            drive.insert(QStringLiteral("cog"), current.rearCog);
        }
        return drive;
    }

    class GearTable {
      public:

        int maxGears = 12;

        struct GearInfo {
            int gear;
            int crankset;
            int rearCog;
        };

        void loadGearSettings() {
            QSettings settings;

            QString gearConfig = settings.value("gear_configuration").toString();
            if (gearConfig.isEmpty()) {

                gearConfig = "1|38|44|true\n2|38|38|true\n3|38|32|true\n4|38|28|true\n"
                             "5|38|24|true\n6|38|21|true\n7|38|19|true\n8|38|17|true\n"
                             "9|38|15|true\n10|38|13|true\n11|38|11|true\n12|38|10|true";
            }

            gears.clear();
            maxGears = 0;

                   // Parsa la configurazione
            QStringList rows = gearConfig.split('\n');
            for (const QString& row : rows) {
                QStringList parts = row.split('|');
                if (parts.size() >= 4 && (parts[3] == "true")) {
                    GearInfo config;
                    config.gear = parts[0].toInt();
                    config.crankset = parts[1].toInt();
                    config.rearCog = parts[2].toInt();

                    gears.push_back(config);
                    maxGears = qMax(maxGears, config.gear);
                }
            }
        }

        void addGear(int gear, int crankset, int rearCog) {
            gears.push_back({gear, crankset, rearCog});
        }

        void removeGear(int gear) {
            gears.erase(std::remove_if(gears.begin(), gears.end(),
                                       [gear](const GearInfo& info) { return info.gear == gear; }),
                        gears.end());
        }

        void printTable() const {
            qDebug() << "| Gear | Crankset | Rear Cog |\n";
            qDebug() << "|------|----------|----------|\n";
            for (const auto& gear : gears) {
                qDebug()  << "| " << gear.gear << " | " << gear.crankset
                         << " | " << gear.rearCog << " |\n";
            }
        }

        const std::vector<GearInfo> &all() const { return gears; }

        GearInfo getGear(int gearNumber) const {
            auto it = std::find_if(gears.begin(), gears.end(),
                                   [gearNumber](const GearInfo& info) { return info.gear == gearNumber; });

            if (it != gears.end()) {
                return *it;
            }
            return GearInfo();
        }

        GearTable() {
            loadGearSettings();
        }

      private:
        std::vector<GearInfo> gears;
    };
};

#endif // WHEELCIRCUMFERENCE_H
