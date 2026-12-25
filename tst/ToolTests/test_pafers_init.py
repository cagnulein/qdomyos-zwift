"""Compile production methods with a recording BLE transport, then replay the
complete sanitized stationary capture and the three session Start requests.
No Qt/adapter is required. This does not replace native/hardware validation.
"""
from pathlib import Path
import json
import subprocess
import tempfile
import sys
import xml.etree.ElementTree as ET

root = Path(__file__).resolve().parents[2]
source_path = Path(sys.argv[1]) if len(sys.argv) > 1 else root / 'src/devices/paferstreadmill/paferstreadmill.cpp'
source = source_path.read_text()
fixture = json.loads((Path(__file__).with_name('pafers_zx20_connection.json')).read_text())

def method(signature):
    return extract(source, signature)

def extract(src, signature):
    start = src.index(signature)
    opening = src.index('{', start)
    depth = 1
    end = opening + 1
    while depth:
        if src[end] == '{':
            depth += 1
        elif src[end] == '}':
            depth -= 1
        end += 1
    return src[start:end]

signatures = [
    'void paferstreadmill::subscribeToNotifications(',
    'bool paferstreadmill::zx20TelemetryFresh(',
    'void paferstreadmill::armZx20ManualStart(',
    'void paferstreadmill::btinit(', 'void paferstreadmill::update()',
    'void paferstreadmill::updateDisplay(', 'void paferstreadmill::forceSpeed(',
    'void paferstreadmill::forceIncline(', 'double paferstreadmill::GetSpeedFromPacket(',
    'double paferstreadmill::GetInclinationFromPacket(',
    'void paferstreadmill::characteristicChanged(', 'void paferstreadmill::descriptorWritten(',
    'void paferstreadmill::controllerStateChanged(',
]
program = Path(__file__).with_name('pafers_transport_stub.h').read_text()
program += '\n' + '\n'.join(method(s) for s in signatures)
base_source = (root / 'src/devices/bluetoothdevice.cpp').read_text()
start_method = base_source.split('void bluetoothdevice::start()', 1)[1].split('}', 1)[0]
program += '\nvoid bluetoothdevice::start()' + start_method + '}\n'
home_source = (root / 'src/homeform.cpp').read_text()
assert 'SIGNAL(start_clicked()), this, SLOT(StartFromButton())' in home_source
program += '\n' + extract(home_source, 'void homeform::StartFromButton()')
program += '\n' + extract(home_source, 'void homeform::Start()')

program += '\nint main() {\n paferstreadmill d; d.bhZx20DualKit=true;\n'
# Start with the same CCCD callback production uses, not just a direct btinit call.
program += ''' d.subscribeToNotifications();
 assert(d.service.writes==std::vector<QByteArray>{QByteArray::fromHex("0000")});
 d.descriptorWritten({},QByteArray::fromHex("0000")); d.update(); assert(!d.initDone);
 assert((d.service.writes==std::vector<QByteArray>{QByteArray::fromHex("0000"),QByteArray::fromHex("0100")}));
 d.descriptorWritten({},QByteArray::fromHex("0100")); d.update(); assert(d.initDone);
'''
program += ' std::vector<std::vector<uint8_t>> expected = {\n'
program += ',\n'.join('{' + ','.join(str(b) for b in bytes.fromhex(w)) + '}' for w in fixture['writes'])
program += '\n}; assert(d.writes==expected);\n'
# Replay every received ATT notification, including query replies/C0 responses,
# in order; run timeouts/ticks through the entire captured connection window.
for frame in fixture['notifications']:
    data = bytes.fromhex(frame['payload'])
    program += 'd.characteristicChanged({}, QByteArray{' + ','.join('char(%d)' % b for b in data) + '}); d.update();\n'
program += r'''
 assert(d.writes==expected);
 auto initWrites=expected;
 for(int tick=0;tick<370;++tick) {
  // Reproduce the three requests traced from Start_inner -> device.start().
  if(tick==18 || tick==158 || tick==192) d.start();
  d.update(); assert(d.writes==expected);
 }
 // Exercise all pending controls together and separately; never defer them
 // into a later tick or replay them after reconnection.
 for(int kind=0;kind<6;++kind) {
  if(kind==0 || kind==5) d.requestSpeed=9.5;
  if(kind==1 || kind==5) d.requestInclination=4;
  if(kind==2 || kind==5) d.start();
  if(kind==3 || kind==5) d.requestStop=1;
  if(kind==4 || kind==5) d.requestPause=1;
  d.update(); d.update();
  if(kind==3 || kind==5) expected.push_back({0x55,0x0a,1,2});
  assert(d.writes==expected);
  assert(d.requestStart==-1 && d.requestStop==-1 && d.requestPause==-1);
  assert(d.requestSpeed==-1 && d.requestInclination==-100);
 }
 // Adversarial physical-button notifications cannot enqueue a command echo.
 for(char state : {char(0),char(1)}) {
  d.characteristicChanged({}, QByteArray{char(0x55),9,1,state});
  assert(d.requestStart==-1 && d.requestStop==-1);
  d.update(); assert(d.writes==expected);
 }
 // Manual start produces the captured preparation and a single start.
 // Every cancellation point suppresses the final start and stale replays.
 // Once running, send the legacy PAFERS speed and incline commands in
 // separate updates. An incline request must never write a speed packet.
 {
  paferstreadmill z; z.bhZx20DualKit=true; z.initDone=true;
  z.firstCharacteristicChanged=false; z.zx20Polling=true; z.Speed=1.0;
  z.requestSpeed=2; z.requestInclination=3; z.update();
  assert((z.writes==std::vector<std::vector<uint8_t>>{{0x55,0x0f,2,2,0}}));
  z.update();
  assert((z.writes==std::vector<std::vector<uint8_t>>{{0x55,0x0f,2,2,0},{0x55,0x11,1,3}}));
  // Fractional targets cannot be encoded by the legacy commands and are
  // rejected rather than silently rounded; out-of-range values are rejected.
  for(double speed : {1.2,0.0,23.0}) {
   z.sec1Update=0;
   auto count=z.writes.size(); z.requestSpeed=speed; z.update();
   assert(z.writes.size()==count);
  }
  for(double incline : {1.5,-1.0,16.0}) {
   z.sec1Update=0;
   auto count=z.writes.size(); z.requestInclination=incline; z.update();
   assert(z.writes.size()==count);
  }
  // Without a running confirmed telemetry stream, discard queued requests.
  z.sec1Update=0; z.Speed=0; z.requestSpeed=2; z.requestInclination=1; z.update();
  assert(z.requestSpeed==-1 && z.requestInclination==-100 && z.writes.size()==2);
  z.sec1Update=0; z.Speed=1; QDateTime::ageMs=3001; z.requestSpeed=2; z.update();
  assert(z.requestSpeed==-1 && z.writes.size()==2); QDateTime::ageMs=500;
  // Even a continuous stream of control requests cannot starve polling.
  z.sec1Update=0; auto before=z.writes.size();
  for(int tick=0;tick<6;++tick) {z.requestSpeed=2; z.update();}
  int polls=0;
  for(size_t i=before;i<z.writes.size();++i)
   if(z.writes[i].size()>1 && z.writes[i][1]==0x0d) ++polls;
  assert(polls>=1);
 }
 for(int cancel=-1;cancel<8;++cancel) {
  paferstreadmill z; z.bhZx20DualKit=true; z.initDone=true;
  z.firstCharacteristicChanged=false;
  z.armZx20ManualStart(); z.start(); z.update();
  int steps=cancel<0 ? 8 : cancel;
  for(int step=0;step<steps;++step) z.update();
  if(cancel>=0) {
   z.requestStop=1; z.update();
   auto afterStop=z.writes.size();
   for(int tick=0;tick<12;++tick) z.update();
   assert(z.writes.size()==afterStop);
   for(const auto &packet:z.writes)
    assert((packet!=std::vector<uint8_t>{0x55,0x0a,1,1}));
  } else {
   std::vector<std::vector<uint8_t>> startWrites={
    {0x55,0x29,4,0,0,0,0},{0x55,0x0a,1,2},
    {0x55,1,6,0x20,0,0xb0,0,0xb0,0},{0x55,0x15,1,0},
    {0x55,0x0f,2,1,0},{0x55,0x11,1,0},{0x55,8,1,1},{0x55,0x0a,1,1}};
   assert(z.writes==startWrites);
   z.update(); z.update(); assert(z.writes.size()>startWrites.size()); // poll after start
  }
 }
 // No arm without fresh zero telemetry, after disconnect or while moving.
 for(int state=0;state<3;++state) {
  paferstreadmill z; z.bhZx20DualKit=true; z.initDone=true;
  z.firstCharacteristicChanged=(state==0);
  if(state==1) z.Speed=1.0;
  if(state==2) z.control.current=QLowEnergyController::UnconnectedState;
  z.armZx20ManualStart(); z.start(); z.update();
  z.control.current=QLowEnergyController::DiscoveredState;
  for(int tick=0;tick<12;++tick) z.update();
  assert(z.writes.empty());
 }
 // Exercise the real home button handler vs the Start slot also used by
 // workout autostart. Both set requestStart, but only the button arms it.
 {
  paferstreadmill z; z.bhZx20DualKit=true; z.initDone=true;
  z.firstCharacteristicChanged=false;
  FakeManager manager{&z}; homeform home; home.bluetoothManager=&manager;
  home.Start(); z.update();
  for(int tick=0;tick<10;++tick) z.update();
  assert(z.writes.empty());
  home.paused=true; home.StartFromButton(); z.update();
  for(int tick=0;tick<8;++tick) z.update();
  assert(z.writes.size()==8);
  assert((z.writes.back()==std::vector<uint8_t>{0x55,0x0a,1,1}));
 }
 // Disconnect at every phase or unexpected movement during preparation must
 // never replay a pending Start, including after the connection returns.
 for(int phase=0;phase<8;++phase) {
  for(bool moving : {false,true}) {
   paferstreadmill z; z.bhZx20DualKit=true; z.initDone=true;
   z.firstCharacteristicChanged=false;
   z.armZx20ManualStart(); z.start(); z.update();
   for(int step=0;step<phase;++step) z.update();
   if(moving) z.Speed=1.0;
   else z.control.current=QLowEnergyController::UnconnectedState;
   z.update();
   z.control.current=QLowEnergyController::DiscoveredState;
   for(int tick=0;tick<12;++tick) z.update();
   for(const auto &packet:z.writes)
    assert((packet!=std::vector<uint8_t>{0x55,0x0a,1,1}));
  }
 }
 for(int phase=0;phase<8;++phase) {
  paferstreadmill z; z.bhZx20DualKit=true; z.initDone=true;
  z.firstCharacteristicChanged=false;
  QDateTime::ageMs=500; z.armZx20ManualStart(); z.start(); z.update();
  for(int step=0;step<phase;++step) z.update();
  QDateTime::ageMs=3001; z.update();
  QDateTime::ageMs=500;
  for(int tick=0;tick<12;++tick) z.update();
  for(const auto &packet:z.writes)
   assert((packet!=std::vector<uint8_t>{0x55,0x0a,1,1}));
 }
 // Duplicate descriptor completion must not repeat initialization.
 d.descriptorWritten({}, QByteArray::fromHex("0100")); d.update(); assert(d.writes==expected);
 // Reconnection replays exactly the captured initialization, once.
 d.control.current=QLowEnergyController::UnconnectedState; d.update();
 d.initDone=false; d.control.current=QLowEnergyController::DiscoveredState;
 d.subscribeToNotifications(); d.descriptorWritten({},QByteArray::fromHex("0000"));
 d.descriptorWritten({}, QByteArray::fromHex("0100")); d.update();
 auto initialWrites=initWrites;
 expected.insert(expected.end(), initialWrites.begin(), initialWrites.end());
 assert(d.writes==expected); d.update(); assert(d.writes==expected);
 // Disconnect during each initialization write: the old stack frame must
 // never send another command or mark the replacement session initialized.
 for(int interrupted=1; interrupted<=12; ++interrupted) {
  paferstreadmill z; z.bhZx20DualKit=true;
  z.onWrite=[&]() { if(int(z.writes.size())==interrupted) {
   z.control.current=QLowEnergyController::UnconnectedState;
   z.controllerStateChanged(QLowEnergyController::UnconnectedState);
   z.control.current=QLowEnergyController::DiscoveredState;
  }};
  z.btinit(false);
  assert(int(z.writes.size())==interrupted && !z.initDone);
 }
 // Ignore callbacks from an old service and from an unrelated descriptor.
 {
  paferstreadmill z; z.bhZx20DualKit=true;
  QLowEnergyService old; z.signalSender=&old;
  z.descriptorWritten({},QByteArray::fromHex("0000"));
  z.characteristicChanged({},QByteArray{char(0x55),char(0x1d),10,0,0,0,0,0,0,2,0,0,0});
  assert(z.service.writes.empty() && z.firstCharacteristicChanged);
  z.signalSender=nullptr;
  // iOS may deliver a distinct characteristic wrapper for the same UUID.
  // Its object identity must not discard live telemetry from the current service.
  QLowEnergyCharacteristic live; live.identity=2;
  z.characteristicChanged(live,QByteArray{char(0x55),char(0x1d),10,0,0,0,0,0,0,2,0,0,0});
  assert(!z.firstCharacteristicChanged && z.Speed.value()==2.0);
  QLowEnergyCharacteristic other; other.uuidValue=4;
  z.characteristicChanged(other,QByteArray{char(0x55),char(0x1d),10,0,0,0,0,0,0,3,0,0,0});
  assert(z.Speed.value()==2.0);
  QLowEnergyDescriptor unrelated; unrelated.identity=2;
  z.descriptorWritten(unrelated,QByteArray::fromHex("0000"));
  assert(z.service.writes.empty());
  z.initDone=false; z.control.current=QLowEnergyController::DiscoveredState;
  z.requestSpeed=2; z.update();
  assert(z.requestSpeed==-1 && z.warnings==1 && z.writes.empty());
 }
 // Preserve genuine 1.00 km/h on this model, and legacy behavior elsewhere.
 QByteArray telemetry{char(0x55),char(0x1d),10,0,0,0,0,0,0,1,0,0,0};
 assert(d.GetSpeedFromPacket(telemetry)==1.0);
 d.characteristicChanged({},telemetry); assert(d.Speed.value()==1.0);
 // Moving-belt notifications captured during the ZX20 FitConsole test.
 // Speed values 1.0, 1.1 and 1.2 and incline level 1 must survive parsing;
 // no telemetry or button notification may dispatch an unsolicited Start.
 for (auto sample : {std::pair<int,int>{0,0}, {10,0}, {20,0}, {20,1}}) {
  QByteArray frame{char(0x55),char(0x1d),10,0,0,0,0,0,0,1,
                   char(sample.first),char(sample.second),0};
  d.characteristicChanged({},frame); d.update();
  assert(std::abs(d.Speed.value() - (1.0 + sample.first / 100.0)) < 0.000001);
  assert(d.Inclination.value() == sample.second);
  assert(d.writes == expected && d.requestStart == -1);
 }
 QByteArray capability{char(0x55),char(0xb6),10,0,0,0,0,0,0,0,0,0,0};
 d.characteristicChanged({},capability); assert(std::abs(d.Speed.value()-1.2)<0.000001);
 d.update(); assert(d.writes==expected);
 for(bool legacyIbox : {false,true}) {
  ibox=legacyIbox;
  paferstreadmill legacy; legacy.btinit(false);
  assert(legacy.initDone && legacy.GetSpeedFromPacket(telemetry)==0);
  auto initial=legacy.writes.size(); legacy.requestStart=1; legacy.update();
  assert(legacy.writes.size()==initial+1);
  assert((legacy.writes.back()==std::vector<uint8_t>{0x55,0x0a,1,1}));
 }
}
'''
# Parse the customer's three-row XML and feed its interval targets to the
# production ZX20 update method. Scheduler integration still needs Qt tests.
xml = '<rows device="treadmill"><row duration="00:00:30" speed="1" forcespeed="1"/><row duration="00:00:30" speed="2" forcespeed="1"/><row duration="00:00:30" speed="1" forcespeed="1"/></rows>'
rows = list(ET.fromstring(xml))
assert [(int(r.attrib['speed']), r.attrib['duration'], r.attrib['forcespeed']) for r in rows] == [
    (1, '00:00:30', '1'), (2, '00:00:30', '1'), (1, '00:00:30', '1')]
sequence = '''
 { paferstreadmill z; z.bhZx20DualKit=true; z.initDone=true;
   z.firstCharacteristicChanged=false; z.zx20Polling=true; z.Speed=1;
'''
for row in rows:
    target = int(row.attrib['speed'])
    sequence += 'z.sec1Update=0; z.requestSpeed=%d; z.update(); z.Speed=%d;\n' % (target, target)
sequence += '''
   assert((z.writes==std::vector<std::vector<uint8_t>>{{0x55,0x0f,2,2,0},{0x55,0x0f,2,1,0}}));
   z.sec1Update=0; z.requestSpeed=1.3; z.update(); assert(z.warnings==1 && z.writes.size()==2);
   QDateTime::ageMs=3001; z.requestSpeed=2; z.update();
   assert(z.warnings==2 && z.requestSpeed==-1); QDateTime::ageMs=500;
   z.update();
   for(size_t i=2;i<z.writes.size();++i) assert(z.writes[i][1]!=0x0f);
 }
'''
position = program.rfind('\n}')
program = program[:position] + sequence + program[position:]
# Check the complete legacy init sequences independently, both resume states.
legacy_generic = '55bb01ff 550c01ff 551f01ff 550a0102 55010639013219a532 55150100 550f020100 55110100 55080101'.split()
legacy_ibox = '55bb01ff 550c01ff 551f01ff 550d0affffffffffffffffffff 550a0102 55010639013219a532 55150100 550f02000a 55110100 55080101'.split()
checks = ''
for model, writes in [(False,legacy_generic),(True,legacy_ibox)]:
    expected = '{' + ','.join('{' + ','.join(str(b) for b in bytes.fromhex(w)) + '}' for w in writes) + '}'
    checks += '{ ibox=' + str(model).lower() + '; for(bool resume:{false,true}) { paferstreadmill l; l.btinit(resume); assert((l.writes==std::vector<std::vector<uint8_t>>' + expected + ')); } }\n'
program = program.rsplit('}',1)[0] + checks + '}\n'
with tempfile.TemporaryDirectory() as directory:
    cpp = Path(directory) / 'test.cpp'
    executable = Path(directory) / 'test'
    cpp.write_text(program)
    subprocess.run(['c++','-std=c++11','-Wall','-Wextra',str(cpp),'-o',str(executable)],check=True)
    subprocess.run([str(executable)],check=True)
print('PASS: full capture, 185s idle, 3 Start requests, controls, notifications, reconnect, speed and legacy profiles')

