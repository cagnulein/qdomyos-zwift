# Zwift and virtual gearing

## Can I shift up and down with only one Zwift Click V2 right controller?

Yes. When QZ connects directly to a **right Zwift Click V2** controller, its **Shift Up** button follows the existing **Right Shift Up** gear mapping, and its **B** button follows the existing **Right Shift Down** gear mapping. You do not need a second controller.

1. Enable **Zwift Click** and **Use Zwift Right Controller Only** under **Accessories > Zwift Devices Options**, then restart QZ. This mode connects only the right Click V2 without requiring a Zwift unlock.
2. In QZ's **Zwift Play / Click** gear-button mappings, set **Right Shift Up** to **Gear Up** and **Right Shift Down** to **Gear Down**.
3. Press **Shift Up** to increase the virtual gear and **B** to decrease it. Confirm the change on QZ's Gears tile.
4. You can select **Disabled**, **Gear Up**, or **Gear Down** independently for either mapping. The existing **Swap** setting reverses the directions.

**Right Shift Down** is reused for Click V2's **B** button. The right-only option is disabled by default, preserving the original discovery and button handling when off. It applies to the right Click V2 identified by its manufacturer data, not every Zwift Play/Ride controller. If **Get Gears from Zwift** is enabled, pair Click with Zwift instead of QZ; see the separate guidance below.

A Van Rysel D500 owner on the Android beta reported that both the right Click's + and B buttons initially shifted up. After explicitly setting **Right Shift Up (RS1) = Gear Up**, **Right Shift Down (RS2) = Gear Down**, keeping right-only mode on and **Swap** off, the owner confirmed correct shifting. The first press after several idle minutes could still be missed. This confirms the mapping workaround, not a fix for idle reconnection or MyWhoosh's own displayed gear number.

When QZ connects directly to the **right Click V2**, it can reboot the controller proactively with a single reset command after about 55 seconds without an incoming controller notification. QZ then reconnects and restores the BLE subscriptions and handshake. This is a workaround for the controller's idle timeout, **not** a continuously maintained connection: a gear change during the short reboot may be missed. The idle reset and reconnect workaround only runs when **Use Zwift Right Controller Only** is enabled. The behavior is awaiting hardware validation; if it fails, send a debug log covering at least two minutes idle and the reconnect.


## Can I use keyboard shortcuts to change QZ virtual gears?

Yes. When QZ is running on a computer with a keyboard, open **QZ Settings > Tiles > Keyboard Shortcuts**, enable keyboard shortcuts, and assign keys to **Gears +** and **Gears -**. Pressing those keys changes QZ's virtual gear in the same way as the on-screen gear controls.

The shortcut fields are available in QZ's current settings UI, and the assigned keys invoke QZ's gear-increase and gear-decrease actions. This controls QZ's virtual gearing; it does not send a gear command directly to ROUVY.

## Zwift Click v2 disconnects or freezes about one minute after QZ connects on iOS. What should I try?

When using the Zwift Click v2 handshake workaround on iOS, do not leave the official Zwift app as soon as the controllers first appear connected.

1. Open the **full official Zwift app** (not Zwift Companion) and pair the trainer and Zwift Click v2 controllers.
2. Keep Zwift open for longer before closing it. Allow **at least about 3 minutes** rather than only a few seconds.
3. Then continue with the normal QZ connection procedure.

In confirmed support cases, waiting about three minutes in Zwift before continuing prevented the Click v2 controllers from freezing or disconnecting after roughly 60 seconds in QZ. In a separate confirmed case, performing the pairing/unlock step in the full Zwift app worked after using Zwift Companion had not resolved the issue.

This procedure also applies to a different symptom on **Zwift Ride handlebars**: both controllers may show solid blue LEDs and vibrate when QZ changes gears on screen, yet their physical buttons do not reliably shift. A rider using QZ 2.21.6 on iPhone with two Ride controllers (firmware 1.4.2, hardware D.0) confirmed that closing QZ, connecting both controllers to the full Zwift app for about three minutes, closing Zwift and reopening QZ restored both controllers. Test the physical buttons against the QZ Gears tile before opening the receiving training app.

**Zwift Ride shifts up but not down (or only one controller responds):** If both directions work using QZ's on-screen Gears buttons but one direction fails on the handlebars, test the controller connection before changing the trainer or gear table. For MyWhoosh, keep **Zwift Play** enabled, **Zwift Click** disabled, and **Get Gears from Zwift** disabled. Fully close QZ and MyWhoosh, connect both Ride controllers in the full Zwift app for at least 3 minutes, then fully close Zwift and reopen QZ with both controllers awake. Test the physical shift buttons against the QZ Gears tile before starting MyWhoosh. A rider with Zwift Ride and a Wahoo KICKR CORE 2 confirmed that the recommended configuration and troubleshooting resolved this symptom. The exact individual step responsible and the suspected controller lock were not independently verified.

An active Zwift subscription is not required for this handshake procedure; a Zwift account that can reach the pairing flow is sufficient.

## Why can't Zwift find QZ or Wahoo KICKR 0000 when QZ is in the background on iOS?

On iPhone, **initial discovery** of QZ's virtual trainer can behave differently from keeping an **already-paired** connection alive. If Zwift's pairing screen does not list **QZ** (Bluetooth) or **Wahoo KICKR 0000** (Wahoo Direct Connect / Wi-Fi), try this confirmed workaround:

1. Open QZ on the iPhone and make sure it has connected to the physical trainer. Enable the virtual-device transport you want to use.
2. For a **two-device setup**, **leave QZ in the foreground** while opening Zwift's pairing screen on the receiving device.
3. When QZ / Wahoo KICKR 0000 appears, pair it to Zwift as the appropriate **Power Source** and **Controllable** device (and cadence if offered).
4. Only after pairing succeeds, put QZ in the background. With **iOS Background Keep Alive** enabled under **Experimental Settings**, check that power, resistance control and any virtual shifting still work during a short test.

**Why:** iOS does not advertise a Bluetooth peripheral's local name when its app is in the background, and background service UUID discovery is restricted. Wahoo Direct Connect uses **Bonjour/mDNS over Wi-Fi**, not BLE advertising, but its discovery responses also depend on QZ being allowed to execute and access the local network. **iOS Background Keep Alive may help keep an established session running; it is not a guarantee that Zwift can discover a new virtual trainer in the background.** In a confirmed support report, existing Zwift pairing worked with QZ backgrounded, but first-time discovery required returning QZ to the foreground, even with Keep Alive enabled.

**If a ride disconnects at a Zwift Meetup transition:** In a confirmed two-device iPhone setup, keeping QZ in the foreground for the entire ride prevented the previously reported dropout when entering the Meetup; Zwift also continued recording after the Meetup ended. If QZ and Zwift run on different devices, keep QZ visible during the ride rather than assuming an established connection will survive background execution. This confirms connection continuity, not the saving of a separate pre-Meetup activity by Zwift.

This concerns the **virtual trainer's discovery** and connection continuity, not the separate Zwift Click v2 controller keepalive/handshake.

For the **newer QZ iOS beta**, QZ and Zwift can also run **on the same iPhone or iPad** by enabling **Experimental Settings > iOS Background Keep Alive**. See the [iOS same-device FAQ](ios.md); the initial-discovery caution above still applies.

## Zwift shows a "Secure Your Connection" popup when pairing to QZ on an iPad. What should I try?

If Zwift detects the iPhone running QZ over Bluetooth but Power Source and Cadence remain on **Connecting**, Resistance is unavailable, or Zwift repeatedly asks for a secure connection, try QZ's Wahoo Direct Connect (DIRCON) virtual trainer over Wi-Fi instead of the phone's Bluetooth entry.

1. On the iPhone running QZ, enable **Experimental Settings > Wahoo DIRCON**, restart QZ, and ensure the physical trainer is connected and live power/cadence are available in QZ.
2. Keep QZ in the foreground and make sure the iPhone and iPad are on the same local Wi-Fi network.
3. In Zwift on the iPad, unpair the existing phone Bluetooth entries. Open the **Power Source** device list, select **All**, and look for **Wahoo KICKR 0000** with the Wi-Fi connection icon.
4. Pair this virtual trainer as **Power Source**, **Resistance/Controllable**, and **Cadence** if offered. If your Zwift Click was already paired directly to Zwift, keep that controller connection unchanged.

**Confirmed workaround (December 2026):** A Wahoo KICKR v4 rider using QZ on an iPhone reported that switching to the DIRCON configuration resolved the pairing issue. The secure-connection popup had appeared on the iPad but not on the second iPhone used to run Zwift. This is a confirmed workaround for that setup, not proof of a universal iPad issue or of the underlying cause of the Bluetooth pairing failure.

If the problem persists, report whether the popup also appears on another Zwift device, the iOS/iPadOS and Zwift versions, whether the Wi-Fi virtual trainer appears under **All**, and a QZ debug log covering the pairing attempt.

## Zwift on Windows cannot find QZ as Wahoo KICKR 0000 over Wi-Fi. What should I try?

When QZ is connected to the physical trainer but Zwift on Windows lists only the phone's Bluetooth device name, or cannot connect to that entry, check the **Wahoo Direct Connect (DIRCON) Wi-Fi** path separately. The phone's Bluetooth name and **Wahoo KICKR 0000** are different virtual-trainer transports.

1. Keep QZ connected to the physical trainer with live power/cadence, enable **Experimental Settings > Wahoo DIRCON**, and leave QZ running in the foreground. Put the phone and Windows PC on the same local Wi-Fi/LAN; temporarily disable a phone VPN if present.
2. On Windows, open Command Prompt and run the following command. If `dns-sd` is unavailable, install Apple's **Bonjour Print Services for Windows** and retry:

   ```cmd
   dns-sd -B _wahoo-fitness-tnp._tcp local.
   ```

3. Allow roughly 30 seconds for discovery. If a Wahoo KICKR service appears, note its **exact instance name**, press Ctrl+C, and resolve it (replace the example with the name actually listed):

   ```cmd
   dns-sd -L "Wahoo KICKR 0000" _wahoo-fitness-tnp._tcp local.
   ```

   This displays the advertised host and TCP port. If no service appears, investigate the local network's Bonjour/mDNS discovery (including Wi-Fi isolation and local security software) rather than assuming the Bluetooth entry is the Wi-Fi trainer.
4. If Bonjour discovers the service but **Zwift does not show Wahoo KICKR 0000**, fully close Zwift, temporarily **turn off Bluetooth on the Windows PC**, reopen Zwift, and allow up to a couple of minutes for its pairing search. On Zwift's full device list, look for **Wahoo KICKR 0000** and pair it as **Power Source** and **Controllable**, then test live power and resistance.
5. **Turn Windows Bluetooth back on** and restart Zwift to verify that the Wi-Fi pairing still works, especially if you use Bluetooth accessories. This is a temporary comparison, not a recommendation to ride with Bluetooth permanently disabled.

**Confirmed support result:** On a QZ Android-phone-to-Windows setup, Zwift initially saw only the phone's Bluetooth name despite DIRCON being enabled; reinstalling Zwift had not helped. After the `dns-sd` checks and one Zwift restart with Windows Bluetooth off, Wahoo KICKR 0000 appeared after about two minutes and worked in a ride. A subsequent restart with Bluetooth restored found the trainer almost immediately.

**The root cause is unproven.** Stale discovery or cached state is a possibility, but the result does **not** establish that `dns-sd` flushes a cache or that toggling Bluetooth alone fixes every case. See [DIRCON/Wi-Fi diagnostic intake](../support-diagnostics/virtual-device-settings.md) if discovery, TCP reachability, or pairing still fails.

## Zwift says my trainer does not support virtual shifting, but Zwift Click V2 steering and navigation work. What should I try?

If Zwift Click V2 is paired to Zwift and its steering and menu buttons work, but shifting triggers a message that the trainer does not support virtual shifting, check the virtual trainer connection before resetting or reinstalling QZ.

1. Connect the physical trainer to QZ and confirm live metrics.
2. Enable **Experimental Settings > Wahoo DIRCON** and **Zwift Options > Get Gears from Zwift** in QZ, then restart QZ if needed. Keep the Click V2 controllers paired directly to Zwift, not QZ (disable QZ's direct Click/Play controller options).
3. Keep the QZ device and the Zwift computer on the same local network. In Zwift's pairing screen, unpair the existing Power Source and Controllable entries, select **All**, and choose **Wahoo KICKR 0000** over Wi-Fi/DIRCON for both roles, rather than the phone's Bluetooth entry or the physical trainer.
4. Test virtual shifting in a free ride. If the Wi-Fi trainer is missing, follow the [Windows DIRCON discovery troubleshooting](#zwift-on-windows-cannot-find-qz-as-wahoo-kickr-0000-over-wi-fi-what-should-i-try) above.

**Confirmed fix (December 2026):** A rider using a Wahoo KICKR v5, QZ 2.22.0 on Samsung Android, Zwift 1.126.0 on Windows and Zwift Click V2 reported that enabling both settings and selecting Wahoo KICKR 0000 over Wi-Fi restored virtual shifting completely. No QZ reinstall, settings reset or new build was reported as necessary. This confirms the combined configuration, not which individual setting or connection caused the original failure.

## QZ and Zwift show different virtual gear numbers. How can I keep them aligned?

When QZ is handling a custom virtual gear table and Zwift is also showing its virtual gear UI, enable QZ's **Align Gear** option so QZ can follow the gear number reported by the virtual bike connection instead of letting the two displays drift apart.

1. Configure and enable the **Custom Gear Table** in QZ.
2. Under the **Zwift Options**, enable **Align Gear**.
3. If you want a 24-step evenly spaced virtual gear range, select the built-in **Reality Bender (24 even spaced)** gear profile.
4. Reconnect QZ and Zwift and verify that shifting changes the gear number on both sides together.

The alignment logic is active when both the custom gear table and the Zwift gear-alignment setting are enabled. QZ then reads the current gear from its virtual bike and synchronizes the local gear to it.

If QZ stops at a smaller number of gears while Zwift continues higher, check the selected custom gear profile as well as **Align Gear**. In a confirmed support case, gear alignment made QZ and Zwift shift together, and selecting the 24-step Reality Bender profile resolved the remaining mismatch in available gear range.

If climbing feels unexpectedly hard even in Zwift's lowest gear, enable the **Gears** tile in QZ and compare both gear numbers before changing resistance gains. In a confirmed Wahoo KICKR case, Zwift showed gear 1 while QZ was actually using gear 14; matching the 24-gear configuration and synchronizing the gears restored normal shifting. If Zwift starts a ride in gear 8 but QZ starts in gear 1, set **Default Gear** in QZ's **Bike Options** to match the starting gear (8 in this setup). Check the two displays again at the beginning of the next ride.

## Zwift auto-incline works for one rider account but not another. Can QZ support multiple Zwift accounts?

Yes. QZ's Zwift API auto-incline uses the Zwift credentials configured in QZ, so the credentials must match the Zwift rider whose session QZ should follow.

If more than one person uses the same QZ installation, create a separate QZ profile for each rider and store that rider's Zwift credentials in the corresponding profile:

1. Configure the first rider's Zwift username and password under **Zwift Options**.
2. Save that configuration as a QZ profile.
3. Create or save a second profile for the other rider and enter the second rider's Zwift credentials there.
4. Before starting the session, load the QZ profile that belongs to the rider who will use Zwift, then restart QZ if prompted.

This keeps the rest of the device configuration reusable while allowing QZ to authenticate against the correct Zwift account for API-based auto-incline.

QZ's current implementation reads the configured `zwift_username` and `zwift_password` when authenticating to Zwift, and QZ profiles save the current settings as separate configurations.

## How should I configure Chainring Size, Cog Size, and the Virtual Gear Table on a Wahoo KICKR?

When QZ virtual gearing is used with a Wahoo KICKR, **Chainring Size** and **Cog Size** describe the **physical gear that the bike is actually left in on the trainer**. They are not the virtual drivetrain you want to simulate.

For example, if the chain is physically on a 36-tooth front chainring and a 14-tooth rear sprocket while QZ handles all shifting:

- set **Chainring Size = 36**;
- set **Cog Size = 14**;
- leave the mechanical drivetrain in that physical gear during the ride.

Define the gearing you want to simulate in the **Virtual Gear Table**. Each active row contains the virtual chainring and rear-cog combination for that virtual gear. For a simple 1x drivetrain, keep the same virtual chainring in each row and enter the desired cassette sprocket sizes.

QZ uses the physical Chainring/Cog values as the reference ratio, compares each virtual gear-table ratio with that reference, and derives the virtual wheel circumference sent to the KICKR.

For a KICKR setup where the goal is to reproduce real chainring/cassette ratios, keep **Without Wheel Diameter Protocol** disabled. In the normal Wahoo path, QZ sends a wheel-circumference command whenever the virtual gear changes. Enabling **Without Wheel Diameter Protocol** switches to a different resistance/grade-based method instead.

**Virtual Wheel Size** is the base circumference used in the calculation. Start by configuring the correct physical reference gear and virtual gear table first; use Virtual Wheel Size only if you intentionally want to scale the overall gearing feel.

This physical reference does not need to change when switching between training apps such as Zwift and ROUVY, as long as the bike remains in the same mechanical gear.

## My Wahoo KICKR gearing feels different in other apps after using QZ. How can I restore it?

With **Without Wheel Diameter Protocol** disabled, QZ writes a calculated wheel circumference to a compatible Wahoo KICKR when connecting and can update it when virtual gears change. The trainer can retain that value after QZ closes, which may change the gearing feel in other apps.

To stop QZ changing the stored circumference and reset it:

1. In **QZ Settings > Bike Options > Wahoo Options**, enable **Without Wheel Diameter Protocol**. QZ then handles virtual shifting through grade-based control rather than wheel-circumference writes.
2. **Connect the trainer to QZ** and confirm it is connected.
3. In the Wahoo virtual-gearing settings, tap **Restore Default Setting to the Trainer**. This writes a fixed **2070 mm** circumference to the trainer; it **does not recover your previously stored value**.
4. Check the gearing again in the other training app.

**Important:** The restore button only sends a command while a compatible Wahoo trainer is connected to QZ. If it is disconnected, the button silently does nothing. If you want to set a particular circumference instead, some riders report adjusting wheel size in the **Wahoo app's trainer settings**.

On newer QZ versions, the first connection can ask whether QZ may change the trainer's wheel circumference. Choosing **No** enables **Without Wheel Diameter Protocol**; choosing **Yes** allows the usual circumference-based virtual gears. Selecting No does *not* itself reset any value left on the trainer from an earlier session.

## Zwift Ride or Play shifts more than one virtual gear per press. What can I try?

In QZ's Zwift Play/controller settings, enable **Buttons debouncing** and reconnect the controllers. This option filters repeated button/shift events that can otherwise cause multiple gear changes from a single press. Test with deliberate individual presses before changing other gearing settings.

The setting is implemented in the Zwift Ride/Play controller input handling and covered by controller tests. It is not a fix for an incorrect gear table or for mismatched gear numbers between Zwift and QZ; those are separate settings.

A Van Rysel D500 owner using Zwift Click with an Android nightly containing the FTMS simulation gear replay fix subsequently confirmed both single-step shifting and a working resistance response after enabling **Settings > Accessories > Zwift Devices Options > Buttons debouncing** and restarting. The controller debounce is separate from the [Kinomap resistance-response fix](integrations.md#can-i-use-zwift-ride-virtual-gears-with-kinomap-through-qz).

## My lowest virtual gear feels too hard or each shift changes resistance too much. Can I use smaller gear steps?

For QZ's **local virtual gearing**, try reducing **Gears Gain** under **QZ Settings > Bike Options** from **1.0** to **0.2**. Save the setting and test individual gear-up and gear-down presses.

The current code uses Gears Gain to control the step applied to local gear changes. **Custom Gear Table** and **Zwift Gear Ratio** modes instead use whole-gear steps, so the same adjustment does not apply to those modes. Gears Gain does not directly change your physical chainring/cog settings. A support user explicitly confirmed that **0.2** helped with an overly hard low-gear experience.

## Should Zwift Click pair to Zwift or QZ when using "Get Gears from Zwift"?

**Pair Zwift Click directly to Zwift** when Zwift is responsible for virtual shifting and QZ is bridging the trainer. In this configuration, QZ receives gear changes from Zwift; QZ should not also try to take ownership of the same Click/Play controllers.

1. Connect the physical trainer to QZ and confirm that power and cadence update on the QZ dashboard.
2. Under **QZ Settings > Accessories**, disable **Zwift Click** and **Zwift Play**. Those options are for connecting the controllers directly to QZ.
3. Under **QZ Settings > Zwift Options**, enable **Get Gears from Zwift**. Restart QZ when prompted.
4. In Zwift, pair the **QZ virtual trainer** (often shown as **Wahoo KICKR 0000**) as the **Power Source**, **Cadence**, and **Controllable/Resistance** device. Select QZ's forwarded heart-rate source in the Heart Rate field if desired. Do not substitute the physical trainer for just one of the trainer roles, as that bypasses QZ for that role.
5. Pair **Zwift Click to Zwift itself**, rather than pairing the controller to QZ.

QZ's settings UI explicitly warns that enabling **Get Gears from Zwift** together with QZ's **Zwift Play/Click** controller options can cause conflicts, and offers to disable those options. If using Zwift on **Apple TV** over QZ's Wi-Fi/DIRCON virtual-trainer connection, this setup also leaves the Apple TV's Bluetooth connection available for Zwift Click; see [Apple TV/Wi-Fi bridging](integrations.md).

A rider with a **Wahoo KICKR v5 and physical Cog**, QZ on an iPhone and Zwift on a Mac, confirmed that the trainer and controllers worked with this configuration. This confirms that setup, not every KICKR model or all workout/control modes.

**This is not the MyWhoosh setup.** For MyWhoosh with QZ/OpenBikeControl, the Click normally connects to QZ and **Get Gears from Zwift** is disabled; see [MyWhoosh](mywhoosh.md). The specific reports of disappearing Click controllers or overly strong resistance in Zwift were still being investigated, so this is code-verified configuration guidance rather than a claimed confirmed fix for those symptoms.

## Why did Zwift become slower after I lowered Watt Gain, even though Speed Gain is still 1?

**Watt Gain scales the power that QZ reports**, not how hard the bike physically feels. For example, **Watt Gain = 0.6** turns a 200 W reported reading into approximately **120 W** (before any other applicable adjustments). QZ's watt-metric implementation applies that multiplier to positive power values.

When Zwift receives power from QZ, it uses that power along with its own ride physics to calculate the avatar's **virtual speed**. Lowering the reported power can therefore make the avatar slower, **even if Speed Gain stays at 1**. Speed Gain is a separate adjustment to a measured speed value; it is not a way to preserve Zwift's power-based virtual speed after changing Watt Gain.

For an accurate starting point:

1. Under QZ's **Advanced Settings**, restore **Watt Gain = 1.0** and **Watt Offset = 0**, unless you have a specific, measured calibration reason to use another value.
2. Confirm that QZ shows plausible power readings from the bike and that Zwift is connected to QZ as the power source.
3. If the bike has adjustable resistance but no mechanical gears, you can enable **QZ Settings > Tiles Options > Gears** to experiment with QZ's local virtual shifting. This changes the resistance/gearing experience; it does not require a physical cassette.

A support user reported much lower virtual speed after reducing Watt Gain, then reported that restoring **1.0** resolved the immediate issue. Do not change Watt Gain simply to manipulate a race result; it changes the power value delivered to the training app. For a broader explanation of console versus virtual speed, see [the public FAQ](../qz_faq_public.md).

**Why does a Watt Gain above 2 have no effect on my bike?** QZ's current watt-metric code applies the gain to positive power values only when the configured gain is no greater than **2.0** for bikes (the corresponding threshold for rowing is **5.0**). A setting of 2.5 on a bike can be saved but the multiplier is skipped, rather than clamped to 2. Watt Offset remains a separate adjustment. This is a verified code limit, not a diagnosis of a particular bike's power ceiling. Use a measured reference before changing the gain.

## Can I use QZ's on-screen virtual gear buttons without Zwift Click or running Zwift?

**Yes.** QZ includes local virtual gear controls on its dashboard. You do **not** need physical Zwift Click buttons, the Zwift app, or a Zwift subscription just to use these on-screen controls with a trainer that QZ can control.

1. Connect the physical smart trainer to **QZ** and verify that QZ's live metrics update.
2. Open **QZ Settings > Tiles Options** and enable the regular **Gears** tile to display the current virtual gear.
3. Enable **Gears Big Buttons** in the same settings section to show the large **Gear − / Gear +** controls on the dashboard.
4. Return to the dashboard and press Gear − / Gear + while pedalling. The displayed virtual gear should change; on a controllable and correctly configured trainer, check whether the physical effort changes appropriately.
5. If using MyWhoosh, run it on a **separate device** and connect it to QZ's virtual trainer. QZ local gear controls should not be confused with gear commands handled by MyWhoosh Link/OpenBikeControl.

The **Gears Big Buttons** setting and local gear up/down paths are present in the QZ settings and bike-control code. A support user explicitly confirmed successfully exposing the relevant controls, but this is **code-verified usage guidance**, not a claim that the user's particular trainer's resistance behavior was fully fixed.

For free rides on trainers using QZ's local virtual gears, use **Gears + / -**, rather than assuming the Resistance or Target Resistance tile is an interchangeable manual control. A Kettler C12 rider confirmed that the Gears controls changed the gear, physical effort and measured watts, while the Resistance controls had not produced the intended effect. You can hide the unused resistance tiles. This does not replace target-power control during ERG workouts.

If you prefer the **physical Zwift Click / Click V2 controller**, that is a separate Bluetooth pairing flow: enable **Zwift Click** under QZ Accessories, leave **Get Gears from Zwift** disabled when QZ owns shifting, and follow the official Zwift handshake procedure if required for Click V2. The physical **Zwift Cog** itself is a fixed sprocket, not a source of gear-button events.

## Zwift reads QZ power but does not change resistance on climbs. Can resetting its pairing help?

When QZ shows correct bike metrics and Zwift receives power and cadence but does not control resistance, check Zwift's **Controllable** pairing separately from its **Power Source** pairing.

1. Keep QZ connected to the physical bike and pair **QZ's virtual trainer** in Zwift as both Power Source and Controllable.
2. In **Zwift's own settings**, check **Trainer Difficulty**. Set it to **100%** for a diagnostic ride on a route with noticeable climbs. Lower values reduce the simulated gradient sent to the trainer; at 0% there is no gradient-based resistance change. This is separate from QZ's resistance gain and offset settings.
3. Remove and re-pair the saved Controllable device in Zwift if necessary, then test a short climb.
4. If Zwift still receives data but sends no gradient commands, reinstalling Zwift on the receiving iPad can be a last-resort reset. Re-pair QZ after reinstalling. You may need to restore local app settings or downloads.

**Confirmed workaround:** In one support case, QZ received normal bike data and Zwift read the metrics, but no new FTMS control commands arrived from Zwift on climbs. Reinstalling Zwift on the iPad restored gradient-based resistance changes. A stale pairing or app state is plausible, but the exact root cause was not proven. This does not address a separate failure of QZ to control the physical bike.

**Confirmed NordicTrack S22i workaround:** In a setup using QZ on the bike's Android console and Zwift on a separate iPhone via Wahoo Direct Connect, the bike did not follow Zwift's hills and manual incline changes returned to 0% while Zwift was connected. The rider confirmed that everything worked after checking Zwift's Trainer Difficulty as recommended (100%), following earlier QZ setup changes. Check this setting before reinstalling Zwift or changing additional QZ settings. Trainer Difficulty affects hill simulation, not whether a device is discoverable in the Controllable pairing list.

## Can Zwift Click v2 change QZ's target ERG watts without running Zwift?

**Yes, with a QZ build that includes standalone Click v2 target-power control** (confirmed in the Android Play Store **beta** during support testing). This is separate from virtual shifting in a training app.

1. Connect the physical trainer and the **Zwift Click v2** controllers to QZ. If the controllers need unlocking, complete the full-Zwift-app pairing procedure described in the Click v2 FAQ above, then close Zwift.
2. Leave other training apps disconnected from QZ's virtual device for this standalone test.
3. In **Settings > Tiles Options**, enable the **Target Power (T.Power)** tile.
4. On the QZ dashboard, set a target **above 0 W** using that tile to enter local ERG control.
5. Press **+** or **−** on the Click controllers. In the confirmed beta, each press increased or decreased the ERG target by **5 W**.

A rider initially found that the buttons did not change the target in the installed release; after updating to the Android beta, **both directions worked**. The **5 W step is fixed** in that tested implementation; there was no user setting for a different step size. Do not assume the same behavior when an external app (such as TrainerDay) owns the ERG target.


## Why does QZ show only 12 virtual gears when I use Zwift Click with my Wahoo trainer?

If QZ connects to Zwift Click and the buttons change gears but the available range is limited to **12 gears**, try the **Blender** profile under **QZ Settings > Bike Options > Wahoo Options**, then save and restart QZ. Check the displayed gear range and physical resistance response.

If a **single button press skips two gears**, that is a separate issue: enable **Buttons debouncing** in **Settings > Accessories > Zwift controller options** (see the debouncing FAQ above). In a confirmed support conversation, the rider reported the setup was working after receiving these two settings changes. The report did not isolate each setting independently, so verify both the displayed gear range and single-press behavior on your trainer.

## Do I need to install a physical Zwift Cog to use QZ virtual gearing with a Wahoo KICKR?

**No.** QZ's virtual gearing can change the trainer's resistance while your bicycle stays in one fixed **physical gear** on a conventional cassette. A physical Zwift Cog is optional, not a requirement for QZ's virtual gears.

Connect the KICKR to QZ, configure the physical **Chainring Size** and **Cog Size** to match the actual gear you leave the bike in, and configure the virtual gear table or gearing profile you want to use. Shift through QZ's on-screen gear controls or compatible Zwift Click/Play controllers. For apps such as MyWhoosh or ROUVY, let QZ own the controller unless you deliberately use an app-specific direct-controller integration. See the gear-table and controller-pairing FAQs above.

The distinction is between the **physical sprocket/cassette** and the **virtual gear ratio** that QZ applies to the trainer; the latter does not require special physical Zwift hardware.

## Can I make the 24 virtual gears non-linear for Zwift Click in ROUVY?

**Yes.** In QZ, open **Custom Gear Table**, enable **Enable Custom Gear Table**, and edit the **Offset** for each of the 24 gears. The default offsets are linear (gear 1 = 1, gear 2 = 2, and so on), but you can make climbing gears closer together and use larger steps for higher gears. Use **Reset to Linear Defaults** to undo your custom progression.

These are **QZ resistance/inclination/slope offsets**, not literal front-chainring and rear-sprocket ratios; tune them gradually to reproduce the *feel* of your bike. When the custom table is enabled, each gear press moves one table row: **Gears Gain does not scale the spacing** between custom rows. With Zwift Click connected **directly to QZ** while riding in ROUVY, leave **Get Gears from Zwift** disabled; that option is for gear events coming from Zwift. You can save a QZ profile before experimenting so you can restore your previous configuration.

For a larger step in grade-based local shifting (for example with **Without Wheel Diameter Protocol** enabled on a KICKR), you can space offsets further apart, such as 1, 3, 5 instead of 1, 2, 3. Keep the remaining active rows in ascending order to avoid a sudden drop at the first unedited row. Test at an easy cadence and return to the linear defaults if the steps are too large. Larger offset spacing does not guarantee a proportional increase in watts.

The 24 editable offsets, non-linear mapping, and whole-row gear steps are verified in QZ's `customgears.qml` and `bike.h` code. The support conversation established the configuration guidance but did **not** yet confirm the rider's final custom table.

## Where is the Gears tile in Spanish, and does its default value of 26 mean 26 gears?

In a Spanish-language QZ interface, the **Gears** tile is named **Marchas**. It is **not** the **Resistencia** (Resistance) tile.

1. Open **Settings > Tiles Options** (in Spanish, **Ajustes > Opciones de mosaicos**).
2. Scroll down past **Watt/Kg** (**Vatios/kg**) to **Gears** (**Marchas**) and enable it.
3. The number shown in that setting (normally **26**) is the **tile's display-order index**, **not** the number of available virtual or physical gears. You do not need to change it to match a bike with ten gears.
4. Return to QZ's dashboard, find the **Marchas** tile, pedal gently and use **+ / −** to test whether the bike's physical effort changes. If you cannot see the tile, scroll down on the dashboard.

The tile-order meaning and default value of 26 are verified in QZ's `settings-tiles.qml` and `qzsettings.h`; the Spanish translation **Marchas** is in the app's translation file. A BKOOL Smart Bike rider explicitly confirmed that the on-screen gear controls changed the gears after enabling the correct tile.

## Can I use Zwift Ride handlebars and a Wahoo KICKR CORE 2 in QZ without another Zwift subscription?

**Yes.** QZ supports the Zwift Ride handlebar button protocol through its **Zwift Play** controller path, so it can handle local virtual shifting without a second Zwift account or a separate cycling app.

1. Connect the **KICKR CORE 2** to QZ and check that power and cadence update.
2. In **QZ Settings > Accessories**, enable **Zwift Play** for the Zwift Ride handlebars.
3. Disable **Get Gears from Zwift**, because QZ must handle the shifts locally rather than wait for commands from Zwift.
4. Restart QZ with the handlebar controls awake. Enable the **Gears** dashboard tile under **Tiles Options** if it is hidden.
5. Press the handlebar shift buttons and confirm that QZ's gear number changes and the trainer's resistance responds.

QZ alone can show and record workout metrics and control the trainer; a virtual-world app is optional. If you later use MyWhoosh or another training app, follow its separate pairing guidance. **This is code-verified setup guidance**, not a claim that the particular rider's final test was already confirmed.

## Zwift automatic incline stopped working while QZ's MyWhoosh option was enabled. What should I check?

If you are currently using **Zwift** rather than MyWhoosh, check QZ's **Experimental Settings** for an enabled **MyWhoosh compatibility** option. Disable that option, save the settings, restart QZ and reconnect Zwift, then test automatic incline on a short route.

A rider explicitly confirmed that **Zwift automatic inclination started working again after disabling the MyWhoosh option**. This is a targeted workaround for a setup where the MyWhoosh option was enabled; it does not imply that every Zwift incline problem is caused by that setting. Re-enable MyWhoosh-specific functionality when you switch back to a MyWhoosh workflow that requires it.

## Both buttons on my right-hand Zwift Click V2 shift up in QZ. What should I check?

If your build offers **Right Controller Only** mode and it is already enabled, keep it enabled and check the separate button mappings under **Settings > Accessories > Zwift Options**. Set **Right Shifter Up (RS1)** to **Gear Up** and **Right Shifter Down (RS2)** to **Gear Down**, then restart QZ. If both mappings are set to **Gear Up**, both actions increase the virtual gear. Correcting these mappings restored up/down shifting in a confirmed right-hand Click V2 setup.

## QZ detects my Click presses, but my Saris/CycleOps Hammer H2 does not change resistance. What setup worked?

For this trainer, try the confirmed **Zwift-connected** setup rather than judging control only from a standalone QZ test:

1. Keep QZ's **Saris/CycleOps Hammer trainer** option enabled.
2. Under **Settings > Bike Options > Wahoo Options**, enable **Without Wheel Diameter Protocol**, then fully restart QZ.
3. Connect the H2 and Click to QZ. In Zwift, select **QZ's virtual trainer** as both **Power Source** and **Controllable / Resistance**, not the physical H2 directly.
4. Pedal in a free ride and check physical effort both when shifting QZ gears and when the route changes gradient.

An H2 rider explicitly confirmed working virtual shifts and hill resistance with this setup after standalone QZ gear/resistance tests still failed. The current driver uses a different control path when a training app is connected; enabling the setting alone does not establish that standalone resistance control works. This is a confirmed H2 workaround, not a recommendation to change every Wahoo/Saris trainer's configuration.

## QZ displays treadmill incline, but Zwift does not record it. Which running speed source should I select?

When QZ offers several virtual running devices, select its **Wahoo TREAD** virtual device as the running speed source in Zwift, instead of selecting the phone's generic running sensor or a physical footpod directly. A Toorx 3500 user running QZ on an iPhone and Zwift on an iPad confirmed that incline transmission worked after changing this pairing. The same setup also used QZ's Garmin Bluetooth running sensor separately for the watch.

If testing Zwift alone, close other receiving apps and verify the chosen virtual device and the resulting Zwift activity. This concerns incline sent **from QZ to Zwift**, not the separate Zwift-to-treadmill automatic incline control feature. Simultaneous recording on the Garmin and Zwift was not independently confirmed in this case.

## Can I use Shimano Di2 hood buttons for QZ virtual shifting?

Yes, on a QZ build containing the merged [Shimano Di2 D-FLY controller integration (#6059)](https://github.com/cagnulein/qdomyos-zwift/pull/6059).

1. In Shimano E-TUBE Project, assign one hood button to **D-FLY Ch1** and one to **D-FLY Ch2**, then completely close E-TUBE so QZ can connect to the wireless Di2 unit.
2. In QZ settings, open **Shimano Di2 Options**, enable **Shimano Di2 (D-FLY)** and restart QZ.
3. Connect the trainer to QZ, enable the **Gears** tile and check the gear number when pressing the hood buttons. Ch1 shifts up and Ch2 shifts down; enable **Swap Ch1 / Ch2** if you prefer the opposite direction.

The buttons control QZ's virtual gears, not the physical derailleur configuration. A long press counts as one shift. The implementation was tested on an Ultegra R8100 Di2 (RD-R8150) with QZ on Android, a Saris H3 and Zwift. Other groupsets and iOS hardware behavior are not established by that test. Use a build containing the change and compatible wireless D-FLY hardware.

## What does the Zwift Treadmill Climb Portal option do?

**Settings > Zwift Options > Zwift Treadmill Climb Portal** is a screen-reading (OCR) option, not an incline multiplier. The Windows OCR implementation selects a dedicated Climb Portal screenshot-processing script instead of the normal incline OCR script. Android also has a Zwift screen-capture OCR path; this option is not a general requirement for receiving incline data from Zwift over another connection.

If QZ already receives automatic incline from Zwift without OCR, leave **Zwift Treadmill Climb Portal** off. An iPhone/iPad setup owner explicitly confirmed that enabling it stopped incline response in Zwift's Climb Portal and disabling it restored control. Restart QZ after changing the setting.

For grade scaling, use **Zwift Inclination Gain** in **Advanced Settings** instead: 1 leaves the received grade unchanged, while 0.5 halves it. The same owner reported matching the displayed Climb Portal grade at gain 1 but using gain 0.5 on normal courses; these are setup-specific values, not universal targets. Check the [incline gain and offset guidance](treadmill-troubleshooting.md#zwift-incline-through-qz-feels-about-twice-as-steep-as-expected-what-should-i-change) and verify small changes safely. Separate [QZ profiles](profiles.md) can retain different gain settings if needed.

## QZ finds my trainer but not Zwift Click V2. Can the timing of the Bluetooth scan matter?

When QZ owns the controller rather than Zwift, enable **Zwift Click** under **Accessories > Zwift Device Options** and leave **Get Gears from Zwift** disabled. If the trainer connects but the Click is missing:

1. Fully close QZ, Zwift, MyWhoosh and any Bluetooth scanner or other fitness app that could hold the controller.
2. Keep one Click V2 close to the phone and wake it by pressing a button immediately before launching QZ. Leave the second controller asleep while testing one at a time.
3. Open QZ immediately and continue pressing the Click buttons during the first **10–15 seconds** of device discovery.
4. After the trainer connects, check whether QZ recognizes the Click and whether its local gear tile changes with button presses.

A Wahoo KICKR CORE 2 owner on Android beta **2.22.0-internal.25** confirmed that this timing restored Click recognition and gear changes. The trainer's missing metrics had already been resolved separately by [removing the old Android pairing](bike-troubleshooting.md#my-wahoo-kickr-is-detected-but-will-not-connect-or-provide-metrics-could-an-old-bluetooth-pairing-be-involved). Long-session stability and external-app control were not yet established. If QZ cannot see the Click at all, an independent Bluetooth scan can help distinguish discovery from connection problems; disconnect the scanner before retrying QZ.

## Can I keep the Gymstick Racer's physical resistance buttons working in Zwift without automatic hill resistance?

Yes. On Zwift's Paired Devices screen, keep the **Gymstick Racer SB-RCR** paired as Power Source and Cadence, but disconnect it from the **Resistance / Controllable** role. A Gymstick owner confirmed this was sufficient to prevent Zwift overriding manual resistance changes, without using QZ.

If you also want QZ to bridge the bike, QZ's FTMS driver recognizes the `FS-SB-RCR` model and preserves its native resistance levels (see [PR #5331](https://github.com/cagnulein/qdomyos-zwift/pull/5331), merged into master). Connect the physical bike to QZ, disable **Auto Resistance** in QZ, then pair QZ's virtual bike as Power Source and Cadence in Zwift, leaving Resistance disconnected. This is code-verified configuration guidance; the owner confirmed the direct Zwift workaround, not a separate QZ bridge test. Neither setup follows Zwift hill or ERG resistance targets automatically.

## Do I need Zwift's Climb Control pairing when QZ uses Zwift API auto-incline?

No. In **Zwift Options**, configure the Zwift account used for the current run and enable **Zwift Treadmill Auto Inclination**. QZ's API-based treadmill mode reads the route information from Zwift and computes the gradient for QZ's own incline control, independently of pairing a treadmill under Zwift's **Climb Control**. Use this mode on supported Android/iOS builds with a treadmill that accepts QZ incline commands; it is intended for routes rather than Zwift workouts.

A Sole F85 owner confirmed that the treadmill physically raised and lowered during a short Zwift run with iOS QZ build **1848**, even though the treadmill was not paired under Climb Control. QZ supplied speed and a separate Garmin supplied cadence in Zwift. This confirms the API-based control workflow in a short hardware test; reliable incline throughout longer runs was not established. Do not rely on this test as proof that the F85 supports direct Zwift Climb Control pairing.
