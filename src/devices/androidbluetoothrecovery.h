#ifndef ANDROIDBLUETOOTHRECOVERY_H
#define ANDROIDBLUETOOTHRECOVERY_H

#include <QtGlobal>

// Java records a generation on each real ON -> OFF cycle, including Bluetooth-service crashes.
// Consume that generation once the adapter is fully ON, never while starting or stopping.
class AndroidBluetoothRecovery {
  public:
    bool observe(int state, quint32 generation) {
        if (state != 12 || generation == handledGeneration) // BluetoothAdapter.STATE_ON
            return false;
        handledGeneration = generation;
        return true;
    }

  private:
    quint32 handledGeneration = 0;
};

#endif
