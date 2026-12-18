//
//  WatchWorkoutTracking.swift
//  ElecDemo WatchKit Extension
//
//  Created by NhatHM on 8/12/19.
//  Copyright © 2019 GST.PID. All rights reserved.
//

import Foundation
import HealthKit
import UIKit
import UserNotifications

let SwiftDebug = swiftDebug()

protocol WorkoutTrackingDelegate: class {
    func didReceiveHealthKitHeartRate(_ heartRate: Double)
    func didReceiveHealthKitStepCounts(_ stepCounts: Double)
    func didReceiveHealthKitStepCadence(_ stepCadence: Double)
    func didReceiveHealthKitDistanceCycling(_ distanceCycling: Double)
    func didReceiveHealthKitActiveEnergyBurned(_ activeEnergyBurned: Double)
}

protocol WorkoutTrackingProtocol {
    static func authorizeHealthKit()
    func startWorkOut(deviceType: UInt16)
    func stopWorkOut()
}

@available(iOS 17.0, *)
@objc class WorkoutTracking: NSObject {
    static let shared = WorkoutTracking()
    public static var lastDateMetric = Date()
    public static var distance = Double()
    public static var previousDistance = Double()
    public static var kcal = Double()
    public static var totalKcal = Double()
    public static var steps = Double()
    public static var flightsClimbed = Double()
    public static var elevationGain = Double()
    static var sport: Int = 0
    static let healthStore = HKHealthStore()
    static let configuration = HKWorkoutConfiguration()
    static var workoutBuilder: HKWorkoutBuilder!
    static var workoutInProgress: Bool = false
    private static var stepsOnlyMode = false
    private static var sessionStartDate = Date()
    // Opt-in experiment; the legacy builder remains the default.
    @objc var experimentalLiveWorkoutEnabled = false
    private var nativeWorkoutSession: HKWorkoutSession?
    private var nativeWorkoutStopping = false
    private var nativeWorkoutFinishing = false
    private var lastNativeHeartRateSample: Date?
    private var heartRateQuery: HKAnchoredObjectQuery?
    private var heartRateQueryAnchor: HKQueryAnchor?
    private let heartRateUnit = HKUnit.count().unitDivided(by: HKUnit.minute())
    private let cadenceUnit = HKUnit.count().unitDivided(by: HKUnit.minute())
    private let heartRateType = HKQuantityType.quantityType(forIdentifier: .heartRate)
    private static var isUsingBluetoothHR: Bool = false
    private static var firstWorkout: Bool = true

    weak var delegate: WorkoutTrackingDelegate?

    override init() {
        super.init()
    }
}

@available(iOS 17.0, *)
extension WorkoutTracking {
    func setSport(_ sport: Int) {
        WorkoutTracking.sport = sport
    }
    
    private func configWorkout() {
        var activityType = HKWorkoutActivityType.cycling
        if WorkoutTracking.sport == 0 {
            activityType = HKWorkoutActivityType.walking
        } else if WorkoutTracking.sport == 1 {
            activityType = HKWorkoutActivityType.running
        } else if WorkoutTracking.sport == 2 {
            activityType = HKWorkoutActivityType.cycling
        } else if WorkoutTracking.sport == 3 {
            activityType = HKWorkoutActivityType.rowing
        } else if WorkoutTracking.sport == 4 {
            activityType = HKWorkoutActivityType.elliptical
        }
        
        WorkoutTracking.configuration.activityType = activityType
        WorkoutTracking.configuration.locationType = .indoor
        
        do {
            WorkoutTracking.workoutBuilder = try HKWorkoutBuilder(healthStore: WorkoutTracking.healthStore, configuration: WorkoutTracking.configuration, device: .local())
        } catch {
            return
        }
    }

    private func startHeartRateStreamingQuery() {
        guard heartRateQuery == nil else { return }
        guard HKHealthStore.isHealthDataAvailable() else {
            SwiftDebug.qtDebug("WorkoutTracking: Health data unavailable for heart rate query")
            return
        }
        guard let heartRateType = heartRateType else {
            SwiftDebug.qtDebug("WorkoutTracking: Heart rate type unavailable")
            return
        }

        let predicate = HKQuery.predicateForSamples(withStart: Date(), end: nil, options: .strictStartDate)
        let query = HKAnchoredObjectQuery(type: heartRateType, predicate: predicate, anchor: heartRateQueryAnchor, limit: HKObjectQueryNoLimit) { [weak self] _, samples, _, newAnchor, error in
            self?.handleHeartRateSamples(samples, error: error)
            self?.heartRateQueryAnchor = newAnchor
        }

        query.updateHandler = { [weak self] _, samples, _, newAnchor, error in
            self?.handleHeartRateSamples(samples, error: error)
            self?.heartRateQueryAnchor = newAnchor
        }

        heartRateQuery = query
        WorkoutTracking.healthStore.execute(query)
    }

    private func stopHeartRateStreamingQuery() {
        if let query = heartRateQuery {
            WorkoutTracking.healthStore.stop(query)
        }
        heartRateQuery = nil
        heartRateQueryAnchor = nil
    }

    private func handleHeartRateSamples(_ samples: [HKSample]?, error: Error?) {
        if let error = error {
            SwiftDebug.qtDebug("WorkoutTracking: Heart rate query error " + error.localizedDescription)
            return
        }

        guard
            let quantitySamples = samples as? [HKQuantitySample],
            let latestSample = quantitySamples.last
        else {
            return
        }

        let bpm = latestSample.quantity.doubleValue(for: heartRateUnit)

        DispatchQueue.main.async {
            WatchKitConnection.currentHeartRate = Int(round(bpm))
            self.delegate?.didReceiveHealthKitHeartRate(bpm)
        }
    }

    private func addBluetoothHeartRateSample(heartRate: Double, start: Date, end: Date) {
        if heartRate <= 0 || heartRate > 250 {
            SwiftDebug.qtDebug("WorkoutTracking: Invalid HR value: \(heartRate)")
            return
        }

        // QZ-provided HR wins only when QZ sends a valid value. If QZ has no HR, keep the
        // HealthKit query active so AirPods/Apple Watch/native HealthKit sources can feed HR directly.
        if !WorkoutTracking.isUsingBluetoothHR {
            SwiftDebug.qtDebug("WorkoutTracking: Switching to Bluetooth HR source")
            stopHeartRateStreamingQuery()
            WorkoutTracking.isUsingBluetoothHR = true
            if #available(iOS 26.0, *),
               let liveBuilder = WorkoutTracking.workoutBuilder as? HKLiveWorkoutBuilder,
               let heartRateType = heartRateType {
                liveBuilder.dataSource?.disableCollection(for: heartRateType)
            }
        }

        guard let heartRateType = HKQuantityType.quantityType(forIdentifier: .heartRate) else {
            SwiftDebug.qtDebug("WorkoutTracking: Heart rate type unavailable")
            return
        }

        let heartRateQuantity = HKQuantity(unit: heartRateUnit, doubleValue: heartRate)
        let heartRateSample = HKQuantitySample(type: heartRateType,
                                               quantity: heartRateQuantity,
                                               start: start,
                                               end: end)

        WorkoutTracking.workoutBuilder.add([heartRateSample]) { (success, error) in
            if let error = error {
                SwiftDebug.qtDebug("WorkoutTracking HR: " + error.localizedDescription)
            } else {
                SwiftDebug.qtDebug("WorkoutTracking: HR written to HealthKit: \(heartRate) BPM")
            }
        }
    }
}

@available(iOS 17.0, *)
extension WorkoutTracking: WorkoutTrackingProtocol {
    
    // At launch: the Health sheet waits until the notifications question of the same launch is
    // answered and the app is active again. Asked together with the system alerts of the launch,
    // the sheet could close by itself ("Authorization session timed out") before the user,
    // reading it with VoiceOver, could answer. The request at the start of a workout is unchanged
    @objc static func requestAuth() {
        // The notifications question is asked at launch (ios_app_delegate.mm, LocalNotificationHelper)
        // and shown once per app, so this asks nothing new. Once the status is set, the completion
        // comes at once (Apple documents this). Apple does not say when
        // it comes while the question of the launch is still on screen, so the app being active is
        // checked too (whenActive below)
        #if targetEnvironment(simulator)
        // Simulator smoke tests (QZ_DUO_SMOKE) must not show the notifications alert over the app
        // under test: with VoiceOver on it cannot be dismissed. Same guard as the launch requests in
        // ios_app_delegate.mm and AppDelegate.swift (the iPhone Duo CI and its VoiceOver job)
        if ProcessInfo.processInfo.environment["QZ_DUO_SMOKE"] != nil {
            whenActive { authorizeHealthKit(onlyIfNeeded: true) }
            return
        }
        #endif
        UNUserNotificationCenter.current().requestAuthorization(options: [.alert, .badge, .sound]) { _, _ in
            DispatchQueue.main.async {
                whenActive { authorizeHealthKit(onlyIfNeeded: true) }
            }
        }
    }

    // Runs the block now if the app is active, otherwise once it becomes active again (a system
    // alert, such as the motion one of the pedometer, makes it inactive while it is shown)
    private static func whenActive(_ block: @escaping () -> Void) {
        if UIApplication.shared.applicationState == .active {
            block()
            return
        }
        var observer: NSObjectProtocol?
        observer = NotificationCenter.default.addObserver(forName: UIApplication.didBecomeActiveNotification,
                                                          object: nil, queue: .main) { _ in
            if let token = observer {
                NotificationCenter.default.removeObserver(token)
            }
            // The token keeps this block, and the block keeps the token: let it go
            observer = nil
            block()
        }
    }

    @objc public static func authorizeHealthKit() {
        authorizeHealthKit(onlyIfNeeded: false)
    }

    // onlyIfNeeded: ask only when the system would show the sheet (never answered, or new types)
    private static func authorizeHealthKit(onlyIfNeeded: Bool) {
        if HKHealthStore.isHealthDataAvailable() {
            let infoToRead = Set([
                HKSampleType.quantityType(forIdentifier: .stepCount)!,
                HKSampleType.quantityType(forIdentifier: .heartRate)!,
                /*HKSampleType.quantityType(forIdentifier: .distanceCycling)!,
                HKSampleType.quantityType(forIdentifier: .activeEnergyBurned)!,*/
                HKSampleType.workoutType()
                ])
            
            var infoToShare: Set<HKSampleType> = []

            if #available(watchOSApplicationExtension 10.0, *) {
                if #available(iOS 18.0, *) {
                    infoToShare = Set([
                        HKSampleType.quantityType(forIdentifier: .stepCount)!,
                        HKSampleType.quantityType(forIdentifier: .heartRate)!,
                        HKSampleType.quantityType(forIdentifier: .distanceCycling)!,
                        HKSampleType.quantityType(forIdentifier: .distanceWalkingRunning)!,
                        HKSampleType.quantityType(forIdentifier: .activeEnergyBurned)!,
                        HKSampleType.quantityType(forIdentifier: .basalEnergyBurned)!,
                        HKSampleType.quantityType(forIdentifier: .cyclingPower)!,
                        HKSampleType.quantityType(forIdentifier: .cyclingSpeed)!,
                        HKSampleType.quantityType(forIdentifier: .cyclingCadence)!,
                        HKSampleType.quantityType(forIdentifier: .runningPower)!,
                        HKSampleType.quantityType(forIdentifier: .runningSpeed)!,
                        HKSampleType.quantityType(forIdentifier: .runningStrideLength)!,
                        HKSampleType.quantityType(forIdentifier: .runningVerticalOscillation)!,
                        HKSampleType.quantityType(forIdentifier: .walkingSpeed)!,
                        HKSampleType.quantityType(forIdentifier: .walkingStepLength)!,
                        HKSampleType.quantityType(forIdentifier: .distanceRowing)!,
                        HKSampleType.quantityType(forIdentifier: .rowingSpeed)!,
                        HKSampleType.quantityType(forIdentifier: .flightsClimbed)!,
                        HKSampleType.workoutType()
                        ])
                } else {
                    infoToShare = Set([
                        HKSampleType.quantityType(forIdentifier: .stepCount)!,
                        HKSampleType.quantityType(forIdentifier: .heartRate)!,
                        HKSampleType.quantityType(forIdentifier: .distanceCycling)!,
                        HKSampleType.quantityType(forIdentifier: .distanceWalkingRunning)!,
                        HKSampleType.quantityType(forIdentifier: .activeEnergyBurned)!,
                        HKSampleType.quantityType(forIdentifier: .basalEnergyBurned)!,
                        HKSampleType.quantityType(forIdentifier: .cyclingPower)!,
                        HKSampleType.quantityType(forIdentifier: .cyclingSpeed)!,
                        HKSampleType.quantityType(forIdentifier: .cyclingCadence)!,
                        HKSampleType.quantityType(forIdentifier: .runningPower)!,
                        HKSampleType.quantityType(forIdentifier: .runningSpeed)!,
                        HKSampleType.quantityType(forIdentifier: .runningStrideLength)!,
                        HKSampleType.quantityType(forIdentifier: .runningVerticalOscillation)!,
                        HKSampleType.quantityType(forIdentifier: .walkingSpeed)!,
                        HKSampleType.quantityType(forIdentifier: .walkingStepLength)!,
                        HKSampleType.quantityType(forIdentifier: .flightsClimbed)!,
                        HKSampleType.workoutType()
                        ])
                }
            } else {
                // Fallback on earlier versions
                infoToShare = Set([
                    HKSampleType.quantityType(forIdentifier: .stepCount)!,
                    HKSampleType.quantityType(forIdentifier: .heartRate)!,
                    HKSampleType.quantityType(forIdentifier: .distanceCycling)!,
                    HKSampleType.quantityType(forIdentifier: .distanceWalkingRunning)!,
                    HKSampleType.quantityType(forIdentifier: .activeEnergyBurned)!,
                    HKSampleType.quantityType(forIdentifier: .basalEnergyBurned)!,
                    HKSampleType.quantityType(forIdentifier: .runningPower)!,
                    HKSampleType.quantityType(forIdentifier: .runningSpeed)!,
                    HKSampleType.quantityType(forIdentifier: .distanceRowing)!,
                    HKSampleType.quantityType(forIdentifier: .rowingSpeed)!,
                    HKSampleType.quantityType(forIdentifier: .flightsClimbed)!,
                    HKSampleType.workoutType()
                    ])
            }
            
            let request = {
                DispatchQueue.main.async {
                    HKHealthStore().requestAuthorization(toShare: infoToShare, read: infoToRead) { (success, error) in
                        if success {
                            SwiftDebug.qtDebug("WorkoutTracking: Authorization healthkit success")
                        } else if let error = error {
                            // The code too, to tell "Authorization session timed out" (the sheet
                            // closed by itself) from the other errors in a log
                            SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription
                                               + " (code " + String((error as NSError).code) + ")")
                        }
                    }
                }
            }
            if !onlyIfNeeded {
                request()
                return
            }
            healthStore.getRequestStatusForAuthorization(toShare: infoToShare, read: infoToRead) { (status, error) in
                if status == .shouldRequest {
                    request()
                } else {
                    SwiftDebug.qtDebug("WorkoutTracking: no Health sheet needed at launch, status "
                                       + String(status.rawValue)
                                       + (error.map { " (" + $0.localizedDescription + ")" } ?? ""))
                }
            }
            
        } else {
            SwiftDebug.qtDebug("WorkoutTracking: HealthKit not avaiable")            
        }
    }
    
    @objc func startWorkOut(deviceType: UInt16) {
        if WorkoutTracking.workoutInProgress || nativeWorkoutSession != nil {
            return
        }
        WorkoutTracking.authorizeHealthKit()
        WorkoutTracking.workoutInProgress = true;
        WorkoutTracking.sessionStartDate = Date()
        WorkoutTracking.lastDateMetric = WorkoutTracking.sessionStartDate
        WorkoutTracking.stepsOnlyMode = WorkoutTracking.healthStore.authorizationStatus(for: .workoutType()) == .sharingDenied
        WorkoutTracking.steps = 0
        // Reset flights climbed, elevation gain and previous distance for new workout
        WorkoutTracking.flightsClimbed = 0
        WorkoutTracking.elevationGain = 0
        WorkoutTracking.previousDistance = 0
        SwiftDebug.qtDebug("WorkoutTracking: Start workout")
        setSport(Int(deviceType))
        if WorkoutTracking.stepsOnlyMode {
            SwiftDebug.qtDebug("WorkoutTracking: Workouts write denied, collecting steps only")
            return
        }
        configWorkout()
        if #available(iOS 26.0, *), experimentalLiveWorkoutEnabled,
           (0...4).contains(WorkoutTracking.sport), startNativeWorkout() {
            return
        }
        // Always start HealthKit HR query (will be stopped if Bluetooth HR arrives)
        startHeartRateStreamingQuery()
        WorkoutTracking.workoutBuilder.beginCollection(withStart: Date()) { (success, error) in
            SwiftDebug.qtDebug(success.description)
            if let error = error {
                SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
            }
        }
    }

    @objc func stopWorkOut() {
        SwiftDebug.qtDebug("WorkoutTracking: Stop workout")

        if #available(iOS 26.0, *), let session = nativeWorkoutSession {
            guard !nativeWorkoutStopping && !nativeWorkoutFinishing else { return }
            nativeWorkoutStopping = true
            WorkoutTracking.workoutInProgress = false
            session.stopActivity(with: Date())
            return
        }

        stopHeartRateStreamingQuery()

        // Reset Bluetooth HR flag
        WorkoutTracking.isUsingBluetoothHR = false

        if WorkoutTracking.stepsOnlyMode ||
            WorkoutTracking.healthStore.authorizationStatus(for: .workoutType()) == .sharingDenied {
            WorkoutTracking.stepsOnlyMode = false
            WorkoutTracking.workoutInProgress = false

            guard let stepType = HKQuantityType.quantityType(forIdentifier: .stepCount),
                  WorkoutTracking.healthStore.authorizationStatus(for: stepType) == .sharingAuthorized,
                  WorkoutTracking.steps > 0 else {
                SwiftDebug.qtDebug("WorkoutTracking: Steps-only save skipped (steps unavailable, zero, or not authorized)")
                return
            }

            let sample = HKQuantitySample(type: stepType,
                                          quantity: HKQuantity(unit: .count(), doubleValue: WorkoutTracking.steps),
                                          start: WorkoutTracking.sessionStartDate,
                                          end: Date())
            WorkoutTracking.healthStore.save(sample) { success, error in
                if let error = error {
                    SwiftDebug.qtDebug("WorkoutTracking: Steps-only save failed: " + error.localizedDescription)
                } else {
                    SwiftDebug.qtDebug("WorkoutTracking: Steps-only save " + (success ? "succeeded" : "failed"))
                }
            }
            return
        }

        guard let workoutBuilder = WorkoutTracking.workoutBuilder,
              let startDate = workoutBuilder.startDate else {
            SwiftDebug.qtDebug("WorkoutTracking: Cannot stop workout - no workout builder or start date available")
            WorkoutTracking.workoutInProgress = false
            return
        }
        
        // Write active calories
        guard let activeQuantityType = HKQuantityType.quantityType(
          forIdentifier: .activeEnergyBurned) else {
          return
        }
            
        let unit = HKUnit.kilocalorie()
        let activeEnergyBurned = WorkoutTracking.kcal
        let activeQuantity = HKQuantity(unit: unit,
                                       doubleValue: activeEnergyBurned)
        
        let activeSample = HKCumulativeQuantitySeriesSample(type: activeQuantityType,
                                                           quantity: activeQuantity,
                                                           start: startDate,
                                                           end: Date())
        
        workoutBuilder.add([activeSample]) {(success, error) in
            if let error = error {
                SwiftDebug.qtDebug("WorkoutTracking active calories: " + error.localizedDescription)
            }
        }
            
        let unitDistance = HKUnit.mile()
        let miles = WorkoutTracking.distance * 0.000621371
        let quantityMiles = HKQuantity(unit: unitDistance,
                                  doubleValue: miles)
        
        if(WorkoutTracking.sport == 2 || WorkoutTracking.sport == 3 || WorkoutTracking.sport == 4) {
            if WorkoutTracking.sport == 3 {
                if #available(iOS 18.0, *),
                   let quantityTypeDistance = HKQuantityType.quantityType(forIdentifier: .distanceRowing) {
                    let sampleDistance = HKCumulativeQuantitySeriesSample(type: quantityTypeDistance,
                                                                  quantity: quantityMiles,
                                                                  start: startDate,
                                                                  end: Date())

                    workoutBuilder.add([sampleDistance]) {(success, error) in
                        if let error = error {
                            SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                        }
                    }
                }
            } else if WorkoutTracking.sport == 4 {
                guard let quantityTypeDistance = HKQuantityType.quantityType(
                        forIdentifier: .distanceCycling) else {
                  return
                }

                let sampleDistance = HKCumulativeQuantitySeriesSample(type: quantityTypeDistance,
                                                              quantity: quantityMiles,
                                                              start: startDate,
                                                              end: Date())

                workoutBuilder.add([sampleDistance]) {(success, error) in
                    if let error = error {
                        SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                    }
                }
            }
            if WorkoutTracking.elevationGain > 0 {
                WorkoutTracking.workoutBuilder.addMetadata([HKMetadataKeyElevationAscended: HKQuantity(unit: HKUnit.meter(), doubleValue: WorkoutTracking.elevationGain)]) { (_, error) in
                    if let error = error {
                        SwiftDebug.qtDebug("WorkoutTracking elevation metadata: " + error.localizedDescription)
                    }
                }
            }
            WorkoutTracking.workoutBuilder.endCollection(withEnd: Date()) { (success, error) in
                    if let error = error {
                        SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                    }
                WorkoutTracking.workoutBuilder.finishWorkout{ (workout, error) in
                        if let error = error {
                            SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                        }
                        if WorkoutTracking.sport == 3 || WorkoutTracking.sport == 4 {
                            workout?.setValue(quantityMiles, forKey: "totalDistance")
                        }
                        // Set total energy burned on the workout
                        let totalEnergy = WorkoutTracking.totalKcal > 0 ? WorkoutTracking.totalKcal : activeEnergyBurned
                        let totalEnergyQuantity = HKQuantity(unit: unit, doubleValue: totalEnergy)
                        workout?.setValue(totalEnergyQuantity, forKey: "totalEnergyBurned")
                    }
                }
        } else {
            
            // Guard to check if steps quantity type is available
            guard let quantityTypeSteps = HKQuantityType.quantityType(
                forIdentifier: .stepCount) else {
                return
            }

            let stepsQuantity = HKQuantity(unit: HKUnit.count(), doubleValue: Double(WorkoutTracking.steps))

            // Create a sample for total steps
            let sampleSteps = HKCumulativeQuantitySeriesSample(
                type: quantityTypeSteps,
                quantity: stepsQuantity,  // Use your steps quantity here
                start: startDate,
                end: Date())

            // Guard to check if distance quantity type is available
            guard let quantityTypeDistance = HKQuantityType.quantityType(
                forIdentifier: .distanceWalkingRunning) else {
                return
            }

            let sampleDistance = HKCumulativeQuantitySeriesSample(
                type: quantityTypeDistance,
                quantity: quantityMiles,
                start: startDate,
                end: Date())

            // Create flights climbed sample
            var samplesToAdd: [HKCumulativeQuantitySeriesSample] = [sampleSteps, sampleDistance]

            if WorkoutTracking.flightsClimbed > 0 {
                if let quantityTypeFlights = HKQuantityType.quantityType(forIdentifier: .flightsClimbed) {
                    let flightsQuantity = HKQuantity(unit: HKUnit.count(), doubleValue: WorkoutTracking.flightsClimbed)
                    let sampleFlights = HKCumulativeQuantitySeriesSample(
                        type: quantityTypeFlights,
                        quantity: flightsQuantity,
                        start: startDate,
                        end: Date())
                    samplesToAdd.append(sampleFlights)
                    SwiftDebug.qtDebug("WorkoutTracking: Adding flights climbed to workout: \(WorkoutTracking.flightsClimbed)")
                }
            }

            // Add all samples to the workout builder
            workoutBuilder.add(samplesToAdd) { (success, error) in
                if let error = error {
                    print(error)
                    SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                    return
                }

                if WorkoutTracking.elevationGain > 0 {
                    WorkoutTracking.workoutBuilder.addMetadata([HKMetadataKeyElevationAscended: HKQuantity(unit: HKUnit.meter(), doubleValue: WorkoutTracking.elevationGain)]) { (_, error) in
                        if let error = error {
                            SwiftDebug.qtDebug("WorkoutTracking elevation metadata: " + error.localizedDescription)
                        }
                    }
                }

                // End the data collection - only do this once
                WorkoutTracking.workoutBuilder.endCollection(withEnd: Date()) { (success, error) in
                    if let error = error {
                        print(error)
                        SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                        return
                    }

                    // Finish the workout - only do this once
                    WorkoutTracking.workoutBuilder.finishWorkout { (workout, error) in
                        if let error = error {
                            print(error)
                            SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                            return
                        }

                        // Set total energy burned on the workout
                        let totalEnergy = WorkoutTracking.totalKcal > 0 ? WorkoutTracking.totalKcal : activeEnergyBurned
                        let totalEnergyQuantity = HKQuantity(unit: unit, doubleValue: totalEnergy)
                        workout?.setValue(totalEnergyQuantity, forKey: "totalEnergyBurned")

                        // Reset flights climbed and elevation gain for next workout
                        WorkoutTracking.flightsClimbed = 0
                        WorkoutTracking.elevationGain = 0
                    }
                }
            }
        }
        
        WorkoutTracking.workoutInProgress = false;
    }
    
    @objc func addMetrics(power: Double, cadence: Double, speed: Double, kcal: Double, steps: Double, deviceType: UInt8, distance: Double, totalKcal: Double, elevationGain: Double = 0, heartRate: Double = 0) {
        SwiftDebug.qtDebug("WorkoutTracking: GET DATA: \(Date())")
        SwiftDebug.qtDebug("WorkoutTracking: received elevation gain: \(elevationGain)m")

        if !WorkoutTracking.workoutInProgress {
            if nativeWorkoutSession != nil { return }
            if power > 0 && WorkoutTracking.firstWorkout {
                WorkoutTracking.firstWorkout = false
                startWorkOut(deviceType: UInt16(deviceType))
            } else {
                return
            }
        }

        let Speed = speed / 100

        WorkoutTracking.kcal = kcal
        WorkoutTracking.totalKcal = totalKcal
        WorkoutTracking.steps = steps
        WorkoutTracking.distance = distance

        // Without Workouts write permission, save only the final steps via HKHealthStore on stop.
        if WorkoutTracking.stepsOnlyMode {
            return
        }

        // Store elevation gain for all sports
        if elevationGain > 0 {
            WorkoutTracking.elevationGain = elevationGain
        }

        // Calculate flights climbed from elevation gain for treadmill (sport == 0 or 1)
        // elevationGain is already calculated by QZ in meters
        if (WorkoutTracking.sport == 0 || WorkoutTracking.sport == 1) && elevationGain > 0 {
            // One flight = 10 feet = 3.048 meters
            WorkoutTracking.flightsClimbed = elevationGain / 3.048
            SwiftDebug.qtDebug("WorkoutTracking: Flights climbed: \(WorkoutTracking.flightsClimbed) from elevation: \(elevationGain)m")
        }

        if(WorkoutTracking.sport == 2) {
            if #available(watchOSApplicationExtension 10.0, *) {
                let wattPerInterval = HKQuantity(unit: HKUnit.watt(),
                                                doubleValue: power)
                
                if(WorkoutTracking.lastDateMetric.distance(to: Date()) < 1) {
                    return
                }
                
                guard let powerType = HKQuantityType.quantityType(
                    forIdentifier: .cyclingPower) else {
                return
                }
                let wattPerIntervalSample = HKQuantitySample(type: powerType,
                                                                quantity: wattPerInterval,
                                                            start: WorkoutTracking.lastDateMetric,
                                                            end: Date())
                WorkoutTracking.workoutBuilder.add([wattPerIntervalSample]) {(success, error) in
                    if let error = error {
                        SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                    }
                }

                let cadencePerInterval = HKQuantity(unit: cadenceUnit,
                                                    doubleValue: cadence)
                
                guard let cadenceType = HKQuantityType.quantityType(
                    forIdentifier: .cyclingCadence) else {
                return
                }
                let cadencePerIntervalSample = HKQuantitySample(type: cadenceType,
                                                                quantity: cadencePerInterval,
                                                            start: WorkoutTracking.lastDateMetric,
                                                            end: Date())
                WorkoutTracking.workoutBuilder.add([cadencePerIntervalSample]) {(success, error) in
                    if success {
                        SwiftDebug.qtDebug("WorkoutTracking: OK")
                    }
                    if let error = error {
                        SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                    }
                }
                
                let speedPerInterval = HKQuantity(unit: HKUnit.meter().unitDivided(by: HKUnit.second()),
                                                  doubleValue: (Speed / 3.6))

                guard let speedType = HKQuantityType.quantityType(
                    forIdentifier: .cyclingSpeed) else {
                return
                }
                let speedPerIntervalSample = HKQuantitySample(type: speedType,
                                                                quantity: speedPerInterval,
                                                            start: WorkoutTracking.lastDateMetric,
                                                            end: Date())
                WorkoutTracking.workoutBuilder.add([speedPerIntervalSample]) {(success, error) in
                    if let error = error {
                        SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                    }
                }

                let distanceDelta = max(0, distance - WorkoutTracking.previousDistance)
                if distanceDelta > 0,
                   let distanceType = HKQuantityType.quantityType(forIdentifier: .distanceCycling) {
                    let distanceQuantity = HKQuantity(unit: HKUnit.meter(), doubleValue: distanceDelta)
                    let distanceSample = HKQuantitySample(type: distanceType,
                                                          quantity: distanceQuantity,
                                                          start: WorkoutTracking.lastDateMetric,
                                                          end: Date())
                    WorkoutTracking.workoutBuilder.add([distanceSample]) { (success, error) in
                        if let error = error {
                            SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                        }
                    }
                }

            } else {
                // Fallback on earlier versions
            }
        } else if(WorkoutTracking.sport == 1) {
            if #available(watchOSApplicationExtension 10.0, *) {
                let wattPerInterval = HKQuantity(unit: HKUnit.watt(),
                                                doubleValue: power)
                
                if(WorkoutTracking.lastDateMetric.distance(to: Date()) < 1) {
                    return
                }
                
                guard let powerType = HKQuantityType.quantityType(
                    forIdentifier: .runningPower) else {
                return
                }
                let wattPerIntervalSample = HKQuantitySample(type: powerType,
                                                                quantity: wattPerInterval,
                                                            start: WorkoutTracking.lastDateMetric,
                                                            end: Date())
                WorkoutTracking.workoutBuilder.add([wattPerIntervalSample]) {(success, error) in
                    if let error = error {
                        SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                    }
                }
            
                let speedPerInterval = HKQuantity(unit: HKUnit.meter().unitDivided(by: HKUnit.second()),
                                                doubleValue: Speed * 0.277778)
                
                guard let speedType = HKQuantityType.quantityType(
                    forIdentifier: .runningSpeed) else {
                return
                }
                let speedPerIntervalSample = HKQuantitySample(type: speedType,
                                                                quantity: speedPerInterval,
                                                            start: WorkoutTracking.lastDateMetric,
                                                            end: Date())
                WorkoutTracking.workoutBuilder.add([speedPerIntervalSample]) {(success, error) in
                    if let error = error {
                        SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                    }
                }

            } else {
                // Fallback on earlier versions
            }
        } else if(WorkoutTracking.sport == 0) {
            if #available(watchOSApplicationExtension 10.0, *) {
                if(WorkoutTracking.lastDateMetric.distance(to: Date()) < 1) {
                    return
                }
                
                let speedPerInterval = HKQuantity(unit: HKUnit.meter().unitDivided(by: HKUnit.second()),
                                                  doubleValue: Speed * 0.277778)
                
                if let walkingSpeedType = HKQuantityType.quantityType(forIdentifier: .walkingSpeed) {
                    let speedSample = HKQuantitySample(type: walkingSpeedType,
                                                       quantity: speedPerInterval,
                                                       start: WorkoutTracking.lastDateMetric,
                                                       end: Date())
                    WorkoutTracking.workoutBuilder.add([speedSample]) { (success, error) in
                        if let error = error {
                            SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                        }
                    }
                }
                
                // Steps are saved once as the workout total in stopWorkOut().
            } else {
                // Fallback on earlier versions
            }
        } else if(WorkoutTracking.sport == 4) {
            if #available(watchOSApplicationExtension 10.0, *) {
                if(WorkoutTracking.lastDateMetric.distance(to: Date()) < 1) {
                    return
                }

                let speedPerInterval = HKQuantity(unit: HKUnit.meter().unitDivided(by: HKUnit.second()),
                                                  doubleValue: (Speed / 3.6))

                if let cyclingSpeedType = HKQuantityType.quantityType(forIdentifier: .cyclingSpeed) {
                    let speedSample = HKQuantitySample(type: cyclingSpeedType,
                                                       quantity: speedPerInterval,
                                                       start: WorkoutTracking.lastDateMetric,
                                                       end: Date())
                    WorkoutTracking.workoutBuilder.add([speedSample]) { (success, error) in
                        if let error = error {
                            SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                        }
                    }
                }

                if power > 0,
                   let runningPowerType = HKQuantityType.quantityType(forIdentifier: .runningPower) {
                    let powerQuantity = HKQuantity(unit: HKUnit.watt(), doubleValue: power)
                    let powerSample = HKQuantitySample(type: runningPowerType,
                                                       quantity: powerQuantity,
                                                       start: WorkoutTracking.lastDateMetric,
                                                       end: Date())
                    WorkoutTracking.workoutBuilder.add([powerSample]) { (success, error) in
                        if let error = error {
                            SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                        }
                    }
                }

                if cadence > 0,
                   let cyclingCadenceType = HKQuantityType.quantityType(forIdentifier: .cyclingCadence) {
                    // For ellipticals, divide cadence by 2 to match QZ display (steps per minute vs revolutions per minute)
                    let cadenceQuantity = HKQuantity(unit: cadenceUnit,
                                                     doubleValue: cadence / 2.0)
                    let cadenceSample = HKQuantitySample(type: cyclingCadenceType,
                                                         quantity: cadenceQuantity,
                                                         start: WorkoutTracking.lastDateMetric,
                                                         end: Date())
                    WorkoutTracking.workoutBuilder.add([cadenceSample]) { (success, error) in
                        if let error = error {
                            SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                        }
                    }
                }

                let distanceDelta = max(0, distance - WorkoutTracking.previousDistance)
                if distanceDelta > 0,
                   let distanceType = HKQuantityType.quantityType(forIdentifier: .distanceCycling) {
                    let distanceQuantity = HKQuantity(unit: HKUnit.meter(), doubleValue: distanceDelta)
                    let distanceSample = HKQuantitySample(type: distanceType,
                                                          quantity: distanceQuantity,
                                                          start: WorkoutTracking.lastDateMetric,
                                                          end: Date())
                    WorkoutTracking.workoutBuilder.add([distanceSample]) { (success, error) in
                        if let error = error {
                            SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                        }
                    }
                }

            } else {
                // Fallback on earlier versions
            }
        } else if(WorkoutTracking.sport == 3) {
            if #available(watchOSApplicationExtension 10.0, *) {
                if(WorkoutTracking.lastDateMetric.distance(to: Date()) < 1) {
                    return
                }
                
                if #available(iOS 18.0, *) {
                    if let rowingSpeedType = HKQuantityType.quantityType(forIdentifier: .rowingSpeed) {
                        let speedQuantity = HKQuantity(unit: HKUnit.meter().unitDivided(by: HKUnit.second()),
                                                       doubleValue: Speed * 0.277778)
                        let speedSample = HKQuantitySample(type: rowingSpeedType,
                                                           quantity: speedQuantity,
                                                           start: WorkoutTracking.lastDateMetric,
                                                           end: Date())
                        WorkoutTracking.workoutBuilder.add([speedSample]) { (success, error) in
                            if let error = error {
                                SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                            }
                        }
                    }
                } else {
                    // Fallback on earlier versions
                }
                
                let distanceDelta = max(0, distance - WorkoutTracking.previousDistance)
                if #available(iOS 18.0, *) {
                    if distanceDelta > 0,
                       let distanceType = HKQuantityType.quantityType(forIdentifier: .distanceRowing) {
                        let distanceQuantity = HKQuantity(unit: HKUnit.meter(), doubleValue: distanceDelta)
                        let distanceSample = HKQuantitySample(type: distanceType,
                                                              quantity: distanceQuantity,
                                                              start: WorkoutTracking.lastDateMetric,
                                                              end: Date())
                        WorkoutTracking.workoutBuilder.add([distanceSample]) { (success, error) in
                            if let error = error {
                                SwiftDebug.qtDebug("WorkoutTracking: " + error.localizedDescription)
                            }
                        }
                    }
                } else {
                    // Fallback on earlier versions
                }
            } else {
                // Fallback on earlier versions
            }
        }

        // A zero HR means "no QZ HR source"; do not write it, and let direct HealthKit HR continue.
        if heartRate > 0 {
            addBluetoothHeartRateSample(heartRate: heartRate,
                                        start: WorkoutTracking.lastDateMetric,
                                        end: Date())
        }
        WorkoutTracking.previousDistance = distance
        WorkoutTracking.lastDateMetric = Date()
    }

    @objc func setBluetoothHeartRate(heartRate: Double) {
        if !WorkoutTracking.workoutInProgress || WorkoutTracking.stepsOnlyMode {
            SwiftDebug.qtDebug("WorkoutTracking: Cannot write HR - workout not in progress or steps-only mode")
            return
        }
        let now = Date()
        addBluetoothHeartRateSample(heartRate: heartRate, start: now, end: now)
    }
}



// iPhone/iPad native workout sessions are only supported on iOS 26+.
// Keep this path separate from the legacy builder/anchored-query lifecycle.
@available(iOS 26.0, *)
extension WorkoutTracking: HKWorkoutSessionDelegate, HKLiveWorkoutBuilderDelegate {
    private func startNativeWorkout() -> Bool {
        guard let heartRateType = heartRateType else { return false }
        do {
            let session = try HKWorkoutSession(healthStore: WorkoutTracking.healthStore,
                                               configuration: WorkoutTracking.configuration)
            let builder = session.associatedWorkoutBuilder()
            let source = HKLiveWorkoutDataSource(healthStore: WorkoutTracking.healthStore,
                                                  workoutConfiguration: WorkoutTracking.configuration)
            // QZ already writes trainer metrics itself. Collect only native HR automatically.
            for type in source.typesToCollect where type != heartRateType {
                source.disableCollection(for: type)
            }
            source.enableCollection(for: heartRateType, predicate: nil)
            builder.dataSource = source
            builder.delegate = self
            session.delegate = self
            nativeWorkoutSession = session
            nativeWorkoutStopping = false
            nativeWorkoutFinishing = false
            lastNativeHeartRateSample = nil
            WorkoutTracking.isUsingBluetoothHR = false
            WorkoutTracking.workoutBuilder = builder
            let start = WorkoutTracking.sessionStartDate
            SwiftDebug.qtDebug("WorkoutTracking: iOS 26 native workout session starting (sport: \(WorkoutTracking.sport))")
            session.prepare()
            session.startActivity(with: start)
            builder.beginCollection(withStart: start) { [weak self] success, error in
                SwiftDebug.qtDebug("WorkoutTracking: Native begin collection: \(success), error: \(String(describing: error))")
                if !success {
                    DispatchQueue.main.async {
                        guard let self = self, self.nativeWorkoutSession === session,
                              !self.nativeWorkoutFinishing else { return }
                        self.abortNativeWorkout(session, builder: builder)
                    }
                }
            }
            return true
        } catch {
            SwiftDebug.qtDebug("WorkoutTracking: Native session creation failed; using legacy builder: \(error)")
            return false
        }
    }

    private func abortNativeWorkout(_ session: HKWorkoutSession, builder: HKLiveWorkoutBuilder) {
        guard nativeWorkoutSession === session else { return }
        nativeWorkoutSession = nil
        nativeWorkoutStopping = false
        nativeWorkoutFinishing = false
        lastNativeHeartRateSample = nil
        WorkoutTracking.workoutInProgress = false
        WorkoutTracking.isUsingBluetoothHR = false
        builder.delegate = nil
        session.delegate = nil
        builder.discardWorkout()
        session.end()
    }

    private func finishNativeWorkout(_ session: HKWorkoutSession, date: Date) {
        guard nativeWorkoutSession === session, !nativeWorkoutFinishing else { return }
        nativeWorkoutFinishing = true
        nativeWorkoutStopping = true
        WorkoutTracking.workoutInProgress = false
        let builder = session.associatedWorkoutBuilder()
        let calories = WorkoutTracking.kcal
        let elevation = WorkoutTracking.elevationGain
        let start = builder.startDate ?? WorkoutTracking.sessionStartDate
        var samples: [HKSample] = []
        func appendSummary(_ identifier: HKQuantityTypeIdentifier, unit: HKUnit, value: Double) {
            guard date >= start, value.isFinite,
                  let type = HKQuantityType.quantityType(forIdentifier: identifier) else { return }
            samples.append(HKCumulativeQuantitySeriesSample(type: type,
                           quantity: HKQuantity(unit: unit, doubleValue: max(0, value)),
                           start: start, end: date))
        }
        appendSummary(.activeEnergyBurned, unit: .kilocalorie(), value: calories)
        // The legacy walking/running path records these totals only at Stop.
        // Cycling, rowing and elliptical distances are already written as deltas
        // in addMetrics; do not write their full distance again.
        if WorkoutTracking.sport == 0 || WorkoutTracking.sport == 1 {
            appendSummary(.stepCount, unit: .count(), value: Double(WorkoutTracking.steps))
            appendSummary(.distanceWalkingRunning, unit: .meter(), value: WorkoutTracking.distance)
            if WorkoutTracking.flightsClimbed > 0 {
                appendSummary(.flightsClimbed, unit: .count(), value: WorkoutTracking.flightsClimbed)
            }
        }

        // Wait for pending summary writes before ending collection, then finish exactly once.
        let finishCollection: () -> Void = { [weak self] in
            builder.endCollection(withEnd: date) { success, error in
                guard success else {
                    SwiftDebug.qtDebug("WorkoutTracking: Native end collection failed: \(String(describing: error))")
                    DispatchQueue.main.async { self?.abortNativeWorkout(session, builder: builder) }
                    return
                }
                builder.finishWorkout { workout, error in
                    SwiftDebug.qtDebug("WorkoutTracking: Native workout finished: \(workout != nil), error: \(String(describing: error))")
                    DispatchQueue.main.async {
                        guard let self = self, self.nativeWorkoutSession === session else { return }
                        self.nativeWorkoutSession = nil
                        self.nativeWorkoutStopping = false
                        self.nativeWorkoutFinishing = false
                        self.lastNativeHeartRateSample = nil
                        WorkoutTracking.isUsingBluetoothHR = false
                        builder.delegate = nil
                        session.delegate = nil
                        session.end()
                    }
                }
            }
        }
        let addMetadata: () -> Void = {
            if elevation > 0 {
                builder.addMetadata([HKMetadataKeyElevationAscended: HKQuantity(unit: .meter(), doubleValue: elevation)]) { _, error in
                    if let error = error {
                        SwiftDebug.qtDebug("WorkoutTracking: Native elevation metadata: \(error)")
                    }
                    finishCollection()
                }
            } else {
                finishCollection()
            }
        }
        if samples.isEmpty {
            addMetadata()
        } else {
            builder.add(samples) { _, error in
                if let error = error {
                    SwiftDebug.qtDebug("WorkoutTracking: Native summary samples: \(error)")
                }
                addMetadata()
            }
        }
    }

    func workoutSession(_ workoutSession: HKWorkoutSession, didChangeTo toState: HKWorkoutSessionState,
                        from fromState: HKWorkoutSessionState, date: Date) {
        SwiftDebug.qtDebug("WorkoutTracking: Native session state \(fromState.rawValue) -> \(toState.rawValue)")
        DispatchQueue.main.async { [weak self] in
            guard let self = self, self.nativeWorkoutSession === workoutSession else { return }
            if toState == .stopped {
                self.finishNativeWorkout(workoutSession, date: date)
            } else if toState == .ended && !self.nativeWorkoutFinishing {
                self.abortNativeWorkout(workoutSession, builder: workoutSession.associatedWorkoutBuilder())
            }
        }
    }

    func workoutSession(_ workoutSession: HKWorkoutSession, didFailWithError error: Error) {
        SwiftDebug.qtDebug("WorkoutTracking: Native session error: \(error)")
        DispatchQueue.main.async { [weak self] in
            guard let self = self, self.nativeWorkoutSession === workoutSession,
                  !self.nativeWorkoutFinishing else { return }
            self.abortNativeWorkout(workoutSession, builder: workoutSession.associatedWorkoutBuilder())
        }
    }

    func workoutBuilderDidCollectEvent(_ workoutBuilder: HKLiveWorkoutBuilder) {}

    func workoutBuilder(_ workoutBuilder: HKLiveWorkoutBuilder, didCollectDataOf collectedTypes: Set<HKSampleType>) {
        guard let type = heartRateType, collectedTypes.contains(type),
              let statistics = workoutBuilder.statistics(for: type),
              let quantity = statistics.mostRecentQuantity(),
              let interval = statistics.mostRecentQuantityDateInterval() else { return }
        let bpm = quantity.doubleValue(for: heartRateUnit)
        let sampleDate = interval.end
        DispatchQueue.main.async { [weak self] in
            guard let self = self, self.nativeWorkoutSession != nil,
                  WorkoutTracking.workoutBuilder === workoutBuilder,
                  WorkoutTracking.workoutInProgress, !WorkoutTracking.isUsingBluetoothHR,
                  !self.nativeWorkoutStopping, bpm.isFinite, bpm > 0, bpm <= 250,
                  sampleDate >= WorkoutTracking.sessionStartDate else { return }
            if let last = self.lastNativeHeartRateSample, sampleDate <= last { return }
            self.lastNativeHeartRateSample = sampleDate
            SwiftDebug.qtDebug("WorkoutTracking: Native HR \(bpm) BPM, sample=\(sampleDate), latency=\(Date().timeIntervalSince(sampleDate))s")
            WatchKitConnection.currentHeartRate = Int(round(bpm))
            self.delegate?.didReceiveHealthKitHeartRate(bpm)
        }
    }
}
