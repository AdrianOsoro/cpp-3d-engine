package dev.mcworld.bridge;

import java.io.IOException;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.util.logging.Level;
import java.util.logging.Logger;

/** Listens on 127.0.0.1 and serves one client at a time. Knows nothing about Paper. */
final class BridgeServer implements AutoCloseable {
    private final RequestHandler handler;
    private final int maxWaiting;
    private final Logger log;
    private final ServerSocket listener = new ServerSocket();
    private volatile Connection active;

    BridgeServer(int port, int maxWaiting, RequestHandler handler, Logger log) throws IOException {
        this.handler = handler;
        this.maxWaiting = maxWaiting;
        this.log = log;
        listener.setReuseAddress(true);
        listener.bind(new InetSocketAddress(InetAddress.getByAddress(new byte[] {127, 0, 0, 1}), port));
    }

    void start() {
        Thread thread = new Thread(this::acceptLoop, "mc-world-bridge-reader");
        thread.setDaemon(true);
        thread.start();
    }

    int port() {
        return listener.getLocalPort();
    }

    private void acceptLoop() {
        while (!listener.isClosed()) {
            try (Socket socket = listener.accept();
                    Connection connection = new Connection(socket, handler, maxWaiting)) {
                active = connection;
                if (listener.isClosed()) {
                    return;
                }
                log.info("Client connected");
                connection.run();
                log.info("Client disconnected");
            } catch (IOException problem) {
                if (!listener.isClosed()) {
                    log.log(Level.WARNING, "Client connection ended: {0}", problem.getMessage());
                }
            } catch (RuntimeException bug) {
                log.log(Level.SEVERE, "Bridge error; the client was dropped", bug);
            }
            handler.disconnected();
        }
    }

    @Override
    public void close() throws IOException {
        listener.close();
        Connection current = active;
        if (current != null) {
            current.close();
        }
    }
}
