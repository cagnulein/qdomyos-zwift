# QZ (qdomyos-zwift)

## QZ is not affiliated with or endorsed by any subscription service or maker of exercise equipment.

QZ connects your treadmill, bike, elliptical or rower to Zwift and other training apps. It reads the machine over Bluetooth, shows your numbers, and passes them on to the app as if you had a supported smart trainer. Where the machine allows it, the app can also change the resistance, the incline and the speed.

[<img src="docs/img/google_play.png" alt="Get it on Google Play" height="40">](https://play.google.com/store/apps/details?id=org.cagnulen.qdomyoszwift)
[<img src="docs/img/app_store.png" alt="Download on the App Store" height="40">](https://apps.apple.com/app/id1543684531)
<a href="https://www.buymeacoffee.com/cagnulein" target="_blank"><img src="https://cdn.buymeacoffee.com/buttons/default-orange.png" alt="Buy Me A Coffee" height="40"></a>
<a href="https://hosted.weblate.org/engage/qz/" target="_blank"><img src="https://hosted.weblate.org/widget/qz/svg-badge.svg" alt="Translation status"></a>

<table>
<tr>
<td><img src="icons/AppScreen/iPhone%20-%20modern%20look/1-your-app.png" width="184" alt="The home page of QZ, light and dark"></td>
<td><img src="icons/AppScreen/iPhone%20-%20modern%20look/2-numbers.png" width="184" alt="Tiles with numbers and controls"></td>
<td><img src="icons/AppScreen/iPhone%20-%20modern%20look/3-workouts.png" width="184" alt="A workout with a plan"></td>
<td><img src="icons/AppScreen/iPhone%20-%20modern%20look/4-floating-window.png" width="184" alt="The numbers of QZ over a video"></td>
<td><img src="icons/AppScreen/iPhone%20-%20modern%20look/5-charts.png" width="184" alt="Charts of a ride"></td>
</tr>
</table>

The pictures show the new look of QZ. If your version has it, turn on Modern interface in Settings > General UI Options.

**Need help? Start with the [FAQ and troubleshooting guides](docs/faq/README.md).** They cover the setup, common problems, separate machines, and Zwift, Garmin, NordicTrack and ProForm iFIT, Rouvy and more. You can also ask in the [Facebook group](https://www.facebook.com/groups/149984563348738).

## How it works

<img src="docs/img/how-it-works.svg" width="760" alt="Your machine and a heart rate sensor connect to QZ, and QZ connects to Zwift or another app">

1. Close the app of the machine's maker: most machines talk to one app at a time.
2. Open QZ. It finds the machine and shows its numbers.
3. Open Zwift or another app on a second device and pair it with QZ instead of the machine. With the beta for iPhone and iPad, both can run [on the same device](docs/faq/ios.md#can-i-run-qz-together-with-zwift-or-mywhoosh-on-the-same-iphone-or-ipad).

You can also use QZ alone, without any other app.

Is your machine supported? QZ works with machines from Bowflex, Concept2, Domyos, Echelon, Horizon, Keiser, Kettler, KingSmith (WalkingPad), Life Fitness, Merach, Nautilus, NordicTrack, Peloton, ProForm, Schwinn, Sole, Spirit, Sportstech, Tacx, Technogym, Toorx, Wahoo, Yesoul and other makers, but not with every model: look at the [equipment list](https://github.com/cagnulein/qdomyos-zwift/wiki/Equipment-Compatibility). If yours isn't there, try QZ anyway, and if it doesn't connect, [ask for support](docs/20_supported_devices_and_applications.md#ask-for-device-support).

## What you can do

### Your numbers

- Choose from more than 50 tiles, put them in your own order, make them bigger or smaller
- Keep the numbers over any other app: a floating window on Android, Picture in Picture on iPhone and iPad
- Hear them read aloud during the workout
- Make a profile for each person or machine

### Workouts

- Open workouts in ZWO and XML files, or build your own in the workout editor
- Follow a GPX route on a 2D or 3D map, with the incline or the resistance of the real road
- Let QZ keep your heart rate in a zone
- Ride or run with a video, from your device or from the internet, or take a random workout

### Control

- Change the resistance, the incline, the speed and the fan from QZ, if the machine supports it
- On a bike, shift virtual gears with Zwift Click, Zwift Play, a Bluetooth remote or the volume buttons
- On an elliptical, shift the resistance with a Bluetooth remote or the volume buttons

### Heart rate

- Use an Apple Watch, a Garmin watch, a Bluetooth belt or an ANT+ sensor
- Set your own heart rate zones
- Estimate the power from the heart rate and the cadence on a bike without a power sensor

### After the workout

- Send it to Strava, Garmin Connect or Intervals.icu when you press Stop, save it to Apple Health or Google Health Connect, or get a report by e-mail
- Look at the charts and the history in QZ

### For your own projects

- Get the data over MQTT or OpenSoundControl

## Apps

QZ should work with any app that reads a standard Bluetooth fitness machine (FTMS). These have been used with it; an empty cell means that we don't know yet. BKool and Fulgaz are in the [list of supported applications](docs/20_supported_devices_and_applications.md).

|App|Bike|Treadmill|Elliptical|Rower|Notes|
|:---|:---:|:---:|:---:|:---:|:---|
|Zwift|✓|✓|✓|✓|Automatic resistance on a bike and an elliptical, [automatic incline and speed](https://www.youtube.com/watch?v=KTQ2n7yeDbo) on a treadmill, automatic incline on an elliptical that has it|
|Rouvy|✓|✓|✓|✓|[Virtual gears](docs/faq/integrations.md#can-i-use-qz-virtual-gears-with-rouvy)|
|MyWhoosh|✓|✓| |✓|[Guide](docs/faq/mywhoosh.md)|
|Kinomap|✓|✓| |✓||
|BitGym|✓|✓|✓|✓||
|VZfit|✓|✓|✓|✓||
|Peloton|✓|✓|✓|✓|See below|
|Echelon|✓| | | |QZ and the Echelon app both on iOS|
|iFIT|✓| | | |At least one of the two devices has to be Android|

QZ can also connect to an app over Wi-Fi, as a Wahoo trainer (DIRCON). That way [QZ and Zwift can run on the same device](https://www.youtube.com/watch?v=gYYUXNWFAok).

With Peloton, QZ sends your cadence and heart rate from a bike or an elliptical to [the Peloton app on a phone or a tablet](docs/faq/integrations.md#can-qz-send-cadence-and-heart-rate-to-peloton), and the data of a rower [on Android](docs/faq/rowing.md#can-qz-send-smartrow-data-to-the-peloton-app-as-a-virtual-rower). It converts the Peloton resistance to the one of your machine, and you can tune the conversion. It can also follow the instructor by itself: the resistance on a bike and an elliptical, the speed and the incline on a treadmill, the incline on an elliptical that has it, the power zones on a bike.

## Install

|Where|How|
|:---|:---|
|Android phone or tablet|[Google Play](https://play.google.com/store/apps/details?id=org.cagnulen.qdomyoszwift), or [join the beta](https://play.google.com/apps/testing/org.cagnulen.qdomyoszwift) to get new things earlier|
|iPhone or iPad|[App Store](https://apps.apple.com/app/id1543684531)|
|NordicTrack or ProForm console|[Guide](docs/faq/nordictrack-ifit.md)|
|Peloton console|A separate build for each console, see the [guide](docs/faq/peloton.md)|
|Raspberry Pi|[Guide](docs/10_Installation.md#on-raspberry-pi-zero-w)|
|Linux, from the source|[Guide](docs/10_Installation.md)|
|Windows and macOS|[Nightly builds](https://github.com/cagnulein/qdomyos-zwift/releases), a trial of 10 minutes; the full version comes with the [Patreon membership](https://www.patreon.com/bePatron?u=45290147)|

On a computer without a screen, run `sudo ./qdomyos-zwift -no-gui`.

## Help out

- Something doesn't work? [Open an issue](https://github.com/cagnulein/qdomyos-zwift/issues) and attach the debug log.
- QZ is translated on [Weblate](https://hosted.weblate.org/engage/qz/). You can improve your language there or start a new one.
- For developers: [build QZ](docs/10_Installation.md), [write tests](docs/50_writing_tests.md), [use the WebSocket API](docs/40_web_socket_api.md).
- To support the work on QZ, you can [buy me a coffee](https://www.buymeacoffee.com/cagnulein).

[![Translation status](https://hosted.weblate.org/widget/qz/multi-auto.svg)](https://hosted.weblate.org/engage/qz/)

## More

- [QZ website](https://www.qzfitness.com/), [Facebook group](https://www.facebook.com/groups/149984563348738) and [Roberto Viola's blog](https://robertoviola.cloud)
- Related project: [treadmill-bridge](https://github.com/ProH4Ck/treadmill-bridge) by ProH4Ck
- Icons in this documentation are from [Flaticon](https://www.flaticon.com)
- License: [GPL-3.0](LICENSE)

## Stars

<a href="https://www.star-history.com/#cagnulein/qdomyos-zwift&Date"><img src="https://api.star-history.com/svg?repos=cagnulein/qdomyos-zwift&type=Date" width="600" alt="Chart of the GitHub stars of QZ over time"></a>
