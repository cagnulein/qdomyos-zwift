#import <CoreBluetooth/CoreBluetooth.h>
#import "ios_zwiftclickremote.h"
#include "clickconnectionstate.h"

@implementation ios_zwiftclickremote {
    ClickConnectionState _connectionState;
}

- (instancetype)initWithNameAndUUID:(NSString *)deviceName uuid:(NSString *)uuid qtDevice:(void*)qtDevice {
    self = [super init];
    if (self) {
        _targetDeviceName = [deviceName copy];
        _targetDeviceUUID = [uuid copy];
        qDebug() << _targetDeviceName << "UUID:" << _targetDeviceUUID;
        _qtDevice = (zwiftclickremote*)qtDevice;
        _centralManager = [[CBCentralManager alloc] initWithDelegate:self queue:nil];
        _discoveredServices = [[NSMutableArray alloc] init];
        _discoveredCharacteristics = [[NSMutableDictionary alloc] init];
    }
    return self;
}

- (instancetype)init:(NSString *)deviceName qtDevice:(void*)qtDevice {
    self = [super init];
    if (self) {
        _targetDeviceName = [deviceName copy];
        qDebug() << _targetDeviceName;
        _qtDevice = (zwiftclickremote*)qtDevice;
        _centralManager = [[CBCentralManager alloc] initWithDelegate:self queue:nil];
        _discoveredServices = [[NSMutableArray alloc] init];
        _discoveredCharacteristics = [[NSMutableDictionary alloc] init];
    }
    return self;
}

- (void)centralManagerDidUpdateState:(CBCentralManager *)central {
    if (central.state != CBManagerStatePoweredOn) {
        if (_connectionState.didDisconnect()) {
            self.connectedPeripheral.delegate = nil;
            [self clearGattSession];
            if (_qtDevice) _qtDevice->controllerStateChanged(QLowEnergyController::UnconnectedState);
        }
        return;
    }
    if (central.state == CBManagerStatePoweredOn) {
        qDebug() << "centralManagerDidUpdateState" << central.state << _targetDeviceUUID;
        [self.centralManager scanForPeripheralsWithServices:nil options:nil];
    }
}

- (void)centralManager:(CBCentralManager *)central didDiscoverPeripheral:(CBPeripheral *)peripheral advertisementData:(NSDictionary<NSString *,id> *)advertisementData RSSI:(NSNumber *)RSSI {
    if (peripheral) {
        // If we have a UUID, try to match against it
        if (_targetDeviceUUID && peripheral.identifier) {
            NSString *peripheralUUID = peripheral.identifier.UUIDString;
            if ([peripheralUUID isEqualToString:_targetDeviceUUID] && _connectionState.beginConnect()) {
                self.connectedPeripheral = peripheral;
                [self.centralManager stopScan];
                [self.centralManager connectPeripheral:peripheral options:nil];
                qDebug() << "Connected to device by UUID" << _targetDeviceUUID;
                return;
            }
        }
    }
}

- (void)centralManager:(CBCentralManager *)central didConnectPeripheral:(CBPeripheral *)peripheral {
    if (![peripheral.identifier.UUIDString isEqualToString:_targetDeviceUUID] ||
        peripheral != self.connectedPeripheral || !_connectionState.didConnect()) return;
    [self clearGattSession];
    peripheral.delegate = self;
    [peripheral discoverServices:nil];
}

- (void)centralManager:(CBCentralManager *)central didDisconnectPeripheral:(CBPeripheral *)peripheral error:(NSError *)error {
    qDebug() << "Peripheral disconnected:" << peripheral << error;
    if (peripheral != self.connectedPeripheral ||
        ![peripheral.identifier.UUIDString isEqualToString:_targetDeviceUUID] ||
        !_connectionState.didDisconnect()) return;
    peripheral.delegate = nil;
    [self clearGattSession];
    if (_qtDevice) _qtDevice->controllerStateChanged(QLowEnergyController::UnconnectedState);
    if (central.state == CBManagerStatePoweredOn && _connectionState.beginConnect())
        [central connectPeripheral:peripheral options:nil];
}


- (void)clearGattSession {
    self.gattWrite1Characteristic = nil;
    [self.discoveredServices removeAllObjects];
    [self.discoveredCharacteristics removeAllObjects];
}

- (BOOL)acceptsPeripheral:(CBPeripheral *)peripheral {
    return _qtDevice && _connectionState.acceptsCallbacks() &&
        peripheral == self.connectedPeripheral &&
        [peripheral.identifier.UUIDString isEqualToString:_targetDeviceUUID];
}

- (void)centralManager:(CBCentralManager *)central didFailToConnectPeripheral:(CBPeripheral *)peripheral error:(NSError *)error {
    if (peripheral != self.connectedPeripheral || !_connectionState.didDisconnect()) return;
    [self clearGattSession];
    qDebug() << "Click connection failed:" << error;
    if (central.state == CBManagerStatePoweredOn)
        [central scanForPeripheralsWithServices:nil options:nil];
}

- (void)peripheral:(CBPeripheral *)peripheral didDiscoverServices:(NSError *)error {
    if (error || ![self acceptsPeripheral:peripheral]) return;
    [_discoveredServices removeAllObjects];
    for (CBService *service in peripheral.services) {
        [_discoveredServices addObject:service];
        [peripheral discoverCharacteristics:nil forService:service];
    }
    
    // Chiamiamo serviceScanDone() per continuare con la logica C++
    _qtDevice->serviceScanDone();
}

- (void)peripheral:(CBPeripheral *)peripheral didUpdateValueForCharacteristic:(CBCharacteristic *)characteristic error:(NSError *)error {
    if (error || ![self acceptsPeripheral:peripheral]) return;
    if (![self.discoveredServices containsObject:characteristic.service]) return;
    if (characteristic.value) {
        qDebug() << "didUpdateValueForCharacteristic" << characteristic;
        // Extract the data from characteristic.value and process it as needed
        NSData *receivedData = characteristic.value;
        NSLog(@"UUID: %@ Received data: %@", characteristic.UUID, receivedData);
        
        // Converti l'UUID CoreBluetooth in QBluetoothUuid
        QString uuidString = QString::fromNSString([characteristic.UUID UUIDString]);
        QBluetoothUuid uuid(uuidString);
        
        // Converti i dati da NSData a QByteArray
        QByteArray b;
        const uint8_t* d = (const uint8_t*)[receivedData bytes];
        for(int i=0; i<receivedData.length; i++) {
            b.append(d[i]);
        }
        
        // Passa UUID e dati al wrapper
        self.qtDevice->handleCharacteristicValueChanged(uuid, b);
    }
}

- (void)peripheral:(CBPeripheral *)peripheral didDiscoverCharacteristicsForService:(CBService *)service error:(NSError *)error {
    if (error || ![self acceptsPeripheral:peripheral]) return;
    if (![self.discoveredServices containsObject:service]) return;
    CBUUID *syncRxUUID = [CBUUID UUIDWithString:@"00000003-19CA-4651-86E5-FA29DCDD09D1"];
    
    int notifyCharacteristicsFound = 0;
    int totalCharacteristics = 0;
    
    for (CBCharacteristic *characteristic in service.characteristics) {
        totalCharacteristics++;
        [_discoveredCharacteristics setObject:characteristic forKey:characteristic.UUID];
        
        if ([characteristic.UUID isEqual:syncRxUUID]) {
            self.gattWrite1Characteristic = characteristic;
            qDebug() << "Found Zwift Play write characteristic";
        }
        
        // Set notifications for characteristics that support it
        if (characteristic.properties & CBCharacteristicPropertyNotify) {
            [peripheral setNotifyValue:YES forCharacteristic:characteristic];
            notifyCharacteristicsFound++;
            qDebug() << "Subscribing to notification for characteristic:" << characteristic.UUID;
        } else if (characteristic.properties & CBCharacteristicPropertyIndicate) {
            [peripheral setNotifyValue:YES forCharacteristic:characteristic];
            notifyCharacteristicsFound++;
            qDebug() << "Subscribing to indication for characteristic:" << characteristic.UUID;
        }
    }
    
    qDebug() << "Found" << notifyCharacteristicsFound << "notification/indication characteristics out of" << totalCharacteristics;
    
    // Notifica alla classe C++ che le caratteristiche sono state scoperte
    self.qtDevice->stateChanged(QLowEnergyService::ServiceDiscovered);
}

- (void)peripheral:(CBPeripheral *)peripheral didUpdateNotificationStateForCharacteristic:(CBCharacteristic *)characteristic error:(NSError *)error {
    if (error || ![self acceptsPeripheral:peripheral]) return;
    if (![self.discoveredServices containsObject:characteristic.service]) return;
    
    if (error) {
        qDebug() << "Error changing notification state:" << error;
    } else {
        qDebug() << "Notification state changed for controller:" << _targetDeviceUUID << characteristic.UUID;
        
        // Dopo aver sottoscritto a tutte le caratteristiche, notifica alla classe C++
        self.qtDevice->descriptorWritten(QLowEnergyDescriptor(), QByteArray());
    }
}

- (void)writeCharacteristic:(uint8_t *)data length:(NSUInteger)length {
    if (![self acceptsPeripheral:self.connectedPeripheral] ||
        self.connectedPeripheral.state != CBPeripheralStateConnected) {
        qDebug() << "Cannot send. Peripheral is not connected.";
        return;
    }
        
    NSData *dataToSend = [NSData dataWithBytes:data length:length];
    
    qDebug() << "writeCharacteristic" << dataToSend;
    
    if (self.gattWrite1Characteristic) {
        [self.connectedPeripheral writeValue:dataToSend forCharacteristic:self.gattWrite1Characteristic type:CBCharacteristicWriteWithoutResponse];
    } else {
        qDebug() << "Cannot write - gattWrite1Characteristic is not set";
    }
}

// Recovery for a controller which did not complete its reboot automatically.
// didDisconnectPeripheral handles reconnect and fresh service discovery.
- (void)forceReconnect {
    CBPeripheral *peripheral = self.connectedPeripheral;
    if (!peripheral || self.centralManager.state != CBManagerStatePoweredOn)
        return;

    qDebug() << "Right Click V2 forcing BLE reconnect";
    if (peripheral.state == CBPeripheralStateConnected) {
        [self.centralManager cancelPeripheralConnection:peripheral];
    } else if (peripheral.state == CBPeripheralStateDisconnected && _connectionState.beginConnect()) {
        [self.centralManager connectPeripheral:peripheral options:nil];
    }
}

@end

