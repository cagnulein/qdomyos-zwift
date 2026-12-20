// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Anthony Doud
// Adapted from AfferFree ae94dcb12ac226c01178f28569da8553cbda834a; see assets/licenses/AfferFree.txt.
package org.afferfree.client;

import android.os.Bundle;

oneway interface IMetricsListener {
    void onMetrics(in Bundle sample);
    void onDisconnected();
}
