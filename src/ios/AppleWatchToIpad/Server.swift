//
//  Server.swift
//  MultiConnect
//
//  Created by michal on 29/11/2020.
//

import Foundation
import Network
#if canImport(UIKit)
import UIKit
#endif

class Server {
    // Preserve the optional singleton API used by AppDelegate, but do not permanently
    // lose the server if the initial listener creation fails.
    static let server: Server? = Server()
    private(set) var listener: NWListener?
    let SwiftDebug = swiftDebug()
    private let serviceType: String
    private let retryBase: TimeInterval
    private var retryDelay: TimeInterval
    private var retryScheduled = false
    private static var lastLogTime: Date = Date.distantPast
    private(set) var connections: [Connection] = []

    init(serviceType: String? = nil, retryBase: TimeInterval = 1) {
        #if canImport(UIKit)
        self.serviceType = serviceType ?? (UIDevice.current.userInterfaceIdiom == .pad ? "_qz_ipad._tcp" : "_qz_iphone._tcp")
        #else
        self.serviceType = serviceType ?? "_qz_iphone._tcp"
        #endif
        self.retryBase = retryBase
        self.retryDelay = retryBase
    }

    private func makeListener() throws -> NWListener {
        let tcpOptions = NWProtocolTCP.Options()
        tcpOptions.enableKeepalive = true
        tcpOptions.keepaliveIdle = 2
        tcpOptions.connectionTimeout = 5
        let parameters = NWParameters(tls: nil, tcp: tcpOptions)
        parameters.includePeerToPeer = true
        let candidate = try NWListener(using: parameters)
        candidate.service = NWListener.Service(name: "server", type: serviceType)
        return candidate
    }

    func start() {
        if !Thread.isMainThread {
            DispatchQueue.main.async { [weak self] in self?.start() }
            return
        }
        guard listener == nil, !retryScheduled else { return }
        do {
            let candidate = try makeListener()
            listener = candidate
            candidate.stateUpdateHandler = { [weak self, weak candidate] state in
                guard let self = self, let candidate = candidate else { return }
                self.handleListenerState(state, listener: candidate)
            }
            candidate.newConnectionHandler = { [weak self, weak candidate] incoming in
                guard let self = self, let candidate = candidate, self.listener === candidate else {
                    incoming.cancel()
                    return
                }
                self.SwiftDebug.qtDebug("listener.newConnectionHandler \(incoming)")
                self.pruneConnections()
                self.connections.append(Connection(connection: incoming))
            }
            candidate.start(queue: .main)
        } catch {
            SwiftDebug.qtDebug("QZ relay listener creation failed: \(error)")
            scheduleRetry()
        }
    }

    // Only the currently owned listener can initiate recovery. Late callbacks from a
    // previously cancelled listener must never tear down its replacement.
    func handleListenerState(_ state: NWListener.State, listener candidate: NWListener) {
        guard listener === candidate else { return }
        SwiftDebug.qtDebug("listener.stateUpdateHandler \(state)")
        switch state {
        case .ready:
            retryDelay = retryBase
        case .failed, .cancelled:
            listener = nil
            candidate.stateUpdateHandler = nil
            candidate.newConnectionHandler = nil
            candidate.cancel()
            for peer in connections {
                peer.connection.stateUpdateHandler = nil
                peer.connection.cancel()
            }
            connections.removeAll()
            scheduleRetry()
        default:
            break
        }
    }

    private func scheduleRetry() {
        guard !retryScheduled else { return }
        retryScheduled = true
        let delay = retryDelay
        retryDelay = min(retryDelay * 2, 30)
        DispatchQueue.main.asyncAfter(deadline: .now() + delay) { [weak self] in
            guard let self = self else { return }
            self.retryScheduled = false
            self.start()
        }
    }

    private func pruneConnections() {
        connections.removeAll { peer in
            switch peer.connection.state {
            case .failed, .cancelled:
                return true
            default:
                return false
            }
        }
    }

    func send(_ message: String) {
        if !Thread.isMainThread {
            DispatchQueue.main.async { [weak self] in self?.send(message) }
            return
        }
        pruneConnections()
        if listener == nil { start() }
        let now = Date()
        if now.timeIntervalSince(Server.lastLogTime) >= 1.0 {
            SwiftDebug.qtDebug("Server.send \(message) \(connections)")
            Server.lastLogTime = now
        }
        for peer in connections where peer.connection.state == .ready {
            peer.send(message)
        }
    }
}
