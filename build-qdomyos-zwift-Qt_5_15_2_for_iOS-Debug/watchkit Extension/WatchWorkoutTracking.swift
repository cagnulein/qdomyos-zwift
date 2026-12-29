//
//  WatchWorkoutTracking.swift
//  ElecDemo WatchKit Extension
//
//  Created by NhatHM on 8/12/19.
//  Copyright © 2019 GST.PID. All rights reserved.
//

import Foundation
import HealthKit

protocol WorkoutTrackingDelegate: class {
    func didReceiveHealthKitHeartRate(_ heartRate: Double)
    func didReceiveHealthKitStepCounts(_ stepCounts: Double)
    func didReceiveHealthKitStepCadence(_ stepCadence: Double)
    func didReceiveHealthKitDistanceCycling(_ distanceCycling: Double)
    func didReceiveHealthKitActiveEnergyBurned(_ activeEnergyBurned: Double)
}

protocol WorkoutTrackingProtocol {
    static func authorizeHealthKit()
    func startWorkOut()
    func stopWorkOut()
    func fetchStepCounts()
}

class WorkoutTracking: NSObject {
    static let shared = WorkoutTracking()
    public static var distance = Double()
    public static var kcal = Double()
    public static var totalKcal = Double()
    public static var cadenceTimeStamp = NSDate().timeIntervalSince1970
    public static var cadenceLastSteps = Double()
    public static var cadenceSteps = 0
    public static var speed = Double()
    public static var power = Double()
    public static var steps = Int()
    public static var cadence = Double()
    public static var lastDateMetric = Date()
    public static var flightsClimbed = Double()
    public static var elevationGain = Double()
    var sport: Int = 0
    let healthStore = HKHealthStore()
    let configuration = HKWorkoutConfiguration()
    var workoutSession: HKWorkoutSession!
    var workoutBuilder: HKLiveWorkoutBuilder!

    private let segmentLock = NSLock()
    private var segmentBoundaries: Set<WorkoutBoundary> = []
    private var segmentSessionStart: Date?

    func recordWorkoutBoundaries(_ boundaries: [WorkoutBoundary]) {
        segmentLock.lock()
        guard let start = segmentSessionStart else {
            segmentLock.unlock()
            return
        }
        let previousCount = segmentBoundaries.count
        for boundary in boundaries where boundary.timestamp.isFinite && boundary.timestamp > start.timeIntervalSince1970 {
            segmentBoundaries.insert(boundary)
        }
        let count = segmentBoundaries.count
        segmentLock.unlock()
        if count != previousCount {
            WatchKitConnection.shared.sendDebug("HealthKit boundaries received=\(count)")
        }
    }

    private func endCollectionWithSegments(_ builder: HKWorkoutBuilder, end: Date,
                                           completion: @escaping (Bool, Error?) -> Void) {
        segmentLock.lock()
        let start = segmentSessionStart
        let boundaries = Array(segmentBoundaries)
        segmentSessionStart = nil
        segmentBoundaries.removeAll()
        segmentLock.unlock()
        guard let sessionStart = start, (sport == 1 || sport == 2) else {
            builder.endCollection(withEnd: end, completion: completion)
            return
        }
        let collectionStart = builder.startDate ?? sessionStart
        let segments = workoutTrainingSegments(start: collectionStart, end: end, boundaries: boundaries)
        let laps = workoutDistanceLaps(start: collectionStart, end: end, boundaries: boundaries)
        guard !segments.isEmpty || !laps.isEmpty else {
            WatchKitConnection.shared.sendDebug("HealthKit no eligible laps or segments")
            builder.endCollection(withEnd: end, completion: completion)
            return
        }
        let events = segments.map { HKWorkoutEvent(type: .segment, dateInterval: $0, metadata: nil) } +
            laps.map { HKWorkoutEvent(type: .lap, dateInterval: $0.interval,
                                      metadata: [HKMetadataKeyLapLength: HKQuantity(unit: .meter(), doubleValue: $0.meters)]) }
        WatchKitConnection.shared.sendDebug("HealthKit laps=\(laps.count) segments=\(segments.count)")
        builder.addWorkoutEvents(events) { success, error in
            WatchKitConnection.shared.sendDebug("HealthKit events added=\(success) error=\(String(describing: error))")
            if let error = error { print("Watch workout events: \(error)") }
            builder.endCollection(withEnd: end, completion: completion)
        }
    }

    weak var delegate: WorkoutTrackingDelegate?

    override init() {
        super.init()
    }
}

extension WorkoutTracking {
    private func handleSendStatisticsData(_ statistics: HKStatistics) {
        switch statistics.quantityType {
        case HKQuantityType.quantityType(forIdentifier: .distanceCycling):
            let distanceUnit = HKUnit.mile()
            guard let value = statistics.mostRecentQuantity()?.doubleValue(for: distanceUnit) else {
                return
            }
            let roundedValue = Double( round( 1 * value ) / 1 )
            delegate?.didReceiveHealthKitDistanceCycling(roundedValue)
            
        case HKQuantityType.quantityType(forIdentifier: .activeEnergyBurned):
            let energyUnit = HKUnit.kilocalorie()
            guard let value = statistics.mostRecentQuantity()?.doubleValue(for: energyUnit) else {
                return
            }
            let roundedValue = Double( round( 1 * value ) / 1 )
            delegate?.didReceiveHealthKitActiveEnergyBurned(roundedValue)
        
        case HKQuantityType.quantityType(forIdentifier: .heartRate):
            let heartRateUnit = HKUnit.count().unitDivided(by: HKUnit.minute())
            guard let value = statistics.mostRecentQuantity()?.doubleValue(for: heartRateUnit) else {
                return
            }
            let roundedValue = Double( round( 1 * value ) / 1 )
            delegate?.didReceiveHealthKitHeartRate(roundedValue)
            
        case HKQuantityType.quantityType(forIdentifier: .stepCount):
            guard let stepCounts = HKQuantityType.quantityType(forIdentifier: .stepCount) else {
                return
            }
            let startOfDay = Calendar.current.startOfDay(for: Date())
            let predicate = HKQuery.predicateForSamples(withStart: startOfDay, end: Date(), options: .strictStartDate)
            
            let query = HKStatisticsQuery(quantityType: stepCounts, quantitySamplePredicate: predicate, options: .cumulativeSum) { [weak self] (_, result, error) in
                guard let weakSelf = self else {
                    return
                }
                var resultCount = 0.0
                guard let result = result else {
                    print("Failed to fetch steps rate")
                    return
                }
                
                if let sum = result.sumQuantity() {
                    resultCount = sum.doubleValue(for: HKUnit.count())
                    let now = NSDate().timeIntervalSince1970
                    let deltaT = now - WorkoutTracking.cadenceTimeStamp
                    let deltaC = resultCount - WorkoutTracking.cadenceLastSteps
                    WorkoutTracking.cadenceLastSteps = resultCount
                    WorkoutTracking.cadenceTimeStamp = now
                    weakSelf.delegate?.didReceiveHealthKitStepCounts(resultCount)
                    weakSelf.delegate?.didReceiveHealthKitStepCadence((deltaC / deltaT) * 60)
                } else {
                    print("Failed to fetch steps rate 2")
                }
            }
            healthStore.execute(query)
            return
        default:
            return
        }
    }
    
    func setSport(_ sport: Int) {
        self.sport = sport
    }
    
    private func configWorkout() {
        var activityType = HKWorkoutActivityType.cycling
        if self.sport == 1 {
            activityType = HKWorkoutActivityType.running
        } else if self.sport == 2 {
            activityType = HKWorkoutActivityType.walking
        } else if self.sport == 3 {
            activityType = HKWorkoutActivityType.elliptical
        } else if self.sport == 4 {
            activityType = HKWorkoutActivityType.rowing
        }
        
        configuration.activityType = activityType
        configuration.locationType = .indoor
        
        do {
            workoutSession = try HKWorkoutSession(healthStore: healthStore, configuration: configuration)
            workoutBuilder = workoutSession?.associatedWorkoutBuilder()
        } catch {
            return
        }
        
        workoutSession.delegate = self
        workoutBuilder.delegate = self
        
        workoutBuilder.dataSource = HKLiveWorkoutDataSource(healthStore: healthStore, workoutConfiguration: configuration)
    }
}

extension WorkoutTracking: WorkoutTrackingProtocol {
    static func authorizeHealthKit() {
        if HKHealthStore.isHealthDataAvailable() {
            let infoToRead = Set([
                HKSampleType.quantityType(forIdentifier: .stepCount)!,
                HKSampleType.quantityType(forIdentifier: .heartRate)!,
                /*HKSampleType.quantityType(forIdentifier: .distanceCycling)!,
                HKSampleType.quantityType(forIdentifier: .activeEnergyBurned)!,*/
                HKSampleType.workoutType()
                ])
            
            var infoToShare: Set<HKSampleType> = []
            
            if #available(watchOSApplicationExtension 11.0, *) {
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
            } else if #available(watchOSApplicationExtension 10.0, *) {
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
            } else {
                // Fallback on earlier versions
                infoToShare = Set([
                    HKSampleType.quantityType(forIdentifier: .stepCount)!,
                    HKSampleType.quantityType(forIdentifier: .heartRate)!,
                    HKSampleType.quantityType(forIdentifier: .distanceCycling)!,
                    HKSampleType.quantityType(forIdentifier: .distanceWalkingRunning)!,
                    HKSampleType.quantityType(forIdentifier: .activeEnergyBurned)!,
                    HKSampleType.quantityType(forIdentifier: .basalEnergyBurned)!,
                    HKSampleType.quantityType(forIdentifier: .flightsClimbed)!,
                    HKSampleType.workoutType()
                    ])
            }
            
            HKHealthStore().requestAuthorization(toShare: infoToShare, read: infoToRead) { (success, error) in
                if success {
                    print("Authorization healthkit success")
                } else if let error = error {
                    print(error)
                }
            }
        } else {
            print("HealthKit not avaiable")
        }
    }
    
    func startWorkOut() {
        segmentLock.lock()
        segmentBoundaries.removeAll()
        segmentSessionStart = Date()
        segmentLock.unlock()
        WorkoutTracking.lastDateMetric = Date()
        // Reset flights climbed and elevation gain for new workout
        WorkoutTracking.flightsClimbed = 0
        WorkoutTracking.elevationGain = 0
        WorkoutTracking.totalKcal = 0
        WatchKitConnection.totalKcal = 0
        print("Start workout")
        configWorkout()
        workoutSession.startActivity(with: Date())
        workoutBuilder.beginCollection(withStart: Date()) { (success, error) in
            print(success)
            if let error = error {
                print(error)
            }

            if self.sport > 0 {
                self.workoutBuilder.dataSource?.enableCollection(for: HKQuantityType.quantityType(forIdentifier: .distanceWalkingRunning)!, predicate: nil)
            }
        }
    }
    
    // Preserve the protocol's no-argument entry point for existing callers.
    func stopWorkOut() {
        stopWorkOut(saveToHealth: true)
    }

    func stopWorkOut(saveToHealth: Bool) {
        guard let workoutSession = workoutSession, let workoutBuilder = workoutBuilder else {
            print("Cannot stop workout: no active HealthKit session")
            return
        }
        print("Stop workout")
        WorkoutTracking.kcal = WatchKitConnection.kcal
        WorkoutTracking.totalKcal = WatchKitConnection.totalKcal
        WatchKitConnection.shared.sendDebug("stop pressed local watchKcal=\(WatchKitConnection.kcal) watchTotalKcal=\(WatchKitConnection.totalKcal) trackingKcal=\(WorkoutTracking.kcal) trackingTotalKcal=\(WorkoutTracking.totalKcal)")
        workoutSession.stopActivity(with: Date())
        if !saveToHealth {
            // Do not finish the builder: that would persist the workout and its samples.
            segmentLock.lock()
            segmentSessionStart = nil
            segmentBoundaries.removeAll()
            segmentLock.unlock()
            workoutBuilder.discardWorkout()
            workoutSession.end()
            WorkoutTracking.flightsClimbed = 0
            WorkoutTracking.elevationGain = 0
            WatchKitConnection.shared.sendDebug("watch workout discarded without saving to Apple Health")
            return
        }
        workoutSession.end()
        
        // Write active and basal calories
        guard let activeQuantityType = HKQuantityType.quantityType(
          forIdentifier: .activeEnergyBurned) else {
          return
        }

        let unit = HKUnit.kilocalorie()
        let activeEnergyBurned = WorkoutTracking.kcal
        let activeQuantity = HKQuantity(unit: unit,
                                       doubleValue: activeEnergyBurned)
        let basalEnergyBurned = max(WorkoutTracking.totalKcal - activeEnergyBurned, 0)
        WatchKitConnection.shared.sendDebug("stop energy samples active=\(activeEnergyBurned) total=\(WorkoutTracking.totalKcal) basal=\(basalEnergyBurned)")

        let startDate = workoutSession.startDate ?? WorkoutTracking.lastDateMetric

        let activeSample = HKCumulativeQuantitySeriesSample(type: activeQuantityType,
                                                           quantity: activeQuantity,
                                                           start: startDate,
                                                           end: Date())
        var energySamples = [activeSample]

        if basalEnergyBurned > 0,
           let basalQuantityType = HKQuantityType.quantityType(forIdentifier: .basalEnergyBurned) {
            let basalQuantity = HKQuantity(unit: unit,
                                           doubleValue: basalEnergyBurned)
            let basalSample = HKCumulativeQuantitySeriesSample(type: basalQuantityType,
                                                               quantity: basalQuantity,
                                                               start: startDate,
                                                               end: Date())
            energySamples.append(basalSample)
        }

        workoutBuilder.add(energySamples) {(success, error) in
            if let error = error {
                print("WatchWorkoutTracking energy calories: \(error.localizedDescription)")
                WatchKitConnection.shared.sendDebug("stop energy add error=\(error.localizedDescription) active=\(activeEnergyBurned) total=\(WorkoutTracking.totalKcal) basal=\(basalEnergyBurned)")
            } else {
                WatchKitConnection.shared.sendDebug("stop energy add success=\(success) active=\(activeEnergyBurned) total=\(WorkoutTracking.totalKcal) basal=\(basalEnergyBurned)")
            }
        }
                    
        let unitDistance = HKUnit.mile()
        let miles = WorkoutTracking.distance * 0.621371
        let quantityMiles = HKQuantity(unit: unitDistance,
                                  doubleValue: miles)
        
        if(sport == 0) {
            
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
                    print(error)
                }
                if WorkoutTracking.elevationGain > 0 {
                    self.workoutBuilder.addMetadata([HKMetadataKeyElevationAscended: HKQuantity(unit: HKUnit.meter(), doubleValue: WorkoutTracking.elevationGain)]) { (_, error) in
                        if let error = error {
                            print("WatchWorkoutTracking elevation metadata: \(error.localizedDescription)")
                        }
                    }
                }
                self.workoutBuilder.endCollection(withEnd: Date()) { (success, error) in
                    if let error = error {
                        print(error)
                    }
                    self.workoutBuilder.finishWorkout{ (workout, error) in
                        if let error = error {
                            print(error)
                        }
                        workout?.setValue(quantityMiles, forKey: "totalDistance")
                        // Set total energy burned on the workout
                        let totalEnergy = WorkoutTracking.totalKcal > 0 ? WorkoutTracking.totalKcal : activeEnergyBurned
                        let totalEnergyQuantity = HKQuantity(unit: unit, doubleValue: totalEnergy)
                        workout?.setValue(totalEnergyQuantity, forKey: "totalEnergyBurned")
                    }
                }
            }
        } else if(sport == 4) { // Rowing
             // Guard to check if steps quantity type is available
             guard let quantityTypeSteps = HKQuantityType.quantityType(
                 forIdentifier: .stepCount) else {
                 return
             }

             let stepsQuantity = HKQuantity(unit: HKUnit.count(), doubleValue: Double(WorkoutTracking.steps))
             
             // Create a sample for total steps
             let sampleSteps = HKCumulativeQuantitySeriesSample(
                 type: quantityTypeSteps,
                 quantity: stepsQuantity,
                 start: startDate,
                 end: Date())

             // Add the steps sample to workout builder
             workoutBuilder.add([sampleSteps]) { (success, error) in
                 if let error = error {
                     print(error)
                 }
             }
             
             let quantityTypeDistance: HKQuantityType?
             if #available(watchOSApplicationExtension 11.0, *) {
                 quantityTypeDistance = HKQuantityType.quantityType(forIdentifier: .distanceRowing)
             } else {
                 quantityTypeDistance = HKQuantityType.quantityType(forIdentifier: .distanceWalkingRunning)
             }
             
             guard let typeDistance = quantityTypeDistance else {
                 return
             }
       
             let sampleDistance = HKCumulativeQuantitySeriesSample(type: typeDistance,
                                                           quantity: quantityMiles,
                                                           start: startDate,
                                                           end: Date())
             
             workoutBuilder.add([sampleDistance]) {(success, error) in
                 if let error = error {
                     print(error)
                 }
                 if WorkoutTracking.elevationGain > 0 {
                     self.workoutBuilder.addMetadata([HKMetadataKeyElevationAscended: HKQuantity(unit: HKUnit.meter(), doubleValue: WorkoutTracking.elevationGain)]) { (_, error) in
                         if let error = error {
                             print("WatchWorkoutTracking elevation metadata: \(error.localizedDescription)")
                         }
                     }
                 }
                 self.workoutBuilder.endCollection(withEnd: Date()) { (success, error) in
                     if let error = error {
                         print(error)
                     }
                     self.workoutBuilder.finishWorkout{ (workout, error) in
                         if let error = error {
                             print(error)
                         }
                         workout?.setValue(quantityMiles, forKey: "totalDistance")
                         // Set total energy burned on the workout
                         let totalEnergy = WorkoutTracking.totalKcal > 0 ? WorkoutTracking.totalKcal : activeEnergyBurned
                         let totalEnergyQuantity = HKQuantity(unit: unit, doubleValue: totalEnergy)
                         workout?.setValue(totalEnergyQuantity, forKey: "totalEnergyBurned")
                     }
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

            let sampleDistance = HKCumulativeQuantitySeriesSample(type: quantityTypeDistance,
                                                          quantity: quantityMiles,
                                                          start: startDate,
                                                          end: Date())

            // Create flights climbed sample if available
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
                    print("WatchWorkoutTracking: Adding flights climbed to workout: \(WorkoutTracking.flightsClimbed)")
                }
            }

            // Add all samples to the workout builder
            workoutBuilder.add(samplesToAdd) { (success, error) in
                if let error = error {
                    print(error)
                }

                if WorkoutTracking.elevationGain > 0 {
                    self.workoutBuilder.addMetadata([HKMetadataKeyElevationAscended: HKQuantity(unit: HKUnit.meter(), doubleValue: WorkoutTracking.elevationGain)]) { (_, error) in
                        if let error = error {
                            print("WatchWorkoutTracking elevation metadata: \(error.localizedDescription)")
                        }
                    }
                }

                // Persist interval events before ending the builder.
                self.endCollectionWithSegments(self.workoutBuilder, end: Date()) { (success, error) in
                    if let error = error {
                        print(error)
                    }

                    // Finish the workout and save metrics
                    self.workoutBuilder.finishWorkout { (workout, error) in
                        if let error = error {
                            print(error)
                        }
                        let savedEvents = workout?.workoutEvents ?? []
                        WatchKitConnection.shared.sendDebug("HealthKit saved laps=\(savedEvents.filter { $0.type == .lap }.count) segments=\(savedEvents.filter { $0.type == .segment }.count) error=\(String(describing: error))")
                        workout?.setValue(stepsQuantity, forKey: "totalSteps")
                        workout?.setValue(quantityMiles, forKey: "totalDistance")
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
        
   
    }
    
    func fetchStepCounts() {
        guard let stepCounts = HKQuantityType.quantityType(forIdentifier: .stepCount) else {
            return
        }
        let startOfDay = Calendar.current.startOfDay(for: Date())
        let predicate = HKQuery.predicateForSamples(withStart: startOfDay, end: Date(), options: .strictStartDate)

        let query = HKStatisticsQuery(quantityType: stepCounts, quantitySamplePredicate: predicate, options: .cumulativeSum) { [weak self] (_, result, error) in
            guard let weakSelf = self else {
                return
            }
            var resultCount = 0.0
            guard let result = result else {
                print("Failed to fetch steps rate")
                return
            }

            if let sum = result.sumQuantity() {
                resultCount = sum.doubleValue(for: HKUnit.count())
                weakSelf.delegate?.didReceiveHealthKitStepCounts(resultCount)
            } else {
                print("Failed to fetch steps rate 2")
            }
        }
        healthStore.execute(query)
    }
}

extension WorkoutTracking: HKLiveWorkoutBuilderDelegate {
    func workoutBuilder(_ workoutBuilder: HKLiveWorkoutBuilder, didCollectDataOf collectedTypes: Set<HKSampleType>) {
        print("GET DATA: \(Date())")
        for type in collectedTypes {
            guard let quantityType = type as? HKQuantityType else {
                return
            }
            
            if let statistics = workoutBuilder.statistics(for: quantityType) {
                handleSendStatisticsData(statistics)
            }
        }
        
        if(sport == 0) {
            if #available(watchOSApplicationExtension 10.0, *) {            
                let wattPerInterval = HKQuantity(unit: HKUnit.watt(),
                                                doubleValue: WorkoutTracking.power)
                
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
                workoutBuilder.add([wattPerIntervalSample]) {(success, error) in
                    if let error = error {
                        print(error)
                    }
                }

                let cadencePerInterval = HKQuantity(unit: HKUnit.count().unitDivided(by: HKUnit.second()),
                                                    doubleValue: WorkoutTracking.cadence / 60.0)
                
                guard let cadenceType = HKQuantityType.quantityType(
                    forIdentifier: .cyclingCadence) else {
                return
                }
                let cadencePerIntervalSample = HKQuantitySample(type: cadenceType,
                                                                quantity: cadencePerInterval,
                                                            start: WorkoutTracking.lastDateMetric,
                                                            end: Date())
                workoutBuilder.add([cadencePerIntervalSample]) {(success, error) in
                    if let error = error {
                        print(error)
                    }
                }
                
                let speedPerInterval = HKQuantity(unit: HKUnit.meter().unitDivided(by: HKUnit.second()),
                                                doubleValue: WorkoutTracking.speed * 0.277778)
                
                guard let speedType = HKQuantityType.quantityType(
                    forIdentifier: .cyclingSpeed) else {
                return
                }
                let speedPerIntervalSample = HKQuantitySample(type: speedType,
                                                                quantity: speedPerInterval,
                                                            start: WorkoutTracking.lastDateMetric,
                                                            end: Date())
                workoutBuilder.add([speedPerIntervalSample]) {(success, error) in
                    if let error = error {
                        print(error)
                    }
                }

            } else {
                // Fallback on earlier versions
            }
        } else if(sport == 1) {
            if #available(watchOSApplicationExtension 10.0, *) {
                let wattPerInterval = HKQuantity(unit: HKUnit.watt(),
                                                doubleValue: WorkoutTracking.power)
                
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
                workoutBuilder.add([wattPerIntervalSample]) {(success, error) in
                    if let error = error {
                        print(error)
                    }
                }
            
                let speedPerInterval = HKQuantity(unit: HKUnit.meter().unitDivided(by: HKUnit.second()),
                                                doubleValue: WorkoutTracking.speed * 0.277778)
                
                guard let speedType = HKQuantityType.quantityType(
                    forIdentifier: .runningSpeed) else {
                return
                }
                let speedPerIntervalSample = HKQuantitySample(type: speedType,
                                                                quantity: speedPerInterval,
                                                            start: WorkoutTracking.lastDateMetric,
                                                            end: Date())
                workoutBuilder.add([speedPerIntervalSample]) {(success, error) in
                    if let error = error {
                        print(error)
                    }
                }

            } else {
                // Fallback on earlier versions
            }
        } else if(sport == 2) {
            if #available(watchOSApplicationExtension 10.0, *) {
                let speedPerInterval = HKQuantity(unit: HKUnit.meter().unitDivided(by: HKUnit.second()),
                                                doubleValue: WorkoutTracking.speed * 0.277778)
                
                guard let speedType = HKQuantityType.quantityType(
                    forIdentifier: .walkingSpeed) else {
                return
                }
                let speedPerIntervalSample = HKQuantitySample(type: speedType,
                                                                quantity: speedPerInterval,
                                                            start: WorkoutTracking.lastDateMetric,
                                                            end: Date())
                workoutBuilder.add([speedPerIntervalSample]) {(success, error) in
                    if let error = error {
                        print(error)
                    }
                }

            } else {
                // Fallback on earlier versions
            }
        }
        
        WorkoutTracking.lastDateMetric = Date()
    }
    
    func workoutBuilderDidCollectEvent(_ workoutBuilder: HKLiveWorkoutBuilder) {
        
    }
}

extension WorkoutTracking: HKWorkoutSessionDelegate {
    func workoutSession(_ workoutSession: HKWorkoutSession, didChangeTo toState: HKWorkoutSessionState, from fromState: HKWorkoutSessionState, date: Date) {
        
    }
    
    func workoutSession(_ workoutSession: HKWorkoutSession, didFailWithError error: Error) {
        
    }
}
