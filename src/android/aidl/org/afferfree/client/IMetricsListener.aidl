// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Anthony Doud
// Adapted from AfferFree ee5582242c33463835965548d3de5088675b8a60; see assets/licenses/AfferFree.txt.
package org.afferfree.client;

import android.os.Bundle;

oneway interface IMetricsListener {
    void onMetrics(in Bundle sample);
    void onDisconnected();
}
