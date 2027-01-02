#include <cassert>
#include <iostream>
#include <string>
struct QString {
    std::string text;
    int compare(const QString &other) const { return text.compare(other.text); }
    std::size_t length() const { return text.size(); }
};
struct Value {
    bool boolean = false;
    QString text;
    bool toBool() const { return boolean; }
    QString toString() const { return text; }
};
namespace QZSettings {
    enum Key { ios_cache_heart_device, hrm_lastdevice_name, heart_rate_belt_name, hrm_lastdevice_address };
    const bool default_ios_cache_heart_device = false;
    const QString default_hrm_lastdevice_name{}, default_heart_rate_belt_name{}, default_hrm_lastdevice_address{};
}
struct QSettings {
    bool enabled = true;
    QString cached{"Polar H10"}, selected{"Polar H10"};
    template<class T> Value value(QZSettings::Key key, const T &) const {
        Value v; v.boolean = enabled;
        v.text = key == QZSettings::hrm_lastdevice_name ? cached : selected;
        return v;
    }
};
struct QBluetoothUuid { explicit QBluetoothUuid(const QString &) {} };
struct QBluetoothDeviceInfo {
    QBluetoothDeviceInfo(const QBluetoothUuid &, const QString &, int) {}
    int deviceUuid() const { return 1; }
};
struct Debug { template<class T> Debug &operator<<(const T &) { return *this; } };
Debug qDebug() { return {}; }
#define SIGNAL(...) 0
#define SLOT(...) 0
template<class... T> void connect(T...) {}
struct heartratebelt {
    static int created;
    int discoveries = 0;
    heartratebelt() { ++created; }
    void deviceDiscovered(const QBluetoothDeviceInfo &) { ++discoveries; }
};
int heartratebelt::created = 0;
struct Bluetooth {
    heartratebelt *heartRateBelt = nullptr;
    QSettings settings;
    void *device() { return this; }
    void discovered();
    ~Bluetooth() { delete heartRateBelt; }
};
// The runner inserts the exact iOS cache block from connectedAndDiscovered().
void Bluetooth::discovered() {
#include "cached_hr_block.inc"
}
int main() {
    Bluetooth b;
    b.discovered(); auto first = b.heartRateBelt;
    assert(first && first->discoveries == 1 && heartratebelt::created == 1);
    for (int reset = 0; reset < 100; ++reset) b.discovered();
    assert(b.heartRateBelt == first && first->discoveries == 1 && heartratebelt::created == 1);
    // Repeated discovery must not replace a sensor explicitly selected in the UI either.
    b.settings.selected = QString{"Other sensor"}; b.discovered();
    assert(b.heartRateBelt == first);
    delete b.heartRateBelt; b.heartRateBelt = nullptr;
    b.discovered(); assert(!b.heartRateBelt);
    b.settings.selected = b.settings.cached; b.settings.enabled = false;
    b.discovered(); assert(!b.heartRateBelt);
    b.settings.enabled = true; b.settings.cached = QString{}; b.settings.selected = QString{};
    b.discovered(); assert(!b.heartRateBelt);
    b.settings.cached = QString{"Polar H10"}; b.settings.selected = b.settings.cached;
    b.discovered(); assert(b.heartRateBelt && heartratebelt::created == 2);
    std::cout << "Cached Polar controller reused across discovery/reset; disabled and changed sensors preserved\n";
}
