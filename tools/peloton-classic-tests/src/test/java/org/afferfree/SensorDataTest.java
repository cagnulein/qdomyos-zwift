// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Anthony Doud
// Adapted from AfferFree ae94dcb12ac226c01178f28569da8553cbda834a.
package org.afferfree;

import android.content.ComponentName;
import android.content.Context;
import android.content.ContextWrapper;
import android.content.Intent;
import android.content.ServiceConnection;
import android.os.Binder;
import android.os.Handler;
import android.os.Looper;
import android.os.Message;
import android.os.Messenger;
import android.os.RemoteException;
import android.os.SystemClock;

import org.afferfree.client.AfferFree;
import org.afferfree.protocol.V1Status;
import org.junit.Test;

import java.io.IOException;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.List;

import static org.junit.Assert.*;

@org.junit.runner.RunWith(org.robolectric.RobolectricTestRunner.class)
@org.robolectric.annotation.Config(manifest = org.robolectric.annotation.Config.NONE, sdk = 28)
@org.robolectric.annotation.LooperMode(org.robolectric.annotation.LooperMode.Mode.LEGACY)
public class SensorDataTest {
    private static final String CADENCE = "F5,41,36,F6";
    private static final String POWER = "F5,44,39,F6";
    private static final String ADC = "F5,4A,3F,F6";
    private static final String LEVEL = "F5,49,3E,F6";

    enum Mode {
        GOOD, COMBINED, REORDERED, LOST_FIELD, ONCE_BAD_ADC, ONCE_RANGE, TWO_LOSSES,
        TIME_OUT, SILENT, WRONG_CHECKSUM, MISMATCH, REJECT, DENIED, WRONG_BINDER, DIED
    }

    /** Simulate Android's binding lifecycle and the real asynchronous Messenger reply contract. */
    static class Fake extends ContextWrapper {
        volatile Mode mode;
        final List<String> commands = new ArrayList<>(), ids = new ArrayList<>();
        ServiceConnection connection;
        ComponentName name;
        int bindings, releases;

        Fake(Mode mode) { super(org.robolectric.RuntimeEnvironment.getApplication()); this.mode = mode; }

        @Override public boolean bindService(Intent intent, ServiceConnection client, int flags) {
            assertEquals(Context.BIND_AUTO_CREATE, flags);
            assertEquals("android.intent.action.peloton.SensorData", intent.getAction());
            assertTrue(intent.hasCategory("com.peloton.sensor.category.BIKE"));
            assertEquals(1, intent.getCategories().size());
            name = intent.getComponent();
            assertEquals("com.peloton.service.SensorData", name.getPackageName());
            assertEquals("com.peloton.sensor.SensorService", name.getClassName());
            bindings++;
            connection = client;
            if (mode == Mode.DENIED) throw new SecurityException();
            if (mode == Mode.REJECT) return false;
            if (mode == Mode.WRONG_BINDER) {
                client.onServiceConnected(name, new Binder());
                return true;
            }
            Messenger messenger = new Messenger(new Handler(Looper.getMainLooper(), this::handle));
            client.onServiceConnected(name, messenger.getBinder());
            return true;
        }

        @Override public void unbindService(ServiceConnection client) {
            assertSame(connection, client);
            releases++;
        }

        private boolean handle(Message message) {
            String command = message.getData().getString("command");
            String id = message.getData().getString("requestId");
            if (message.what != 12 || message.replyTo == null || id == null || command == null) return true;
            commands.add(command);
            ids.add(id);
            if (mode == Mode.DIED) {
                connection.onBindingDied(name);
                return true;
            }
            String hex = switch (command) {
                case CADENCE -> "F1 41 03 36 38 30 D3 F6";
                case POWER -> "f1,44,05,35,39,31,32,30,3b,f6";
                case ADC -> "F1 4A 04 36 35 35 30 0F F6";
                case LEVEL -> "F1 49 03 31 33 30 D1 F6";
                default -> "TIME_OUT";
            };
            reply(message.replyTo, 14, "previous-" + id, "TIME_OUT");
            reply(message.replyTo, 12, id, "TIME_OUT");
            if (mode == Mode.SILENT) return true;
            if (mode == Mode.COMBINED) hex = "E1 41 06 56 1F 00 DC 00 00 33 F6";
            if (mode == Mode.REORDERED && commands.size() == 5) return true;
            if (mode == Mode.LOST_FIELD && commands.size() == 8) {
                // A delayed duplicate with a valid checksum and the previous round's request ID.
                reply(message.replyTo, 14, ids.get(3), hex);
                return true;
            }
            if (mode == Mode.ONCE_BAD_ADC && commands.size() == 7) {
                reply(message.replyTo, 14, id, "TIME_OUT"); return true;
            }
            if (mode == Mode.ONCE_BAD_ADC && commands.size() == 9) {
                // The old batch's ADC reply cannot complete the new round.
                reply(message.replyTo, 14, ids.get(6), "F1 4A 04 36 35 35 30 0F F6");
            }
            if (mode == Mode.ONCE_RANGE && commands.size() == 8) hex = "F1 49 03 31 30 31 CF F6";
            if (mode == Mode.TWO_LOSSES && command.equals(ADC)) hex = "TIME_OUT";
            if (mode == Mode.TIME_OUT) hex = "TIME_OUT";
            if (mode == Mode.WRONG_CHECKSUM && command.equals(ADC)) hex = "F1 4A 04 36 35 35 30 00 F6";
            if (mode == Mode.MISMATCH && command.equals(POWER)) hex = "F1 49 03 31 33 30 D1 F6";
            reply(message.replyTo, 14, id, hex);
            if (mode == Mode.REORDERED && commands.size() == 8) {
                reply(message.replyTo, 14, ids.get(4), "F1 41 03 37 38 30 D4 F6");
            }
            return true;
        }

        private static void reply(Messenger to, int code, String id, String hex) {
            Message response = Message.obtain(null, code);
            response.getData().putString("requestId", id);
            response.getData().putString("responseHexString", hex);
            try { to.send(response); } catch (RemoteException ignored) { }
        }
    }

    @Test public void originalBikeModelsOnly() {
        for (String model : new String[]{"PLTN-RB1VO-2", "PLTN-RB1VO", "PLTN-RB1VQ", "RB1VQ"}) {
            assertTrue(model, SensorDataLink.supports(model));
        }
        for (String model : new String[]{"PLTN-TTR01", "G700", "PLTN-ATR01", "Pixel 9", "RB1VO-test", ""}) {
            assertFalse(model, SensorDataLink.supports(model));
        }
        assertFalse(SensorDataLink.supports(null));
    }

    @Test public void readsFourFixedFieldsOncePerRoundAndRejectsUnrelatedReplies() throws Exception {
        Fake context = new Fake(Mode.GOOD);
        try (SensorDataLink link = new SensorDataLink(context)) {
            link.connect();
            V1Status s = link.poll();
            assertEquals(86, s.rpm);
            assertEquals(219.5, s.watts(), 0);
            assertEquals(31, s.resistance);
            assertEquals(556, s.adc);
            assertEquals(35, s.bytes().length);
            assertEquals(s.watts(), link.poll().watts(), 0);
            assertEquals(Arrays.asList(CADENCE, POWER, ADC, LEVEL, CADENCE, POWER, ADC, LEVEL), context.commands);
            assertEquals(8, new HashSet<>(context.ids).size());
        }
        assertEquals(1, context.releases);
    }

    @Test public void combinedSensorsNeverReceiveTheThreeExtraQueries() throws Exception {
        Fake context = new Fake(Mode.COMBINED);
        try (SensorDataLink link = new SensorDataLink(context)) {
            link.connect();
            for (int i = 0; i < 2; i++) {
                V1Status sample = link.poll();
                assertEquals(86, sample.rpm);
                assertEquals(220.0, sample.watts(), 0);
                assertEquals(31, sample.resistance);
                assertEquals(-1, sample.adc);
            }
            assertEquals(Arrays.asList(CADENCE, CADENCE), context.commands);
        }
    }

    @Test public void queuedRepliesCanArriveInAnyOrderButCannotCrossRounds() throws Exception {
        for (Mode mode : new Mode[]{Mode.REORDERED, Mode.LOST_FIELD}) {
            Fake context = new Fake(mode);
            try (SensorDataLink link = new SensorDataLink(context)) {
                link.connect();
                assertEquals(86, link.poll().rpm);
                if (mode == Mode.REORDERED) assertEquals(87, link.poll().rpm);
                else assertThrows(java.net.SocketTimeoutException.class, link::poll);
                assertEquals(8, context.commands.size());
            }
        }
    }

    @Test public void failedBatchRetriesSequentiallyWithFreshIdsAndRejectsLateAdc() throws Exception {
        Fake context = new Fake(Mode.ONCE_BAD_ADC);
        try (SensorDataLink link = new SensorDataLink(context)) {
            link.connect(); link.poll();
            assertThrows(java.net.SocketTimeoutException.class, link::poll);
            assertTrue(link.canRetry());
            assertEquals(86, link.poll().rpm);
            assertEquals(12, context.commands.size());
            assertEquals(12, new HashSet<>(context.ids).size());
            assertFalse(context.ids.get(6).equals(context.ids.get(10)));
        }
        assertEquals(1, context.bindings);
    }
    @Test public void checksumValidOutOfRangeFrameIsRejectedWithoutTransportDeath() throws Exception {
        Fake context = new Fake(Mode.ONCE_RANGE);
        try (SensorDataLink link = new SensorDataLink(context)) {
            link.connect(); link.poll();
            assertThrows(org.afferfree.protocol.V1Session.RejectedFrameException.class, link::poll);
            assertTrue(link.canRetry()); assertEquals(31, link.poll().resistance);
        }
    }
    @Test public void cancelledAndDisconnectedSessionsDoNotSendFurtherReads() throws Exception {
        Fake context = new Fake(Mode.GOOD);
        try (SensorDataLink link = new SensorDataLink(context)) {
            link.connect();
            link.poll();
            context.connection.onServiceDisconnected(context.name);
            assertThrows(IOException.class, link::poll);
            link.cancel();
            assertThrows(IOException.class, link::poll);
            assertEquals(4, context.commands.size());
        }
        assertEquals(1, context.releases);
    }

    @Test public void malformedRepliesTimeoutAndBinderLossStopBeforeACompleteReading() throws Exception {
        for (Mode mode : new Mode[]{Mode.TIME_OUT, Mode.SILENT, Mode.WRONG_CHECKSUM, Mode.MISMATCH, Mode.DIED}) {
            Fake context = new Fake(mode);
            try (SensorDataLink link = new SensorDataLink(context)) {
                link.connect();
                assertThrows(IOException.class, link::poll);
                assertTrue(context.commands.size() < 4);
            }
            assertEquals(1, context.bindings);
            assertEquals(1, context.releases);
        }
    }

    @Test public void rejectedOrIncorrectProviderNeverTriggersAnotherBinding() {
        for (Mode mode : new Mode[]{Mode.REJECT, Mode.DENIED, Mode.WRONG_BINDER}) {
            Fake context = new Fake(mode);
            try (SensorDataLink link = new SensorDataLink(context)) {
                assertThrows(IOException.class, link::connect);
            }
            assertEquals(1, context.bindings);
            assertEquals(1, context.releases);
            assertTrue(context.commands.isEmpty());
        }
    }

    @Test public void invalidHexIsNotAReading() {
        for (String response : new String[]{null, "TIME_OUT", "", "F1 41 03 36 38 30 D3 z6",
                "F1 41 03 36 38 30 D3 0F6", "F1 41 03 36 38 30 D3 F6 00 00 00 00"}) {
            assertThrows(IOException.class, () -> SensorDataLink.frame(response));
        }
    }

}
