AfferFree sources in the Android Bike+ build come from
https://github.com/doudar/AfferFree/tree/69a27b65e484f5fd29ffdeb908d0a36dd2cdd1e1
under the MIT license (see AfferFree-MIT.txt).

The AIDL and client constants come from the upstream client module.
Titan, BikeStatus, Exchange and Transport come from the upstream protocol module.
QzTitanReader adapts the upstream UsbPort CDC transport and the telemetry portions
of BikeSession and BikeService. Switch expressions in the imported classes have
been converted to Java 8 syntax for QZ's Android build.
