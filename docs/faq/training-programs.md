# Training programs

## Can I create an incline ramp in a QZ XML training program?

Yes. Use `inclinationfrom` and `inclinationto` on a row with a `duration`, as `speedfrom` and `speedto` for a speed ramp. Both ramps can be on the same row:

```xml
<row duration="00:05:00" speed="8.0" inclinationfrom="1" inclinationto="4" forcespeed="1" zonehr="0"/>
```

**Important:** Before running fixed-speed incline changes, enable **Settings > Training Program Options > PID Ignore Inclination** and fully restart QZ. With `zonehr="0"`, the current incline compensation can otherwise change the programmed speed unexpectedly (see [#5520](https://github.com/cagnulein/qdomyos-zwift/issues/5520)). Test at a safe low speed with the safety stop accessible.

In the Workout Editor, press the slope button next to **Incline** (or Speed, Resistance, Cadence, Power) and enter the value at the end of the interval.

Older versions of QZ ignore these two attributes. For them, split the ramp into consecutive short rows and increase or decrease `inclination` a little on each row. For example:

```xml
<row duration="00:00:30" speed="8.0" inclination="1" forcespeed="1" zonehr="0"/>
<row duration="00:00:30" speed="8.0" inclination="2" forcespeed="1" zonehr="0"/>
<row duration="00:00:30" speed="8.0" inclination="3" forcespeed="1" zonehr="0"/>
<row duration="00:00:30" speed="8.0" inclination="4" forcespeed="1" zonehr="0"/>
```

Use as many steps as needed for the smoothness you want and for what your treadmill can safely accept. This stepped-incline workaround, as well as normal `speedfrom` / `speedto` ramps, has been confirmed working in a real QZ training program.

For the full XML attribute reference and speed-ramp behavior, see [`train-programs-examples/README.md`](../../train-programs-examples/README.md).

## My custom QZ XML workout loads but does not run the programmed steps. What basic XML structure should I check?

For QZ's native XML training format, the workout must use a top-level `<rows>` element and each normal workout step must be a `<row>` element. Do not use a generic `<workout>` root or `<segment>` elements.

A minimal valid structure for a speed/incline-only workout, with HR zone and HR min/max control already disabled, is:

```xml
<?xml version="1.0" encoding="UTF-8"?>
<rows>
    <row duration="00:05:00" speed="5.0" inclination="1" forcespeed="1"/>
    <row duration="00:10:00" speed="7.0" inclination="2" forcespeed="1"/>
</rows>
```

The built-in Workout Editor also omits `zonehr` unless an HR Zone is set. In mixed HR/fixed-speed workouts, explicitly set `zonehr="0"` (HR Zone 0 in Advanced options) to disable a preceding HR zone. Follow the incline-compensation precaution above when changing incline.

If the file is accepted but the treadmill only starts at its minimum speed or the programmed steps do not execute, check these element names before troubleshooting the treadmill connection itself.

This exact correction was confirmed to restore a custom treadmill workout that initially used both `<segment>` and an incorrect top-level `<workout>` element.

For the complete native XML reference, including repeats, heart-rate zones, ramps, and supported row attributes, see [`train-programs-examples/README.md`](../../train-programs-examples/README.md).

## Can QZ control treadmill incline instead of speed to keep me in a target heart-rate zone?

Yes. QZ's HR PID controller can use treadmill **incline** as its actuator, so the treadmill speed can remain fixed while QZ raises or lowers incline according to your heart rate.

In **Training Program options**, set **PID HR actuator** to **Inclination**. When a workout-editor interval does not override the actuator, it uses this global selection. The workout editor can also select the PID actuator for an interval; an interval-specific **Inclination** selection overrides a global **Speed** selection for that interval.

When incline is the active actuator, QZ adjusts incline according to the HR PID target while leaving the requested workout speed unchanged. The configured maximum incline is still respected.

If you are testing this with a real treadmill, make sure **Fake Device** is disabled. Fake Device is intended for simulation/testing and can prevent QZ from connecting to the real treadmill.

Both the global Inclination actuator and the workout-editor Inclination override have been confirmed working with a real treadmill.


## How do I open an existing XML workout in QZ?

Use **Open Train Program** in QZ's main menu to load and run an existing training file. **Workout Editor** is a separate interface for creating and editing workouts, not the required import step.

On Android, use **Open Train Program > Other folders** to select an XML file in Download or another folder. A user confirmed that opening their XML workout through **Open Train Program** resolved confusion about the Workout Editor. Both menu entries and the file picker are present in current QZ code.

## How do I show the remaining time and next workout interval on the QZ dashboard?

In **QZ Settings > Tiles Options**, enable **Remaining Time/Row** (displayed as **Time to Next** on the dashboard in current builds) and **Next Rows**. The first shows the time left in the current training step; the second previews the upcoming step and its available target and duration.

To skip the rest of the warm-up or current interval during an active time-based training program, press **+** on the Time to Next tile. Press **−** to return to the previous row where available. QZ's current handlers advance by the remaining row time or call the previous-row function, respectively. Be prepared for the next programmed speed, incline or resistance before pressing these buttons; on a treadmill, use the physical safety stop if necessary. This is code-verified functionality; the ZIPRO user's interval-skipping test had not yet been confirmed.

**Next Rows is not limited to Peloton workouts.** A treadmill user confirmed that the interval preview works with QZ's structured training program, including the Garmin workout workflow. The interval-skipping action above was not part of that confirmation.

To see the time remaining in the entire loaded XML (or other supported structured workout), also enable **Peloton Remaining** in **Tiles Options**. Despite its name, the dashboard's **Peloton Rem.** tile uses the loaded QZ training program's remaining time, not just Peloton classes. For an eligible running program with speed/incline or other supported chart targets, select the **Chart** (zigzag line) action on the main dashboard; in the current interface it may be in the three-dot menu. This displays the live workout chart. If no compatible program is loaded or the chart targets are absent, this action may not be visible. These behaviors are verified in the current dashboard and training-program chart code.

## How often does a heart-rate-controlled XML workout adjust treadmill speed?

Set the `looptimehr` attribute, in seconds, on each HR-controlled XML row. For example, `looptimehr="3"` evaluates the heart-rate target about every three seconds, rather than every two seconds with `looptimehr="2"`. Less frequent updates can reduce competing commands but also slow the HR response; this setting does not change the speed step size.

The XML parser and [training-program authoring guide](../../train-programs-examples/README.md) verify this setting (default: 10 seconds). A support user asked about increasing it from two to three seconds; that adjustment was not separately confirmed to fix command overlap.

## My running ZWO workout imports into QZ but its interval graph is empty. What should I check?

For a **time-based running** ZWO workout, include both the running sport type and a time duration type near the beginning of the `.zwo` file, for example:

```xml
<sportType>run</sportType>
<durationType>time</durationType>
```

QZ's ZWO parser uses **sportType** together with **durationType** to distinguish timed running intervals from distance-based running intervals. Without `durationType=time`, a running workout may be interpreted incorrectly and fail to render its intended interval graph. A rider confirmed that adding the `durationType` element made the graph render.

For workouts that specify `pace=\"4\"`, QZ uses the **Marathon pace** in **Training Program settings** as the reference and scales it using the interval power percentages (for example, `OnPower` and `OffPower`). Match QZ's configured paces to your Zwift paces before comparing treadmill speed targets. Rendering the graph does **not** by itself confirm that treadmill speed control has been tested.

## Why are treadmill speed targets imported from Intervals.icu different from my planned speeds?

A running ZWO export can contain relative pace percentages rather than absolute speed targets. For example, when a file specifies `pace="2"`, QZ uses its configured **10 km pace** as the reference speed and scales it by the interval targets. This can produce speeds that look like an incorrect mph/km/h conversion if QZ's pace reference differs from Intervals.icu's reference.

1. Check the original ZWO's pace reference and the reference running speed in Intervals.icu. For `pace="2"`, convert that reference speed to the equivalent **total time for 10 km** (10,000 divided by the speed in metres per second gives the total time in seconds).
2. In QZ's **Training Program Pace** settings (also listed under Training Program Options), set **10 km pace (total time)** to that total time, not the pace per mile or kilometre.
3. Reopen the original downloaded workout and inspect its speed targets. Do not start automatic treadmill control until the preview is correct. Do not change treadmill speed calibration merely to compensate for mismatched workout references.

QZ's current ZWO parser maps `pace="2"` to the 10 km pace setting. A Horizon T101-08 user confirmed the preview became correct after aligning the reference pace; a subsequent physical workout at the corrected targets was not yet confirmed. This is distinct from a treadmill reporting the wrong live speed. See also [Intervals.icu workout downloads](integrations.md#can-qz-download-planned-workouts-from-intervalsicu-or-only-upload-completed-activities).

## Can I set treadmill incline in an Intervals.icu running workout using its interval description?

Yes, in a QZ build containing [PR #6533](https://github.com/cagnulein/qdomyos-zwift/pull/6533), which is merged into master. Add a single incline marker to the description of each steady-state running interval in Intervals.icu, for example `Hill (inc:1.5)` for a 1.5% grade or `(inc:0)` for flat terrain. Sync the workout normally and check the imported QZ workout preview before using automatic treadmill control.

This works when the downloaded running ZWO contains the marker in a `SteadyState` interval's `textevent` message at the beginning of the interval (no `timeoffset`, or `timeoffset="0"`). The marker expresses a percentage; the explicit ZWO `Incline` attribute instead uses a fractional grade, for example `Incline="0.015"` for 1.5%. If there is any explicit `Incline` attribute in the file, QZ uses the explicit incline data rather than the description fallback throughout that workout. Other arbitrary incline descriptions are not interpreted as commands.

A Horizon T101 owner confirmed the Android test build automatically applied 0%, 1%, 1.5%, 3% and 0% on the physical treadmill while keeping the programmed speed approximately constant (2 mph). This verifies both speed and fractional incline on that setup, not every treadmill or the stable store release. Check the preview and test at a low speed with the belt unoccupied first; use the treadmill's physical safety controls if its behavior is unexpected.

## Why does bike resistance fall when I pedal faster during a QZ workout?

If the workout has a **target power in watts (ERG mode)**, this is expected: the controller changes resistance to keep power near the target. At a higher cadence it generally needs less resistance; when you slow down it increases resistance. This is different from a workout that holds a specified **resistance level**.

To create intervals that follow resistance levels instead of a watt target, open **QZ > Workout Editor**, select **Bike**, and create a resistance-based workout with the desired resistance for each interval. Save and start that workout. A rider confirmed that switching to a resistance-based workout resolved the confusion after observing cadence-dependent resistance in ERG mode. Actual resistance control still requires a compatible controllable bike and the correct QZ device configuration.

## Can I load a GPX route and see my virtual position on a map while using a treadmill?

**Yes.** QZ supports importing a GPX route and displaying it on a map, including 2D/3D map views.

1. Create or export a **GPX** route using a mapping tool.
2. In QZ's main menu choose **Open GPX** and select the route file.
3. Start the treadmill session, then use the **map button** to display the route and follow your progress.
4. The position shown on the route is **virtual**, based on the workout's progress, not the iPhone's real-world GPS position.

The **Open GPX** menu and GPX/map support are present in QZ's current UI and README. A treadmill user explicitly confirmed that an externally created GPX route loaded and displayed correctly on the map during a workout.

**Can the treadmill follow the GPX elevation automatically?** Yes, if QZ can control the machine's physical incline. Leave automatic control enabled (the locked state of the main-screen control); unlocking it for manual adjustment disables automatic incline requests. Use a GPX file containing elevation data, start a QZ session and test a route with an uphill section at a comfortable walking speed. Set the minimum incline to 0% if the machine cannot decline. QZ averages the upcoming route gradient over approximately 100 metres and applies the configured inclination filter and treadmill limits.

A ProForm Sport 7.0 support log showed the incline dropping from 1% to 0% at the start of a downhill route. A short test that ends before the first uphill section may therefore show little or no incline increase even though GPX processing is working. The same ProForm Sport 7.0 owner subsequently confirmed that a new route created with GPX-Studio, starting with a substantial climb, correctly controlled the physical incline throughout the route. If a GPX route appears flat or does not exercise the incline, try a short known uphill route exported with elevation data from another mapping tool. This confirms the GPX incline capability, not a defect in the original route exporter. Keep the treadmill's physical stop control accessible.

**Optional route video:** To make a local companion video available, place the GPX route and an MP4 file with the same base filename in QZ's GPX folder (for example `route.gpx` and `route.mp4` in `Documents/QZ/gpx` on Android). Open the GPX route first, then use **Video** in the main menu. QZ checks for a matching MP4 next to the GPX file and exposes the video option. An Android user confirmed the Video option appeared with this pairing. Its presence does not guarantee playback of every MP4 or prove compatibility with a particular video codec; the video did not play in that test, so playback compatibility remains unverified.

## Why does my treadmill not stop automatically when a QZ interval program finishes?

By default, QZ **does not send an automatic Stop command** when the training program reaches its end. The program can finish its intervals without displaying an obvious completion message or stopping the treadmill motor. **Use the treadmill's physical controls when needed and press Stop in QZ** to finish and save the workout.

To request a physical stop automatically, open **Settings > Training Program Options** and enable the option to **stop the treadmill at the end** of the program (search Settings for `stop` if needed). No extra XML attribute is required. A final XML row with `speed="0.0"` is not equivalent to sending the treadmill's Stop command.

QZ's `trainprogram_stop_at_end` setting defaults to false; when enabled, the program-end path emits a device Stop request. Test with a very short low-speed program and keep the physical Stop control and safety key accessible. A Domyos Challenge Run owner explicitly confirmed that the treadmill stopped automatically at the end of an XML workout after successfully enabling this option in an Android test build. This confirms automatic stopping on that setup, not on every treadmill or firmware. Do not assume every treadmill accepts remote Stop commands; verify the behavior safely on your own machine.

## My QZ XML resistance workout loads but stays on the first interval. How can I make it run?

Loading a QZ XML workout and starting the general activity timer are not always the same as **starting the training program**. If the file loads but the interval never advances, check that the training program itself has started before assuming that the bike is ignoring resistance commands.

In a confirmed **Domyos X12** case, the bike connected and the XML contained alternating resistance levels, but no programmed resistance command was sent because the program was still on its first row. The working sequence on that installation was:

1. Connect the bike and load the XML workout in **Open Train Program**.
2. If the workout remains on its first row, **stop and restart the QZ workout session** using QZ's controls after loading the file (do not power-cycle the bike).
3. Watch the interval timer advance and verify that the bike actually changes resistance at the next step.

The rider confirmed that stopping and restarting the QZ session was necessary each time on that build. A subsequent debug log showed QZ sending resistance **6** and then **9** about a minute apart, with the bike reporting those levels. This is a **confirmed workaround for an affected start/stop workflow**, not a requirement for every QZ workout or device.

## How can I align QZ's workout interval timing with a workout playing in Zwift or Peloton?

In **QZ Settings > Tiles Options**, enable **Peloton Offset** and **Remaining Time/Row**. During the workout, use the **Peloton Offset** tile to shift QZ's workout timeline:

- Press **+** if QZ's interval transitions are **behind** the external workout's callouts.
- Press **-** if QZ's transitions are **ahead**.

A treadmill user explicitly confirmed that the **Peloton Offset** tile aligned the transitions of a QZ workout with a workout in Zwift. The tile adjusts QZ's interval timing; it does **not** eliminate Bluetooth/network latency between Zwift, QZ and the treadmill, and it does not change the external workout itself.

For Peloton Power Zone classes, first check whether QZ and Peloton start together. Under **Settings > Peloton Options**, enable **Auto Start (with intro)** if you watch the introduction, or **Auto Start (without intro)** if you skip it. Open QZ, connect the trainer and leave QZ paused; then start the class in Peloton and let QZ start automatically. Start with **Peloton Offset** at zero, and adjust it only if the interval callouts still differ. A Tacx NEO 2T owner confirmed that enabling Auto Start synchronized a Power Zone ride that previously ran behind the instructor. The exact intro mode was not specified. This confirms timeline alignment, not resistance conversion in regular non-Power Zone classes.

## Does switching on Auto Resistance by itself make a bike change resistance during an interval workout?

**No.** The **Auto Resistance** toggle allows QZ to apply supported resistance/power requests, but it does not start a training program or create interval targets on its own. Open and **start** a QZ resistance-based workout, or connect a supported training app that sends resistance or ERG targets through QZ. A bike must also accept remote resistance commands for the physical load to change.

When diagnosing a bike that displays cadence, power, and resistance but does not physically change load, first pedal continuously and try the **Resistance** tile's **+ / −** controls. This tests direct resistance requests; the **Target Resistance** tile is not the same test. Verify the change by physical effort, not only by the displayed target or a Bluetooth acknowledgement. Only after direct resistance control works should you rely on automatic interval changes. QZ's current bike control logic and training-program flow distinguish these actions; this is **code-verified usage guidance**, not a claim that every bike implements remote control.

## Can I use a running ZWO workout from Nolio with Zwift and have QZ control my treadmill automatically?

**Yes, for a compatible controllable treadmill.** Export the running workout as a `.zwo` file from Nolio (including from its mobile app), then import **the same file into both Zwift and QZ**. Connect the treadmill to QZ, start the workout in QZ to apply its programmed speed targets, and start the matching workout in Zwift to see your running session there. QZ can run on a phone while Zwift runs on a computer; QZ also has desktop builds.

**Starting the workout only in Zwift is not enough:** Zwift does not send its running-workout speed targets to QZ for treadmill control. Both workout timelines must be started and kept aligned manually. Whether speed control works depends on the treadmill model and its QZ driver. This setup was explained in support for a Horizon Paragon X; it is verified usage guidance, not a claim that the prospective buyer had already tested the treadmill.

## Can QZ automatically create a lap for each interval of a structured workout?

Yes. Enable **Auto Lap on Segment** in **Settings > Training Program Options** before starting the workout in QZ. QZ triggers a lap when a program row is completed; intermediate steps of a ramp are skipped so a ramp does not generate a lap every second.

This works with the QZ training-program engine, including compatible imported Garmin workouts. Record and stop the session in QZ and export or upload the resulting activity to inspect its laps. The setting and lap trigger are verified in the current QZ source; the Garmin user's resulting activity had not yet been tested. This does not insert laps into a separate activity recorded independently by a watch or another training app.

## My Horizon 7.4 AT occasionally does not start when I load another QZ training program. Is there a workaround?

On the tested QZ 2.22.0 build, a Horizon 7.4 AT user confirmed that fully restarting QZ **before loading a new training program** made the treadmill start reliably. Reconnect the treadmill and verify that the intended program has loaded before starting. Test at low speed with the physical safety stop accessible.

This is a workaround confirmed on the tested build, not a guarantee that every treadmill startup issue has the same cause. A separate experimental setting was being tested; no claim is made about that setting or other builds.

## A GPX route makes my bike's resistance too high on climbs. Can I make it easier?

If QZ controls your bike using gradient commands, changing **Resistance Gain** may not scale the gradient sent to the bike. Instead, try QZ's local virtual gears:

1. Under **QZ Settings > Tiles Options**, enable the **Gears** tile.
2. Start the GPX route with automatic resistance control enabled.
3. While riding at a comfortable effort, press **Gear −** gradually and check whether the physical resistance decreases on the same uphill section.

On compatible bikes using gradient-based local virtual gearing, downshifting reduces the effective gradient sent to the trainer; it does not change the elevation profile of the GPX file. This is separate from changing the reported watts with Watt Gain.

A Toputure TEB5 rider reported that everything worked after receiving these instructions together with a separate MyWhoosh power-setting correction. This is a confirmed configuration workaround for that setup, not a guarantee that every trainer uses the same gradient/gear control path. See [local virtual gear controls](zwift.md#can-i-use-qzs-on-screen-virtual-gear-buttons-without-zwift-click-or-running-zwift).


## Can QZ show the speed I need to reach a target average at a specified workout time?

In a build containing [PR #5539](https://github.com/cagnulein/qdomyos-zwift/pull/5539), now merged into master, enable one or more of the three **Required Speed (Target Average)** tiles in **Settings > Tiles Options** (the additional tiles have suffixes **2** and **3**). Tap each tile to set its own desired average speed and total workout duration in minutes. QZ calculates the speed required over the remaining time from the distance already covered and session elapsed time, independently for each goal.

An Android test-build user initially confirmed the single tile and editing its goal during a run, and later explicitly confirmed that all three tiles appeared and worked. These tiles are advisory only: they do not command the treadmill. A displayed required speed may exceed your machine's limits or your safe running speed. The test confirms the feature in an Android build, not its availability in the stable store release.

## Can I run a fixed-resistance interval workout on a Hammer E3500 elliptical, including a Garmin workout adapted for an elliptical?

A **Hammer E3500** owner using QZ on iOS 2.21 confirmed automatic resistance changes with a simple workout created in QZ's **Workout Editor**.

1. In the QZ side menu, open **Workout Editor** and select **Elliptical**.
2. Create two short intervals, for example one minute at resistance level 3 followed by one minute at level 5. Use levels suitable for your own machine.
3. Select **Save & Start**, start the QZ session and enable automatic resistance control. Check that the actual resistance changes at the interval boundary.

The owner also confirmed today's Garmin workout appeared after enabling **Enable Garmin Upload** alongside **Fetch Garmin Workouts on Startup** (see [Garmin setup](integrations.md#how-do-i-download-todays-garmin-connect-workout-into-qz-or-upload-a-completed-qz-workout-without-pairing-my-garmin-watch)). A heart-rate-based running workout can import with a flat resistance graph because it contains heart-rate targets rather than explicit resistance levels. For a fixed-resistance elliptical session, create or load a workout in the editor, select Elliptical, preserve the interval durations and assign explicit resistance values. Remove HR targets if fixed resistance, rather than HR-based control, is intended. Save the result under a different name. The editor supports elliptical device profiles and resistance targets; editing that specific Garmin workout was not tested. See the [Workout Editor guide](../workout-editor.md).
