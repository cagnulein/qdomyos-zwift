# iOS

## QZ keeps scanning and does not find my Bluetooth fitness device on iPhone. What should I check first?

Make sure QZ has permission to use Bluetooth in iOS. QZ needs Bluetooth access to scan for and connect to supported bikes, treadmills, rowers, trainers, and sensors.

1. Open the iPhone **Settings** app.
2. Find **QZ Fitness** in the app settings and confirm that **Bluetooth** access is enabled. You can also check the Bluetooth permission under **Settings > Privacy & Security > Bluetooth**.
3. Make sure Bluetooth itself is turned on on the iPhone.
4. Fully close and reopen QZ, then try the scan again with the fitness device awake and ready to connect.

If QZ was previously denied Bluetooth permission, simply restarting the scan inside QZ is not enough until the iOS permission is restored.

In a confirmed support case, QZ could not connect because its iOS Bluetooth permission had not been granted. Enabling the permission and retrying made the connection work immediately.

## Why is my QZ workout saved to Apple Health as the wrong activity type?

If you use the QZ Apple Watch app, make sure the **workout type on the watch is set to the activity you are actually doing** before starting the workout. The selected sport determines the HealthKit workout activity type that QZ records.

For example, if you are using an elliptical but the watch is still configured for cycling, Apple Health can record the session as indoor cycling even though QZ is receiving elliptical data correctly.

Select the appropriate workout type in the QZ Apple Watch app, then start the workout again. QZ currently maps its watch workout types to HealthKit activities including walking, running, cycling, rowing, and elliptical.

This setting affects how the workout is classified in Apple Health; it is separate from whether QZ can connect to and receive metrics from the fitness machine.

## Why does Garmin Connect classify my QZ elliptical workout as Walking?

Disable **Strava Virtual Activity** in QZ before recording the elliptical session. When this option is enabled, QZ exports the FIT session as virtual Running or Walking. When disabled, it exports **Fitness Equipment / Elliptical**. This behavior is verified in QZ's FIT writer and was confirmed in support.

## Watt Gain resets to 1.00 after entering a decimal value

On older QZ iPhone builds, if **1.20** is not saved, try **1,20** instead, press **OK**, restart and verify the value. A user confirmed this workaround. Current QZ builds accept both decimal separators. Watt Gain scales reported power, not actual physical effort.

## Can I run QZ together with Zwift or MyWhoosh on the same iPhone or iPad?

**Yes, with a QZ iOS build that supports the same-device background workflow.** Enable **QZ Settings > Experimental Settings > iOS Background Keep Alive** to let QZ continue running when you switch to **Zwift or MyWhoosh on the same iPhone or iPad**. A separate iOS device is not required for this workflow. TestFlight builds have been tested, and same-iPhone MyWhoosh cycling has also been confirmed on an App Store build.

1. Use a QZ iOS build that includes **iOS Background Keep Alive**. If your installed build lacks the required feature, update to a suitable build or use TestFlight.
2. Enable that setting in **Experimental Settings**. Connect QZ to your physical bike/trainer and configure its virtual trainer as usual.
3. Open **Zwift or MyWhoosh** on that same iPhone/iPad and connect the training app to QZ's virtual trainer rather than directly to the physical trainer.
4. Verify that power, cadence, trainer control and (if used) virtual shifting continue updating while the training app is in the foreground.

A confirmed alternative to an unreliable two-device Wi-Fi bridge is to run both QZ and MyWhoosh on the same iPad. In the tested Domyos setup, MyWhoosh discovered Wahoo KICKR 0000 over LAN but received zero power/cadence. Installing the iOS beta on the iPad, enabling **iOS Background Keep Alive**, restarting QZ, activating the cast icon at the top left of QZ and then opening MyWhoosh on that same iPad restored the connection. This confirms the same-device workaround, not a fix for the original LAN connection.

**Finding the floating metrics in the Modern interface:** Open the dashboard's three-dot menu and select **Floating Metrics (Picture in Picture)** (or the corresponding translated label). Older interfaces may instead show the floating/cast icon directly. A Toputure TEB4 owner confirmed that MyWhoosh connected on the same iPhone after using this menu with the background setup. Pair **Wahoo KICKR 0000** as the power source and, if offered, cadence/controllable trainer. **Wahoo HRM** belongs in the heart-rate field only; replacing the power source with it can leave watts at zero. The test confirmed received watts and cadence, not heart-rate forwarding or physical automatic resistance.

**Confirmed App Store setup:** A rider with a non-Bluetooth Capital Sports Aeris, an iGPSPORT CAD70 cadence sensor and Apple Watch confirmed a 10-minute MyWhoosh ride with QZ and MyWhoosh on the same iPhone using the App Store version, without needing TestFlight. The exact store build and individual settings were not reported. The bike uses manual resistance and QZ's power estimate is not a measured power-meter value. See the [cadence-only bike setup](integrations.md#can-i-use-a-basic-indoor-bike-with-a-bluetooth-cadence-sensor-in-mywhoosh-through-qz).

**Important:** Support depends on the installed iOS build, training app and connection mode. This App Store result applies to MyWhoosh Cycling, not a blanket claim about stable-version Zwift, MyWhoosh Running or Android support. iOS background execution and initial virtual-trainer discovery can behave differently from an established connection; test pairing and stability before a long workout. If Zwift cannot initially discover QZ when QZ is backgrounded, see the [Zwift background discovery FAQ](zwift.md).

## Can I also keep QZ on one iOS device and run MyWhoosh on another?

**Yes.** The two-device arrangement still works: for example, QZ on an **iPhone** connected to the physical trainer, and **MyWhoosh on an iPad** paired with QZ's virtual trainer.

A TestFlight background-operation support test confirmed that virtual shifting continued while QZ was in the background on the iPhone and other apps were being used. An earlier same-iPad MyWhoosh test had failed to discover QZ, which is why older guidance recommended two devices. **That earlier limitation should not be applied to the supported same-device iOS workflow described above.**

## Apple Music or Siri audio stops when I open QZ on iOS. What can I try?

If the iPhone's Music app stops playing when QZ starts, or Siri begins a track but playback immediately stops, check whether QZ is configured to use the device's volume buttons for virtual gear changes.

1. In QZ settings, disable **Volume buttons change gears** (also labeled **Volume change gears** in some builds).
2. Fully close QZ, start a track in the iOS Music app, and reopen QZ.
3. Also test the opposite order: open QZ first, then start Music or ask Siri to play a track.
4. If you use **iOS Background Keep Alive**, you can test it both enabled and disabled; it is not necessary to disable background operation permanently just to try this workaround.

QZ's volume-button gear feature intercepts volume-button events and can interact with the iOS audio session. In a confirmed support case, disabling **Volume change gears** restored Music playback with **iOS Background Keep Alive** both on and off. In another confirmed iPhone/AirPods test, music continued playing in the QZ foreground **while a CYCPLUS BC2 Bluetooth shifter still changed the Gears tile**. Disabling volume-button shifting does not inherently disable native Bluetooth controller buttons. This is a targeted workaround for audio interruption, not a general requirement to disable background mode.


## Does starting or stopping a workout in QZ on Apple Watch also start or stop QZ on the iPhone?

**No.** The QZ Apple Watch app's Start/Stop controls manage the watch's **HealthKit workout** and enable live heart-rate sharing; they do not automatically start or stop the independent workout session in QZ on the iPhone.

For example, when using a rower with QZ on an iPhone, start the iPhone QZ session to record the machine's metrics and separately start the QZ workout on Apple Watch to share heart rate. Confirm that the Heart tile on the iPhone updates. When finished, stop the watch workout and the iPhone session separately.

A rower user confirmed that starting the QZ watch workout restored heart-rate sharing, and the separate Start/Stop behavior was explained in the same support conversation. This describes the current workflow; automatic synchronization of the two workout controls was not available in that setup.

## Can I use QZ on Apple Watch for live heart rate without saving a duplicate workout to Apple Health?

**Yes, on QZ Apple Watch builds that offer the stop confirmation.** Start the QZ workout on Apple Watch to share live heart rate with QZ on the iPhone and the connected training app. When ending the watch workout, choose **Don't Save** rather than **Save to Apple Health** in the watch's stop confirmation. A user confirmed that **Don't Save** prevented the QZ watch workout and its workout heart-rate recording from being saved to Apple Health.

**Limitation:** This does not disable every HealthKit write from QZ or other apps. Cycling speed, cadence, and cycling-performance entries may still appear in Apple Health, including entries written by QZ or Strava. Review the respective apps' Apple Health write permissions if you want to prevent those additional entries. This option is about saving the **watch workout**, not globally disabling HealthKit writes or heart-rate forwarding.

## Can I use Apple Watch cadence to estimate treadmill speed when QZ cannot connect to the treadmill?

Yes. QZ has an optional iOS **Fake Treadmill** mode that can derive estimated speed from Apple Watch step cadence when no physical treadmill is connected.

1. In QZ's Experimental Settings, enable **Fake Treadmill** and **Use Apple Watch Cadence for Fake Treadmill Speed**.
2. Run the QZ Apple Watch app and start its session. Restart QZ on the iPhone as required by the changed settings.
3. Under **Accessories > Cadence Sensor Options**, adjust **Wheel Ratio** to calibrate the estimated speed. The settings UI suggests 0.04–0.15 as a starting range for walking or running; the cycling default is too high.
4. Verify QZ's estimated speed at a known steady belt speed before using its virtual treadmill or running sensor in another app.

This is a code-documented capability, not a confirmed calibration for the specific treadmill discussed in support. Cadence-derived speed is an estimate, not a measurement of actual belt speed; it varies with stride length. Fake Treadmill mode does not control the physical treadmill's speed or incline.

## Why does my AirPods heart rate stop updating when I lock my iPhone?

On QZ iOS beta builds that include **Native iOS Workout Session (Experimental)**, try the native HealthKit workout session on iOS 26 or newer. This enables live heart-rate updates from supported AirPods (such as AirPods Pro 3) while the screen is off or the iPhone is locked.

1. In QZ, open **Settings > Experimental Features** and enable **Native iOS Workout Session (Experimental)**, directly below **iOS Background Keep Alive**. It is off by default.
2. Fully close and restart QZ. Start a workout and allow access to workout data while the iPhone is locked if iOS prompts you.
3. Check that the **Heart Rate** tile updates before locking the screen, then confirm that the receiving training app continues to get changing values. If the machine or virtual trainer connection also stops in the background, see the **iOS Background Keep Alive** guidance above; the two settings solve different problems.

This was confirmed during an indoor cycling test with AirPods Pro 3: heart-rate updates continued approximately every five seconds during multiple screen locks, and the workout finished successfully. The experimental setting also supports walking, running, rowing and elliptical workouts in builds with the expanded native-session support; those sports still need physical-device validation. The existing QZ Apple Watch companion workout flow remains separate. If the option is unavailable, check your QZ build and iOS version; if it causes trouble, turn it off and restart QZ to return to the previous implementation.

## Template Settings does not expand on iOS 2.21. How can I show QZ metrics on another screen?

An iPhone/iPad user who could not open **Template Settings** on QZ 2.21 from the App Store confirmed success after moving to the **2.22 TestFlight beta**. If the section is inaccessible on 2.21, use a newer build containing the template settings improvements.

1. In QZ, open **Settings > Experimental Features > Template Settings** and enable **QZWS (WebServer)**.
2. Open **Settings > General UI Options > Open Floating on a Browser**.
3. Use the address opened by QZ in the browser of your TV, tablet or computer on the same trusted local network. Keep QZ running during the session.

The browser dashboard improvement is merged in [PR #6188](https://github.com/cagnulein/qdomyos-zwift/pull/6188). The confirmed workaround was on a beta; the exact TestFlight build number was not reported. This is a local-network dashboard, not a cloud service. Do not expose the QZ web server to the public internet.

## Can I install the current QZ 2.22 TestFlight beta on an older iPhone or iPad running iOS 12?

The current QZ 2.22 iOS application target requires **iOS/iPadOS 15 or later**. For example, TestFlight build 1817 cannot be installed on an older iPad mini limited to iOS 12.5.x. A TestFlight invitation does not override the minimum OS requirement. Use a device that can run the required OS, or a supported Android device for the current Android beta. This is the deployment requirement of the current application, not a statement about every older QZ build or newer OS-specific features.
