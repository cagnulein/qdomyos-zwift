// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Anthony Doud
// Adapted from AfferFree 66b0abb7d085b314b5cc0fd7ebd0e280eb37c746; see assets/licenses/AfferFree.txt.
package org.afferfree.client;

import android.os.Bundle;

oneway interface IMetricsListener {
    void onMetrics(in Bundle sample);
    void onDisconnected();
}
