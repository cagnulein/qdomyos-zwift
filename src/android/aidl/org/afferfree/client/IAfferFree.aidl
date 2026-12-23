// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Anthony Doud
// Adapted from AfferFree ee5582242c33463835965548d3de5088675b8a60; see assets/licenses/AfferFree.txt.
package org.afferfree.client;

import android.os.Bundle;
import org.afferfree.client.IMetricsListener;

/** Stable API for a single active machine. Append new methods to preserve transaction numbers. */
interface IAfferFree {
    /** Null when offline or when the latest sample has expired. */
    @nullable Bundle getLatest();
    void subscribe(IMetricsListener listener);
    void unsubscribe(IMetricsListener listener);

    // Bike+. Values use the controller's native units.
    void setResistance(int percent);
    void setTargetPower(int watts);
    void stopTargetPower();
    // Reserved for compatibility. Direct position writes are unsupported.
    void setMotorPosition(int position);
    void homeMotor();
    void calibrateBike();

    // Tread. A target is an absolute value, never a delta.
    void setSpeed(int tenthsMph);
    void setIncline(int tenthsPercent);
    void stopBelt();

    /** Null while readings are fresh. Otherwise, a displayable connection status. */
    @nullable String getConnectionError();
}
