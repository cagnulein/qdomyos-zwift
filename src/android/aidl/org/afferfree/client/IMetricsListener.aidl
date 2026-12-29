package org.afferfree.client;

import android.os.Bundle;

oneway interface IMetricsListener {
    void onMetrics(in Bundle sample);
    void onDisconnected();
}
