import CoreBluetooth

let RSCServiceUuid = CBUUID(string: "0x1814");
let RSCFeatureUuid = CBUUID(string: "0x2a54");
let RSCSensorLocationUuid = CBUUID(string: "0x2a5d");
let RSCMeasurementUuid = CBUUID(string: "0x2a53");
let RSCControlPointUuid = CBUUID(string: "0x2a55");

let treadmilldataUuid = CBUUID(string: "0x2ACD");

let forwardedTreadmillFTMSFeatures = Data([0x0d, 0x14, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00])

@objc public class virtualtreadmill_zwift: NSObject {
    private var peripheralManager: BLEPeripheralManagerTreadmillZwift!

    @objc public init(garmin_bluetooth_compatibility: Bool, bike_cadence_sensor: Bool, disable_hr: Bool) {
      super.init()
        peripheralManager = BLEPeripheralManagerTreadmillZwift(garmin_bluetooth_compatibility: garmin_bluetooth_compatibility, bike_cadence_sensor: bike_cadence_sensor, disable_hr: disable_hr)
    }
    
    @objc public func updateHeartRate(HeartRate: UInt8)
    {
        peripheralManager.heartRate = HeartRate
    }
    
    @objc public func readCurrentSlope() -> Double
    {
        return peripheralManager.CurrentSlope;
    }

    @objc public func lastChangeCurrentSlope() -> UInt64
    {
        return peripheralManager.lastCurrentSlope;
    }
    
    @objc public func readPowerRequested() -> Double
    {
        return peripheralManager.PowerRequested;
    }
    
    @objc public func readRequestedSpeed() -> Double
    {
        return peripheralManager.RequestedSpeed;
    }

    @objc public func lastChangeRequestedSpeed() -> UInt64
    {
        return peripheralManager.lastRequestedSpeed;
    }

    @objc(enableControlPointForwardingWithSpeedRange:inclineRange:)
    public func enableControlPointForwarding(speedRange: Data, inclineRange: Data) {
        peripheralManager.supportedSpeedRange = speedRange
        peripheralManager.supportedInclineRange = inclineRange
        peripheralManager.forwardControlPointWrites = true
    }

    @objc public func takeControlPointWrite() -> Data? {
        return peripheralManager.takeControlPointWrite()
    }

    @objc public func clearControlPointWrites() {
        peripheralManager.controlPointWrites.clear()
    }
    
    @objc public func updateFTMS(normalizeSpeed: UInt16, currentCadence: UInt16, currentResistance: UInt8, currentWatt: UInt16, currentInclination: UInt16, currentDistance: UInt64, elapsedTimeSeconds: UInt16) -> Bool
    {
        peripheralManager.NormalizeSpeed = normalizeSpeed
        peripheralManager.CurrentCadence = currentCadence
        peripheralManager.CurrentResistance = currentResistance
        peripheralManager.CurrentWatt = currentWatt
        peripheralManager.CurrentInclination = currentInclination
        peripheralManager.CurrentDistance = currentDistance
        peripheralManager.ElapsedTimeSeconds = elapsedTimeSeconds
        return peripheralManager.connected;
    }
}

let wahooRunServiceUUID = CBUUID(string: "A026EE0E-0A7D-4AB3-97FA-F1500F9FEB8B")
let wahooRunNotifyUUID = CBUUID(string: "A026E03D-0A7D-4AB3-97FA-F1500F9FEB8B")
let wahooRunWriteUUID = CBUUID(string: "A026E03E-0A7D-4AB3-97FA-F1500F9FEB8B")

// Wahoo Run grade is a signed little-endian value in hundredths of a percent.
func wahooRunGrade(_ data: Data) -> Int16? {
    let bytes = Array(data)
    guard bytes.count >= 3, bytes[0] == 0x11 else { return nil }
    return Int16(bitPattern: UInt16(bytes[1]) | (UInt16(bytes[2]) << 8))
}

// The forwarding queue already serializes FTMS simulation commands with Stop.
func wahooRunSimulationCommand(_ grade: Int16) -> Data {
    let bits = UInt16(bitPattern: grade)
    return Data([0x11, 0, 0, UInt8(bits & 0xff), UInt8(bits >> 8), 0, 0])
}

func makeWahooRunService() -> CBMutableService {
    let service = CBMutableService(type: wahooRunServiceUUID, primary: true)
    let notify = CBMutableCharacteristic(type: wahooRunNotifyUUID,
        properties: [.read, .writeWithoutResponse, .notify], value: nil,
        permissions: [.readable, .writeable])
    let write = CBMutableCharacteristic(type: wahooRunWriteUUID,
        properties: [.writeWithoutResponse, .indicate], value: nil, permissions: [.writeable])
    service.characteristics = [notify, write]
    return service
}

// Used only when a physical treadmill opts into raw FTMS forwarding.
final class TreadmillControlPointWriteQueue {
  private var writes: [Data] = []
  private let lock = NSLock()

  func take() -> Data? {
    lock.lock()
    defer { lock.unlock() }
    return writes.isEmpty ? nil : writes.removeFirst()
  }

  func clear(keepingStop: Bool = false) {
    lock.lock()
    defer { lock.unlock() }
    if keepingStop {
        writes = writes.filter { $0.first == 0x08 || $0 == Data([0x02, 0x00, 0x00]) }
    } else {
        writes.removeAll()
    }
  }

  func enqueue(_ data: Data) -> CBATTError.Code {
    let minimumLengths: [UInt8: Int] = [0x00: 1, 0x01: 1, 0x02: 3, 0x03: 3, 0x07: 1, 0x08: 2, 0x11: 7]
    guard let opcode = data.first, let minimumLength = minimumLengths[opcode] else { return .requestNotSupported }
    guard data.count >= minimumLength else { return .invalidAttributeValueLength }
    lock.lock()
    defer { lock.unlock() }
    // A Stop supersedes commands waiting for the Qt event loop to poll them.
    if data.first == 0x08 || data == Data([0x02, 0x00, 0x00]) {
        writes.removeAll()
    }
    guard writes.count < 16 else { return .insufficientResources }
    writes.append(data)
    return .success
  }
}

class BLEPeripheralManagerTreadmillZwift: NSObject, CBPeripheralManagerDelegate {
  var forwardControlPointWrites = false
  var supportedSpeedRange = Data()
  var supportedInclineRange = Data()
  let controlPointWrites = TreadmillControlPointWriteQueue()

  func takeControlPointWrite() -> Data? {
    return controlPointWrites.take()
  }
  private var garmin_bluetooth_compatibility: Bool = false
  private var bike_cadence_sensor: Bool = false
  private var disable_hr: Bool = false
  private var peripheralManager: CBPeripheralManager!
  let SwiftDebug = swiftDebug()

  private var heartRateService: CBMutableService!
  private var heartRateCharacteristic: CBMutableCharacteristic!
  public var heartRate:UInt8! = 0

  private var FitnessMachineService: CBMutableService!
  private var FitnessMachineFeatureCharacteristic: CBMutableCharacteristic!
  private var supported_resistance_level_rangeCharacteristic: CBMutableCharacteristic!
  private var FitnessMachineControlPointCharacteristic: CBMutableCharacteristic!
  private var indoorbikeCharacteristic: CBMutableCharacteristic!
  private var treadmilldataCharacteristic: CBMutableCharacteristic!
  private var FitnessMachinestatusCharacteristic: CBMutableCharacteristic!
  private var TrainingStatusCharacteristic: CBMutableCharacteristic!
    public var CurrentSlope: Double! = 0
    public var PowerRequested: Double! = 0
    public var NormalizeSpeed: UInt16! = 0
    public var CurrentCadence: UInt16! = 0
    public var CurrentResistance: UInt8! = 0
    public var CurrentWatt: UInt16! = 0
    public var CurrentInclination: UInt16! = 0
    public var CurrentDistance: UInt64! = 0
    public var ElapsedTimeSeconds: UInt16! = 0
    public var lastCurrentSlope: UInt64! = 0;
    public var lastRequestedSpeed: UInt64! = 0;
    public var RequestedSpeed: Double! = 0
    
    public var serviceToggle: UInt8 = 0

  private var rscService: CBMutableService!
  private var rscFeatureCharacteristic: CBMutableCharacteristic!
  private var rscSensorLocationCharacteristic: CBMutableCharacteristic!
  private var rscMeasurementCharacteristic: CBMutableCharacteristic!
  private var rscControlPointCharacteristic: CBMutableCharacteristic!
    
  public var connected: Bool = false

  private var notificationTimer: Timer! = nil
  //var delegate: BLEPeripheralManagerDelegate?

  init(garmin_bluetooth_compatibility: Bool, bike_cadence_sensor: Bool, disable_hr: Bool) {
    super.init()
      self.garmin_bluetooth_compatibility = garmin_bluetooth_compatibility
      self.bike_cadence_sensor = bike_cadence_sensor
      self.disable_hr = disable_hr
    SwiftDebug.qtDebug("virtualtreadmill_zwift: standalone HR service " + (disable_hr ? "disabled" : "enabled"))
    peripheralManager = CBPeripheralManager(delegate: self, queue: nil)
  }
  
  func peripheralManagerDidUpdateState(_ peripheral: CBPeripheralManager) {
    switch peripheral.state {
    case .poweredOn:
      SwiftDebug.qtDebug("virtualtreadmill_zwift: Peripheral manager is up and running")
      
        if(!garmin_bluetooth_compatibility) {
            // Without the standalone HR service, FTMS still carries heart rate
            // in Treadmill Data (0x2ACD), preserving Runna speed/incline control.
            if !disable_hr {
                self.heartRateService = CBMutableService(type: heartRateServiceUUID, primary: true)
                let characteristicProperties: CBCharacteristicProperties = [.notify, .read, .write]
                let characteristicPermissions: CBAttributePermissions = [.readable]
                self.heartRateCharacteristic = CBMutableCharacteristic(type: heartRateCharacteristicUUID,
                                                                       properties: characteristicProperties,
                                                                       value: nil,
                                                                       permissions: characteristicPermissions)

                heartRateService.characteristics = [heartRateCharacteristic]
                self.peripheralManager.add(heartRateService)
            }

            self.FitnessMachineService = CBMutableService(type: FitnessMachineServiceUuid, primary: true)
            
            let FitnessMachineFeatureProperties: CBCharacteristicProperties = [.read]
            let FitnessMachineFeaturePermissions: CBAttributePermissions = [.readable]
            self.FitnessMachineFeatureCharacteristic = CBMutableCharacteristic(type: FitnessMachineFeatureCharacteristicUuid,
                                                                               properties: FitnessMachineFeatureProperties,
                                                                               value: forwardControlPointWrites ? forwardedTreadmillFTMSFeatures : Data (bytes: [0x83, 0x14, 0x00, 0x00, 0x0c, 0xe0, 0x00, 0x00]),
                                                                               permissions: FitnessMachineFeaturePermissions)
            
            let supported_resistance_level_rangeProperties: CBCharacteristicProperties = [.read]
            let supported_resistance_level_rangePermissions: CBAttributePermissions = [.readable]
            self.supported_resistance_level_rangeCharacteristic = CBMutableCharacteristic(type: supported_resistance_level_rangeCharacteristicUuid,
                                                                                          properties: supported_resistance_level_rangeProperties,
                                                                                          value: Data (bytes: [0x0A, 0x00, 0x96, 0x00, 0x0A, 0x00]),
                                                                                          permissions: supported_resistance_level_rangePermissions)
            
            let FitnessMachineControlPointProperties: CBCharacteristicProperties = [.indicate, .write]
            let FitnessMachineControlPointPermissions: CBAttributePermissions = [.writeable]
            self.FitnessMachineControlPointCharacteristic = CBMutableCharacteristic(type: FitnessMachineControlPointUuid,
                                                                                    properties: FitnessMachineControlPointProperties,
                                                                                    value: nil,
                                                                                    permissions: FitnessMachineControlPointPermissions)
            
            let indoorbikeProperties: CBCharacteristicProperties = [.notify, .read]
            let indoorbikePermissions: CBAttributePermissions = [.readable]
            self.indoorbikeCharacteristic = CBMutableCharacteristic(type: indoorbikeUuid,
                                                                    properties: indoorbikeProperties,
                                                                    value: nil,
                                                                    permissions: indoorbikePermissions)
            
            let treadmilldataProperties: CBCharacteristicProperties = [.notify, .read]
            let treadmilldataPermissions: CBAttributePermissions = [.readable]
            self.treadmilldataCharacteristic = CBMutableCharacteristic(type: treadmilldataUuid,
                                                                       properties: treadmilldataProperties,
                                                                       value: nil,
                                                                       permissions: treadmilldataPermissions)
            
            let FitnessMachinestatusProperties: CBCharacteristicProperties = [.notify]
            let FitnessMachinestatusPermissions: CBAttributePermissions = [.readable]
            self.FitnessMachinestatusCharacteristic = CBMutableCharacteristic(type: FitnessMachinestatusUuid,
                                                                              properties: FitnessMachinestatusProperties,
                                                                              value: nil,
                                                                              permissions: FitnessMachinestatusPermissions)
            
            let TrainingStatusProperties: CBCharacteristicProperties = [.read]
            let TrainingStatusPermissions: CBAttributePermissions = [.readable]
            self.TrainingStatusCharacteristic = CBMutableCharacteristic(type: TrainingStatusUuid,
                                                                        properties: TrainingStatusProperties,
                                                                        value: Data (bytes: [0x00, 0x01]),
                                                                        permissions: TrainingStatusPermissions)
            
            FitnessMachineService.characteristics = [FitnessMachineFeatureCharacteristic,
                                                     supported_resistance_level_rangeCharacteristic,
                                                     FitnessMachineControlPointCharacteristic,
                                                     indoorbikeCharacteristic,
                                                     treadmilldataCharacteristic,
                                                     FitnessMachinestatusCharacteristic,
                                                     TrainingStatusCharacteristic ]
            if forwardControlPointWrites {
                let speedRange = CBMutableCharacteristic(type: CBUUID(string: "2AD4"), properties: [.read],
                                                        value: supportedSpeedRange, permissions: [.readable])
                let inclineRange = CBMutableCharacteristic(type: CBUUID(string: "2AD5"), properties: [.read],
                                                          value: supportedInclineRange, permissions: [.readable])
                FitnessMachineService.characteristics?.append(contentsOf: [speedRange, inclineRange])
            }
            
            self.peripheralManager.add(FitnessMachineService)
        }
        
        // Keep the existing advertisement unchanged; clients discover this service after pairing.
        self.peripheralManager.add(makeWahooRunService())

        self.rscService = CBMutableService(type: RSCServiceUuid, primary: true)
        
        let rscFeatureProperties: CBCharacteristicProperties = [.read]
        let rscFeaturePermissions: CBAttributePermissions = [.readable]
        self.rscFeatureCharacteristic = CBMutableCharacteristic(type: RSCFeatureUuid,
                                                              properties: rscFeatureProperties,
                                                              value: Data (bytes: [0x02, 0x00]),
                                                              permissions: rscFeaturePermissions)

        let rscSensorLocationProperties: CBCharacteristicProperties = [.read]
        let rscSensorLocationPermissions: CBAttributePermissions = [.readable]
        self.rscSensorLocationCharacteristic = CBMutableCharacteristic(type: RSCSensorLocationUuid,
                                                              properties: rscSensorLocationProperties,
                                                              value: Data (bytes: [0x01]),
                                                              permissions: rscSensorLocationPermissions)

        let rscMeasurementProperties: CBCharacteristicProperties = [.notify, .read]
        let rscMeasurementPermissions: CBAttributePermissions = [.readable]
        self.rscMeasurementCharacteristic = CBMutableCharacteristic(type: RSCMeasurementUuid,
                                                              properties: rscMeasurementProperties,
                                                              value: nil,
                                                              permissions: rscMeasurementPermissions)

        let rscControlPointProperties: CBCharacteristicProperties = [.indicate, .write]
        let rscControlPointPermissions: CBAttributePermissions = [.writeable]
        self.rscControlPointCharacteristic = CBMutableCharacteristic(type: RSCControlPointUuid,
                                                              properties: rscControlPointProperties,
                                                              value: nil,
                                                              permissions: rscControlPointPermissions)
        
        rscService.characteristics = [rscFeatureCharacteristic, rscSensorLocationCharacteristic,
                                      rscMeasurementCharacteristic, rscControlPointCharacteristic ]
        self.peripheralManager.add(rscService)

    default:
      SwiftDebug.qtDebug("virtualtreadmill_zwift: Peripheral manager is down")
    }
  }
    
  func peripheralManager(_ peripheral: CBPeripheralManager, didAdd service: CBService, error: Error?) {
    if let uwError = error {
      SwiftDebug.qtDebug("virtualtreadmill_zwift: Failed to add service with error: \(uwError.localizedDescription)")
      return
    }
    
      if(!garmin_bluetooth_compatibility) {
          // Keep the pre-existing advertisement by default. The existing
          // bike_heartrate_service switch removes only 0x180D when enabled.
          let advertisedServices: [CBUUID] = disable_hr
              ? [FitnessMachineServiceUuid, RSCServiceUuid]
              : [heartRateServiceUUID, FitnessMachineServiceUuid, RSCServiceUuid]
          let advertisementData = [CBAdvertisementDataLocalNameKey: "QZ",
                                CBAdvertisementDataServiceUUIDsKey: advertisedServices] as [String : Any]
          peripheralManager.startAdvertising(advertisementData)
      } else {
          let advertisementData = [CBAdvertisementDataLocalNameKey: "QZ",
                                CBAdvertisementDataServiceUUIDsKey: [RSCServiceUuid]] as [String : Any]
          peripheralManager.startAdvertising(advertisementData)
      }
    
    SwiftDebug.qtDebug("virtualtreadmill_zwift: Successfully added service")
  }
  
  
  func peripheralManagerDidStartAdvertising(_ peripheral: CBPeripheralManager, error: Error?) {
    if let uwError = error {
      SwiftDebug.qtDebug("virtualtreadmill_zwift: Failed to advertise with error: \(uwError.localizedDescription)")
      return
    }
    
    SwiftDebug.qtDebug("virtualtreadmill_zwift: Started advertising")
    
  }
  
    func peripheralManager(_ peripheral: CBPeripheralManager, didReceiveWrite requests: [CBATTRequest]) {
        if let request = requests.first, request.characteristic.uuid == wahooRunWriteUUID {
            for item in requests {
                let bytes = item.value?.map { String(format: "%02x", $0) }.joined(separator: " ") ?? "nil"
                SwiftDebug.qtDebug("virtualtreadmill_zwift: Wahoo Run write offset=\(item.offset) length=\(item.value?.count ?? 0) bytes=\(bytes)")
            }
            // Do not apply a partial batch of physical control writes.
            guard requests.count == 1, request.offset == 0, let data = request.value else {
                peripheral.respond(to: request, withResult: .invalidAttributeValueLength)
                return
            }
            guard let grade = wahooRunGrade(data) else {
                peripheral.respond(to: request, withResult: data.count < 3 ? .invalidAttributeValueLength : .requestNotSupported)
                SwiftDebug.qtDebug("virtualtreadmill_zwift: Wahoo Run rejected malformed write")
                return
            }
            if forwardControlPointWrites {
                let result = controlPointWrites.enqueue(wahooRunSimulationCommand(grade))
                peripheral.respond(to: request, withResult: result)
                guard result == .success else { return }
            } else {
                CurrentSlope = Double(grade)
                lastCurrentSlope = UInt64(Date().timeIntervalSince1970)
                peripheral.respond(to: request, withResult: .success)
            }
            connected = true
            SwiftDebug.qtDebug("virtualtreadmill_zwift: Wahoo Run received grade \(Double(grade) / 100.0)%")
            return
        }
        if forwardControlPointWrites {
            for request in requests {
                guard request.characteristic == FitnessMachineControlPointCharacteristic,
                      let data = request.value, let opcode = data.first else {
                    peripheral.respond(to: request, withResult: .writeNotPermitted)
                    continue
                }
                let result = controlPointWrites.enqueue(data)
                guard result == .success else {
                    peripheral.respond(to: request, withResult: result)
                    continue
                }
                connected = true
                peripheral.respond(to: request, withResult: .success)
                peripheral.updateValue(Data([0x80, opcode, 0x01]), for: FitnessMachineControlPointCharacteristic,
                                       onSubscribedCentrals: nil)
            }
            return
        }
        if requests.first!.characteristic == self.FitnessMachineControlPointCharacteristic {
          if(requests.first!.value?.first == 0x11)
          {
                   var high : Int16 = ((Int16)(requests.first!.value![4])) << 8;
                     self.CurrentSlope = (Double)((Int16)(requests.first!.value![3]) + high);
                
                self.lastCurrentSlope = UInt64(Date().timeIntervalSince1970)
              
              SwiftDebug.qtDebug("virtualtreadmill_zwift: new requested slope \(self.CurrentSlope)")
          }
          else if(requests.first!.value?.first == 0x03)
          {
              var high : Int16 = ((Int16)(requests.first!.value![2])) << 8;
              self.CurrentSlope = ((Double)((Int16)(requests.first!.value![1]) + high)) * 10.0;
                
              self.lastCurrentSlope = UInt64(Date().timeIntervalSince1970)
              
              SwiftDebug.qtDebug("virtualtreadmill_zwift: new requested slope \(self.CurrentSlope)")
          }
            else if(requests.first!.value?.first == 0x05)
          {
                var high : UInt16 = (((UInt16)(requests.first!.value![2])) << 8);
                self.PowerRequested = (Double)((UInt16)(requests.first!.value![1]) + high);
          }
          else if(requests.first!.value?.first == 0x02)
          {
                // Set Target Speed
                let a = requests.first!.value![1]
                let b = requests.first!.value![2]
                
                let uspeed = UInt16(a) + (UInt16(b) << 8)
                let requestSpeed = Double(uspeed) / 100.0
                
                self.RequestedSpeed = requestSpeed
                self.lastRequestedSpeed = UInt64(Date().timeIntervalSince1970)
                
                SwiftDebug.qtDebug("virtualtreadmill_zwift: new requested speed \(requestSpeed)")
          }
          self.connected = true;
          self.peripheralManager.respond(to: requests.first!, withResult: .success)
          SwiftDebug.qtDebug("virtualtreadmill_zwift: Responded successfully to a read request")
           
          let funcCode: UInt8 = requests.first!.value![0]
          var response: [UInt8] = [0x80, funcCode , 0x01]
          let responseData = Data(bytes: &response, count: 3)
            
          self.peripheralManager.updateValue(responseData, for: self.FitnessMachineControlPointCharacteristic, onSubscribedCentrals: nil)
      }
    }
    
  func peripheralManager(_ peripheral: CBPeripheralManager, didReceiveRead request: CBATTRequest) {
    if request.characteristic.uuid == wahooRunNotifyUUID {
      request.value = Data()
      peripheral.respond(to: request, withResult: .success)
      return
    }
    if request.characteristic == self.heartRateCharacteristic {
      request.value = self.calculateHeartRate()
      self.peripheralManager.respond(to: request, withResult: .success)
      SwiftDebug.qtDebug("virtualtreadmill_zwift: Responded successfully to a read request")
    }
  }
  
  func peripheralManager(_ peripheral: CBPeripheralManager, central: CBCentral, didSubscribeTo characteristic: CBCharacteristic) {
    SwiftDebug.qtDebug("virtualtreadmill_zwift: Successfully subscribed")
     self.connected = true
    updateSubscribers();
    self.startSendingDataToSubscribers()
  }
  
  func peripheralManager(_ peripheral: CBPeripheralManager, central: CBCentral, didUnsubscribeFrom characteristic: CBCharacteristic) {
    if forwardControlPointWrites && characteristic == FitnessMachineControlPointCharacteristic {
        controlPointWrites.clear(keepingStop: true)
    }
    //self.notificationTimer.invalidate()
     self.connected = false
    SwiftDebug.qtDebug("virtualtreadmill_zwift: Successfully unsubscribed")
  }

  func startSendingDataToSubscribers() {
    if self.notificationTimer == nil {
        self.notificationTimer = Timer.scheduledTimer(timeInterval: 0.3, target: self, selector: #selector(self.updateSubscribers), userInfo: nil, repeats: true)
        }
  }

  func peripheralManagerIsReady(toUpdateSubscribers peripheral: CBPeripheralManager) {
    SwiftDebug.qtDebug("virtualtreadmill_zwift: Peripheral manager is ready to update subscribers")
    updateSubscribers();
    self.startSendingDataToSubscribers()
  }

  func calculateHeartRate() -> Data {
    //self.delegate?.BLEPeripheralManagerDidSendValue(self.heartRate)
    var heartRateBPM: [UInt8] = [0, self.heartRate, 0, 0, 0, 0, 0, 0]
    let heartRateData = Data(bytes: &heartRateBPM, count: heartRateBPM.count)
    return heartRateData
  }
    
    func calculateIndoorBike() -> Data {
        let flags0:UInt8 = 0x64
        let flags1:UInt8 = 0x02
      //self.delegate?.BLEPeripheralManagerCSCDidSendValue(flags, crankRevolutions: self.crankRevolutions, lastCrankEventTime: self.lastCrankEventTime)
        var indoorBike: [UInt8] = [flags0, flags1, (UInt8)(self.NormalizeSpeed & 0xFF), (UInt8)((self.NormalizeSpeed >> 8) & 0xFF),  (UInt8)(self.CurrentCadence & 0xFF), (UInt8)((self.CurrentCadence >> 8) & 0xFF), self.CurrentResistance, 0x00, (UInt8)(self.CurrentWatt & 0xFF), (UInt8)((self.CurrentWatt >> 8) & 0xFF),
                                   self.heartRate, 0x00]
      let indoorBikeData = Data(bytes: &indoorBike, count: 12)
      return indoorBikeData
    }

    func calculateTreadmillData() -> Data {
        let flags0:UInt8 = bike_cadence_sensor ? 0x0C : 0x0E // old behavior (0x0C) vs new behavior with average speed (0x0E)
        let flagsMSO:UInt8 = 0x05 // HR (bit 0 of MSO) | ElapsedTime (bit 2 of MSO)

        var treadmillData: [UInt8]

        if bike_cadence_sensor {
            // Old behavior: no average speed
            treadmillData = [flags0, flagsMSO, (UInt8)(self.NormalizeSpeed & 0xFF), (UInt8)((self.NormalizeSpeed >> 8) & 0xFF),
                            (UInt8)(self.CurrentDistance & 0xFF), (UInt8)((self.CurrentDistance >> 8) & 0xFF), (UInt8)((self.CurrentDistance >> 16) & 0xFF),
                            (UInt8)(self.CurrentInclination & 0xFF), (UInt8)((self.CurrentInclination >> 8) & 0xFF),
                            (UInt8)(self.CurrentInclination & 0xFF), (UInt8)((self.CurrentInclination >> 8) & 0xFF),
                            self.heartRate,
                            (UInt8)(self.ElapsedTimeSeconds & 0xFF), (UInt8)((self.ElapsedTimeSeconds >> 8) & 0xFF)]
        } else {
            // New behavior: include average speed
            var avgSpeed: UInt16 = 0
            if self.ElapsedTimeSeconds > 0 {
                let distanceMeters = Double(self.CurrentDistance)
                let kmh = (distanceMeters * 3.6) / Double(self.ElapsedTimeSeconds)
                avgSpeed = UInt16(min(max(kmh * 100.0, 0), Double(UInt16.max)))
            }

            treadmillData = [flags0, flagsMSO, (UInt8)(self.NormalizeSpeed & 0xFF), (UInt8)((self.NormalizeSpeed >> 8) & 0xFF),
                            (UInt8)(avgSpeed & 0xFF), (UInt8)((avgSpeed >> 8) & 0xFF),
                            (UInt8)(self.CurrentDistance & 0xFF), (UInt8)((self.CurrentDistance >> 8) & 0xFF), (UInt8)((self.CurrentDistance >> 16) & 0xFF),
                            (UInt8)(self.CurrentInclination & 0xFF), (UInt8)((self.CurrentInclination >> 8) & 0xFF),
                            (UInt8)(self.CurrentInclination & 0xFF), (UInt8)((self.CurrentInclination >> 8) & 0xFF),
                            self.heartRate,
                            (UInt8)(self.ElapsedTimeSeconds & 0xFF), (UInt8)((self.ElapsedTimeSeconds >> 8) & 0xFF)]
        }

      let treadmillDataData = Data(bytes: &treadmillData, count: treadmillData.count)
      return treadmillDataData
    }

    func calculateRSCMeasurement() -> Data {
    // Set flags to indicate distance is present (bit 1)
    let flags0: UInt8 = 0x02
    
    // Calculate speed (existing logic)
    let speed: UInt16 = UInt16(((Double(self.NormalizeSpeed) / 100.0) / 3.6) * 256.0)
    
    // Distance in meters (assuming you have a totalDistance property)
    // Using UInt32 as per BLE specification for distance
    let distance: UInt32 = UInt32(self.CurrentDistance) * 10
    
    // Create measurement array with distance
    var rscMeasurement: [UInt8] = [
        flags0,                              // Flags
        UInt8(speed & 0xFF),                // Speed LSB
        UInt8((speed >> 8) & 0xFF),         // Speed MSB
        UInt8(self.CurrentCadence & 0xFF),  // Cadence
        UInt8(distance & 0xFF),             // Distance LSB
        UInt8((distance >> 8) & 0xFF),      // Distance byte 2
        UInt8((distance >> 16) & 0xFF),     // Distance byte 3
        UInt8((distance >> 24) & 0xFF)      // Distance MSB
    ]
    
    let rscMeasurementData = Data(bytes: &rscMeasurement, count: 8)
    return rscMeasurementData
}
    
  @objc func updateSubscribers() {
    let heartRateData = self.calculateHeartRate()
    let indoorBikeData = self.calculateIndoorBike()
    let treadmillData = self.calculateTreadmillData()
    let rscMeasurementData = self.calculateRSCMeasurement()
    
      if(self.serviceToggle == 0 && !garmin_bluetooth_compatibility && !disable_hr)
    {
        let ok = self.peripheralManager.updateValue(heartRateData, for: self.heartRateCharacteristic, onSubscribedCentrals: nil)
        if(ok) {
            self.serviceToggle = 1;
        }
    }
    else if((self.serviceToggle == 1 || (self.serviceToggle == 0 && disable_hr)) && !garmin_bluetooth_compatibility)
    {
        let ok = self.peripheralManager.updateValue(treadmillData, for: self.treadmilldataCharacteristic, onSubscribedCentrals: nil)
        if(ok) {
            self.serviceToggle = 2;
        }
    }
      else if(self.serviceToggle == 2 || garmin_bluetooth_compatibility)
    {
        let ok = self.peripheralManager.updateValue(rscMeasurementData, for: self.rscMeasurementCharacteristic, onSubscribedCentrals: nil)
        if(ok) {
            self.serviceToggle = 3;
        }
    }
    else
    {
        let ok = self.peripheralManager.updateValue(indoorBikeData, for: self.indoorbikeCharacteristic, onSubscribedCentrals: nil)
        if(ok) {
            self.serviceToggle = 0;
        }
    }
  }
  
} /// class-end

