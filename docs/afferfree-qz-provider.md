# Shared AfferFree equipment provider in QZ

QZ exposes the unmodified AfferFree 0.3.0 `IAfferFree`/`IMetricsListener` wire contract
at `org.cagnulen.qdomyoszwift/org.afferfree.QzAfferFreeService`, action
`org.afferfree.client.EQUIPMENT`. It is a read-only Original Bike provider. All motor,
target-power, homing, calibration and Tread methods throw `UnsupportedOperationException`.
The private SensorData service is never exported.

## Client discovery

The existing upstream `AfferFree.intent()` remains scoped to the standalone app.
Existing applications using that intent alone do not automatically discover QZ.
Clients can adopt the MIT-licensed `org.afferfree.client.AfferFreeProviders` helper
alongside the upstream AfferFree client classes/AIDL. The helper is included in this
PR and its upstream provenance and modifications are recorded in the source lock.
No code change or installation is required from the QZ rider.

Declare package visibility and the providers' normal read permissions:

```xml
<uses-permission android:name="org.afferfree.permission.BIKE" />
<uses-permission android:name="com.spop.poverlay.permission.AFFERFREE" />
<uses-permission android:name="org.cagnulen.qdomyoszwift.permission.AFFERFREE" />
<queries>
    <package android:name="org.afferfree" />
    <package android:name="com.spop.poverlay" />
    <package android:name="org.cagnulen.qdomyoszwift" />
</queries>
```

```java
Intent intent = AfferFreeProviders.findEquipment(context);
if (intent != null) context.bindService(intent, connection, Context.BIND_AUTO_CREATE);
```

Use `IAfferFree.Stub.asInterface(binder)`, subscribe an `IMetricsListener`, and check
`AfferFree.isFresh(sample)` at the point of use. `getLatest()` returns a defensive
snapshot or null. Check optional fields; zero watts and zero cadence are valid.
`getConnectionError()` describes missing/stale readings or a provider handoff.
Always unsubscribe and unbind when finished. Do not retry motor requests.

Discovery order is standalone EQUIPMENT, standalone USB (older compatible service),
shared equipment provider, then QZ EQUIPMENT. A resolvable installed external owner
retains priority even when offline or permission-blocked. The reader-side discovery
excludes QZ's own service, preventing self-binding and provider loops.
The QZ permission has its own namespace so independently signed providers can be
installed together without declaring each other's permissions.
On Android 16, installing a provider after its client can leave a normal permission
ungranted; update the client in place after installing the provider. Handle a
`SecurityException` if permissions change between discovery and binding.

QZ does not advertise USB-only or legacy binding actions for its internal serial
or native readings. The `qz_native` source uses the upstream helper's default 500 ms
freshness limit. `sensor_data` uses 1000 ms. Neither source refreshes the timestamp
of an old reading. A provider sequence increases for distinct published readings.

## One session and handoff

The first public client can start a reading session without opening the QZ UI.
QZ's own equipment connection and all public clients share the same engine and
hardware connection. The Android bound service keeps one engine lease while any
application is bound. Closing QZ's equipment session releases only QZ's lease;
the last bound public client leaving releases the remaining lease. This does not
promise survival of an Android force-stop or device shutdown.

When a higher-priority provider appears, new QZ binds are declined, snapshots are
cleared, the public service releases its lease and every subscribed listener gets
`onDisconnected()`, including clients that have not yet received a reading. Clients
must unbind and run discovery again. Also rediscover on package changes, null binding
or binding death. Ordinary sensor loss can recover on the same subscription.
A disabled or uninstalled owner allows future discovery to select QZ again.

Robolectric tests run real AIDL/Parcel round trips, multiple subscribers, defensive
snapshots, stale-data disconnects, denied permissions, owner handoff before the first
reading, automatic startup without QZ UI and teardown after the last consumer.
A separate-process Android client and physical Bike verification remain pending.

## Recovery and coordinated ownership follow-up

QZ's native timeout runs from the last valid frame (opening time is used only before
its first frame). Current resistance is the Classic measurement, not a motor target.
External equipment uses a guarded initial snapshot and ordered callbacks. Sequences
are tracked per binding; invalid or older frames do not tear down a healthy owner.
A sensor disconnect keeps the subscription; Binder death creates a new binding.

The private worker retries one failed SensorData round in place after a successful
round on that binding. Retry uses new request IDs/deadline and sequential fields.
Partial/late replies are discarded. Validation failures are distinguished from lost
transport. Two actual failed polls, rather than bind failures or cancellations,
are required before releasing passive Affernet and requesting its one stop.

Public readings still expire at 500 ms for native/USB and 1,000 ms for SensorData;
original timestamps, sequence provenance and available ADC are retained. The Qt
consumer obtains one nullable timestamped JNI snapshot. Only its internal metrics
hold the last reading for at most three seconds from the original sample. Real
zero readings take effect immediately. Time-based crank, distance and energy
accounting is bounded by that window and never fills a longer outage on recovery.
The OCR path and other platforms retain their existing accounting.

Standalone AfferFree retains first priority. The current embedded-provider order
remains intentionally one-way. An active-owner preference and simultaneous-start
arbitration require a shared, side-effect-free ownership contract in both apps;
adding reciprocal preferred-provider lists alone can cause binding cycles. This
coordination has been requested upstream and is pending agreement, not claimed
as already implemented. Existing standalone-only clients still need the opt-in
helper, QZ visibility/read permission and support for `qz_native`.

Private SensorData and passive bindings use the application context: Android must
not remove a service-context binding before the worker's cancellation/finally
cleanup. Private worker instances share a serial executor, so a replacement waits
for the destroyed worker to release its raw binding. Discovery trusts the enabled
state selected by `resolveService(0)`, including explicit component overrides,
rather than treating `ServiceInfo.enabled`'s manifest default as the effective state.

## Review follow-up, December 23

The imported client now tracks AfferFree ee55822. MetricsService frames for Original
Bike are accepted on an existing subscription and use upstream source-specific
freshness (2500 ms) at intake and on cached reads. QZ adds no MetricsService reader.

Global provider cleanup belongs to onDestroy, not an individual onUnbind intent
group. Failed bind attempts also require release. Android API21–23 skips embedded
reader startup because its async implementation requires API24; QZ's overall
minimum Android version is unchanged.

Held metrics are not new statistical samples. Snapshot identity includes the
original time and sequence; distance/energy integration consumes the metric
values after QZ's gain, offset and watt cap have been applied.

A real Qt Quit terminates the host process. Clients must handle Binder death,
repeat discovery and subscribe again; this is different from releasing QZ's lease
while the process lives. The `classic-qt-quit` job installs the real QZ APK and
uses its actual Qt dashboard Quit menu, then checks host PID replacement, Binder
death and renewed subscriptions for explicit and package-scoped clients in two
separate APKs/UIDs. It never substitutes helper.shutdown or a fixture activity.
The emulator has no Peloton hardware: this verifies lifecycle and Binder
reconnection, while the separate four vendor-fixture cases verify data delivery.
Physical-bike recovery after Quit still requires a Classic ride.

Automatic upstream proposals dispatch only reader and unsigned Android validation
with read-only permissions and no application/signing secrets. Signed delivery is
a separate maintainer-reviewed step. The V1Session patch conflict at the upstream
update was manually reviewed: QZ retains its restricted read-round-only adapter
and rejected-frame distinction; full vendor patches were rerecorded and the
importer update round-trip and MIT checks passed against the new revision.
