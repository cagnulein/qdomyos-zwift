"""Run the production btinit body with a recording transport (no BLE device).

Expected generic writes transcribed from the stationary FitConsole PacketLogger
capture, BH ZX20 Dual / DualKit Smart, 2026-12-21. No private capture is committed.
Run: python3 tst/ToolTests/test_pafers_init.py
"""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'src/devices/paferstreadmill/paferstreadmill.cpp').read_text()
body = source.split('void paferstreadmill::btinit(bool startTape) {', 1)[1]
body = body.split('\nvoid paferstreadmill::stateChanged', 1)[0]
body = body.rsplit('}', 1)[0]
stub = r'''
#include <cstdint>
#include <cstdio>
#define Q_UNUSED(x) (void)x;
#define QStringLiteral(x) x
bool ibox;
struct QZSettings { static constexpr int pafers_treadmill_bh_iboxster_plus=0;
static constexpr bool default_pafers_treadmill_bh_iboxster_plus=false; };
struct Setting { bool toBool() { return ibox; } };
struct QSettings { Setting value(int, bool) { return {}; } };
struct paferstreadmill {
 bool initDone=false;
 void writeCharacteristic(uint8_t *p, uint8_t n, const char*, bool, bool) {
  for(int i=0;i<n;++i) std::printf("%02x", p[i]); std::puts("");
 }
 void btinit(bool);
};
'''
program = stub + '\nvoid paferstreadmill::btinit(bool startTape) {\n' + body + r'''
}
int main(int argc, char**) {
 ibox = argc > 1;
 for (bool resume : {false, true}) {
  paferstreadmill device; device.btinit(resume);
  if (!device.initDone) return 1;
 }
}
'''
program = '#include <initializer_list>\n' + program
fitconsole = '55bb01ff 550c01ff 552501ff 551f01ff 55b501ff 55b601ff 55b701ff 55b801ff 552801ff 550b01ff 55080100 550a0102'.split()
legacy = '55bb01ff 550c01ff 551f01ff 550d0affffffffffffffffffff 550a0102 55010639013219a532 55150100 550f02000a 55110100 55080101'.split()
with tempfile.TemporaryDirectory() as directory:
    cpp = Path(directory) / 'test.cpp'
    executable = Path(directory) / 'test'
    cpp.write_text(program)
    subprocess.run(['c++', '-std=c++11', str(cpp), '-o', str(executable)], check=True)
    for args, expected in [([], fitconsole), (['ibox'], legacy)]:
        actual = subprocess.check_output([str(executable)] + args, text=True).splitlines()
        assert actual == expected * 2, (actual, expected)
print('PASS: generic initialization matches capture; legacy IBoxster unchanged; both resume states')
