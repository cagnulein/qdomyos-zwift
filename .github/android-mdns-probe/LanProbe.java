package org.qz.mdnsprobe;

import android.app.Instrumentation;
import android.app.Activity;
import android.content.Context;
import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.NetworkRequest;
import android.net.LinkProperties;
import android.net.LinkAddress;
import android.net.nsd.NsdManager;
import android.net.nsd.NsdServiceInfo;
import android.net.wifi.WifiManager;
import android.os.Bundle;
import java.io.*;
import java.net.*;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.*;
import org.json.JSONObject;

// Independent Android DNS-SD client: no QZ implementation or host-side port forwarding.
public final class LanProbe extends Instrumentation {
    private Bundle args;
    @Override public void onCreate(Bundle arguments) {
        args = arguments;
        start();
    }
    private static void require(boolean condition, String detail) throws IOException {
        if (!condition) throw new IOException(detail);
    }
    private static String attr(NsdServiceInfo service, String key) {
        byte[] value = service.getAttributes().get(key);
        return value == null ? "" : new String(value, StandardCharsets.UTF_8);
    }
    private NsdServiceInfo discover(String type, String prefix) throws Exception {
        NsdManager nsd = (NsdManager) getTargetContext().getSystemService(Context.NSD_SERVICE);
        BlockingQueue<NsdServiceInfo> candidates = new LinkedBlockingQueue<>();
        CompletableFuture<String> stopped = new CompletableFuture<>();
        CompletableFuture<String> failure = new CompletableFuture<>();
        NsdManager.DiscoveryListener browser = new NsdManager.DiscoveryListener() {
            public void onDiscoveryStarted(String t) {}
            public void onDiscoveryStopped(String t) { stopped.complete(t); }
            public void onStartDiscoveryFailed(String t, int code) { failure.complete("start failed " + code); }
            public void onStopDiscoveryFailed(String t, int code) { stopped.completeExceptionally(new IOException("stop failed " + code)); }
            public void onServiceFound(NsdServiceInfo s) {
                android.util.Log.i("QzLanProbe", "DNS-SD found " + type + " " + s.getServiceName());
                if (s.getServiceName().startsWith(prefix)) candidates.offer(s);
            }
            public void onServiceLost(NsdServiceInfo s) {}
        };
        nsd.discoverServices(type, NsdManager.PROTOCOL_DNS_SD, browser);
        try {
            long deadline = System.nanoTime() + TimeUnit.SECONDS.toNanos(70);
            while (System.nanoTime() < deadline) {
                if (failure.isDone()) throw new IOException(failure.get());
                NsdServiceInfo candidate = candidates.poll(2, TimeUnit.SECONDS);
                if (candidate == null) continue;
                CompletableFuture<NsdServiceInfo> result = new CompletableFuture<>();
                nsd.resolveService(candidate, new NsdManager.ResolveListener() {
                    public void onResolveFailed(NsdServiceInfo s, int error) {
                        result.completeExceptionally(new IOException("resolve failed " + error));
                    }
                    public void onServiceResolved(NsdServiceInfo s) { result.complete(s); }
                });
                try {
                    return result.get(15, TimeUnit.SECONDS);
                } catch (ExecutionException e) {
                    System.out.println("Retry DNS-SD: " + e.getCause());
                }
            }
            throw new IOException("No resolved service " + prefix + " (" + type + ")");
        } finally {
            if (!failure.isDone()) {
                nsd.stopServiceDiscovery(browser);
                stopped.get(10, TimeUnit.SECONDS);
            }
        }
    }
    private static Socket connect(InetAddress address, int port) throws IOException {
        Socket socket = new Socket();
        try {
            socket.connect(new InetSocketAddress(address, port), 8000);
            socket.setSoTimeout(15000);
            return socket;
        } catch (IOException e) {
            socket.close();
            throw e;
        }
    }
    private static void dircon(InetAddress host, int port) throws Exception {
        try (Socket s = connect(host, port)) {
            s.getOutputStream().write(new byte[]{1, 1, 1, 0, 0, 0});
            DataInputStream in = new DataInputStream(s.getInputStream());
            // Ignore unrelated notifications until the response to DISCOVER_SERVICES.
            for (int i = 0; i < 50; i++) {
                int version = in.readUnsignedByte(), id = in.readUnsignedByte();
                int seq = in.readUnsignedByte(), status = in.readUnsignedByte();
                int length = in.readUnsignedShort();
                byte[] payload = new byte[length];
                in.readFully(payload);
                require(version == 1, "DirCon protocol version");
                if (id != 1 || seq != 1) continue;
                require(status == 0 && length > 0 && length % 16 == 0, "Invalid DirCon discovery response");
                boolean ftms = false;
                for (int j = 0; j < length; j += 16) {
                    if ((payload[j+2] & 255) == 0x18 && (payload[j+3] & 255) == 0x26) ftms = true;
                }
                require(ftms, "DirCon FTMS service not present");
                return;
            }
            throw new IOException("No DirCon service discovery response");
        }
    }
    private void websocket(InetAddress host, int port) throws Exception {
        try (Socket s = connect(host, port)) {
            String request = "GET / HTTP/1.1\r\nHost: " + host.getHostAddress() + ":" + port +
                "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n" +
                "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";
            s.getOutputStream().write(request.getBytes(StandardCharsets.US_ASCII));
            DataInputStream in = new DataInputStream(new BufferedInputStream(s.getInputStream()));
            ByteArrayOutputStream headers = new ByteArrayOutputStream();
            int last = 0;
            while (headers.size() < 16384) {
                int b = in.readUnsignedByte();
                headers.write(b);
                last = (last << 8) | b;
                if (last == 0x0d0a0d0a) break;
            }
            String response = headers.toString("US-ASCII");
            require(response.startsWith("HTTP/1.1 101") || response.startsWith("HTTP/1.0 101"), "WebSocket upgrade: " + response);
            require(response.toLowerCase(java.util.Locale.ROOT).contains("sec-websocket-accept: s3pplmbitxaq9kygzzhzrbk+xoo="),
                "Incorrect WebSocket accept");
            progress("QZ_WS_UPGRADE_OK " + host + ":" + port);
            // QZ can publish DNS-SD before the fake device starts producing telemetry.
            // Keep the JSON assertion, but allow a slower emulator to complete startup.
            s.setSoTimeout(60000);
            for (int i = 0; i < 30; i++) {
                int flags = in.readUnsignedByte(), size = in.readUnsignedByte();
                progress("QZ_WS_FRAME flags=" + flags + " size=" + size);
                require((size & 128) == 0, "Server frame must be unmasked");
                long length = size & 127;
                if (length == 126) length = in.readUnsignedShort();
                else if (length == 127) length = in.readLong();
                require(length >= 0 && length <= 1024 * 1024, "Unexpected WebSocket frame length");
                byte[] body = new byte[(int)length]; in.readFully(body);
                if ((flags & 15) == 1 && (flags & 128) != 0) {
                    JSONObject json = new JSONObject(new String(body, StandardCharsets.UTF_8));
                    if (json.length() > 0) return;
                }
                require((flags & 15) != 8, "WebSocket closed before telemetry");
            }
            throw new IOException("No JSON WebSocket message");
        }
    }
    // Control experiment independent of QZ: native Android DNS-SD publication
    // and discovery, plus a TCP round trip containing a unique run token.
    private void progress(String message) {
        android.util.Log.i("QzLanProbe", message);
        Bundle status = new Bundle();
        status.putString("stream", message + "\n");
        sendStatus(1, status);
    }
    private void preflightServer(InetAddress address, String token) throws Exception {
        NsdManager nsd = (NsdManager) getTargetContext().getSystemService(Context.NSD_SERVICE);
        CompletableFuture<NsdServiceInfo> registered = new CompletableFuture<>();
        CompletableFuture<Void> unregistered = new CompletableFuture<>();
        NsdManager.RegistrationListener listener = new NsdManager.RegistrationListener() {
            public void onServiceRegistered(NsdServiceInfo service) { registered.complete(service); }
            public void onRegistrationFailed(NsdServiceInfo service, int code) {
                registered.completeExceptionally(new IOException("NSD registration failed " + code));
            }
            public void onServiceUnregistered(NsdServiceInfo service) { unregistered.complete(null); }
            public void onUnregistrationFailed(NsdServiceInfo service, int code) {
                unregistered.completeExceptionally(new IOException("NSD unregistration failed " + code));
            }
        };
        try (ServerSocket server = new ServerSocket()) {
            server.bind(new InetSocketAddress(address, 0));
            server.setSoTimeout(115000);
            NsdServiceInfo info = new NsdServiceInfo();
            info.setServiceName("QZ CI " + token);
            info.setServiceType("_qz-ci._tcp.");
            info.setPort(server.getLocalPort());
            info.setAttribute("token", token);
            nsd.registerService(info, NsdManager.PROTOCOL_DNS_SD, listener);
            try {
                NsdServiceInfo published = registered.get(20, TimeUnit.SECONDS);
                require(info.getServiceName().equals(published.getServiceName()), "Unexpected preflight name");
                progress("QZ_PREFLIGHT_READY " + token + " port=" + server.getLocalPort());
                try (Socket peer = server.accept()) {
                    peer.setSoTimeout(10000);
                    DataInputStream input = new DataInputStream(peer.getInputStream());
                    require(token.equals(input.readUTF()), "Preflight request token mismatch");
                    DataOutputStream output = new DataOutputStream(peer.getOutputStream());
                    output.writeUTF("echo:" + token);
                    output.flush();
                }
            } finally {
                if (registered.isDone() && !registered.isCompletedExceptionally()) {
                    nsd.unregisterService(listener);
                    unregistered.get(10, TimeUnit.SECONDS);
                }
            }
        }
    }
    private void preflightClient(InetAddress expected, String token) throws Exception {
        NsdServiceInfo service = discover("_qz-ci._tcp.", "QZ CI " + token);
        require(("QZ CI " + token).equals(service.getServiceName()), "Wrong preflight instance");
        require(expected.equals(service.getHost()), "Native NSD advertised " + service.getHost() + " expected " + expected);
        require(token.equals(attr(service, "token")), "Native NSD TXT token mismatch");
        progress("QZ_PREFLIGHT_NSD_OK " + service.getHost() + ":" + service.getPort());
        try (Socket socket = connect(service.getHost(), service.getPort())) {
            DataOutputStream output = new DataOutputStream(socket.getOutputStream());
            output.writeUTF(token);
            output.flush();
            DataInputStream input = new DataInputStream(socket.getInputStream());
            require(("echo:" + token).equals(input.readUTF()), "Native TCP echo mismatch");
        }
    }
    // Hold a real cellular Network request while the QZ process uses normal routing.
    // No process or QZ socket is bound to an artificial Network.
    private String dualTransport(ConnectivityManager cm, InetAddress expected) {
        String wifi = null, cell = null;
        for (Network network : cm.getAllNetworks()) {
            NetworkCapabilities caps = cm.getNetworkCapabilities(network);
            LinkProperties props = cm.getLinkProperties(network);
            if (caps == null || props == null) continue;
            for (LinkAddress link : props.getLinkAddresses()) {
                InetAddress address = link.getAddress();
                if (!(address instanceof Inet4Address) || address.isLoopbackAddress() ||
                    address.isLinkLocalAddress() || address.isAnyLocalAddress()) continue;
                if (caps.hasTransport(NetworkCapabilities.TRANSPORT_WIFI) && expected.equals(address))
                    wifi = props.getInterfaceName() + "/" + address.getHostAddress();
                if (caps.hasTransport(NetworkCapabilities.TRANSPORT_CELLULAR) && !expected.equals(address))
                    cell = props.getInterfaceName() + "/" + address.getHostAddress();
            }
        }
        if (wifi == null || cell == null || wifi.split("/")[0].equals(cell.split("/")[0])) return null;
        return "wifi=" + wifi + " cellular=" + cell;
    }
    private void multinetHold(InetAddress expected, String token) throws Exception {
        ConnectivityManager cm = (ConnectivityManager) getTargetContext().getSystemService(Context.CONNECTIVITY_SERVICE);
        NetworkRequest request = new NetworkRequest.Builder()
            .addTransportType(NetworkCapabilities.TRANSPORT_CELLULAR)
            .addCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET).build();
        ConnectivityManager.NetworkCallback callback = new ConnectivityManager.NetworkCallback() {};
        cm.requestNetwork(request, callback);
        ScheduledExecutorService check = Executors.newSingleThreadScheduledExecutor();
        java.util.concurrent.atomic.AtomicBoolean lost = new java.util.concurrent.atomic.AtomicBoolean(false);
        try {
            String state = null;
            for (int i = 0; i < 30 && state == null; i++) {
                state = dualTransport(cm, expected);
                if (state == null) Thread.sleep(2000);
            }
            require(state != null, "INFRASTRUCTURE_PREFLIGHT_FAIL: no independent Wi-Fi and cellular IPv4 transports");
            progress("QZ_MULTINET_READY " + state);
            check.scheduleAtFixedRate(new Runnable() {
                @Override public void run() {
                try {
                    String current = dualTransport(cm, expected);
                    if (current == null) {
                        lost.set(true);
                        android.util.Log.e("QzLanProbe", "QZ_MULTINET_LOST");
                    } else android.util.Log.i("QzLanProbe", "QZ_MULTINET_ACTIVE " + current);
                } catch (Exception e) {
                    lost.set(true);
                    android.util.Log.e("QzLanProbe", "QZ_MULTINET_LOST", e);
                }
                }
            }, 0, 1, TimeUnit.SECONDS);
            preflightServer(expected, token);
            // The shell stops this instrumentation only after the independent QZ probe finishes.
            progress("QZ_MULTINET_PREFLIGHT_DONE");
            for (int i = 0; i < 300; i++) {
                require(!lost.get(), "INFRASTRUCTURE_PREFLIGHT_FAIL: dual transport lost");
                Thread.sleep(1000);
            }
        } finally {
            check.shutdownNow();
            cm.unregisterNetworkCallback(callback);
        }
    }
    @Override public void onStart() {
        Bundle result = new Bundle();
        WifiManager.MulticastLock lock = null;
        try {
            WifiManager wifi = (WifiManager) getTargetContext().getApplicationContext().getSystemService(Context.WIFI_SERVICE);
            lock = wifi.createMulticastLock("QZ-LAN-CI"); lock.acquire();
            if ("loopback".equals(args.getString("mode"))) {
                InetAddress loopback = InetAddress.getByName("127.0.0.1");
                websocket(loopback, Integer.parseInt(args.getString("wsPort")));
                dircon(loopback, Integer.parseInt(args.getString("dcPort")));
                result.putString("stream", "QZ_LAN_PASS: same-device IPv4 loopback protocols\n");
                finish(Activity.RESULT_OK, result);
                return;
            }
            InetAddress expected = InetAddress.getByName(args.getString("serverIp"));
            require(expected instanceof Inet4Address, "Expected Wi-Fi IPv4");
            String mode = args.getString("mode");
            if ("multinet-hold".equals(mode)) {
                String token = args.getString("token");
                require(token != null && !token.isEmpty(), "Missing multinet token");
                multinetHold(expected, token);
                result.putString("stream", "QZ_MULTINET_HOLD_FINISHED\n");
                finish(Activity.RESULT_OK, result);
                return;
            }
            if ("preflight-server".equals(mode) || "preflight-client".equals(mode)) {
                String token = args.getString("token");
                require(token != null && !token.isEmpty(), "Missing preflight token");
                if ("preflight-server".equals(mode)) preflightServer(expected, token);
                else preflightClient(expected, token);
                result.putString("stream", "QZ_PREFLIGHT_PASS: " + mode + "\n");
                finish(Activity.RESULT_OK, result);
                return;
            }
            NsdServiceInfo ws = discover("_qzws._tcp.", "QZ Fitness WebSocket");
            progress("QZ_WS_RESOLVED " + ws.getServiceName() + " " + ws.getHost() + ":" + ws.getPort());
            require(expected.equals(ws.getHost()), "QZWS advertised " + ws.getHost() + " expected " + expected);
            require("/".equals(attr(ws,"path")) && "ws".equals(attr(ws,"protocol")) &&
                "1".equals(attr(ws,"version")), "QZWS TXT mismatch");
            websocket(ws.getHost(), ws.getPort());
            progress("QZ_WS_PROTOCOL_OK");
            NsdServiceInfo dc = discover("_wahoo-fitness-tnp._tcp.", "Wahoo TREAD");
            progress("QZ_DIRCON_RESOLVED " + dc.getServiceName() + " " + dc.getHost() + ":" + dc.getPort());
            require(expected.equals(dc.getHost()), "DirCon advertised " + dc.getHost() + " expected " + expected);
            require(!attr(dc,"serial-number").isEmpty() && attr(dc,"ble-service-uuids").contains("1826"), "DirCon TXT mismatch");
            dircon(dc.getHost(), dc.getPort());
            result.putString("stream", "QZ_LAN_PASS: DNS-SD, IPv4, TXT, WebSocket JSON, DirCon FTMS\n" +
                "QZ_PORTS " + ws.getPort() + " " + dc.getPort() + "\n");
            finish(Activity.RESULT_OK, result);
        } catch (Throwable e) {
            result.putString("stream", "QZ_LAN_FAIL: " + android.util.Log.getStackTraceString(e));
            finish(Activity.RESULT_CANCELED, result);
        } finally {
            if (lock != null && lock.isHeld()) lock.release();
        }
    }
}
