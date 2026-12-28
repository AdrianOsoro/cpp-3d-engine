package dev.mcworld.bridge;

import java.io.BufferedInputStream;
import java.io.DataInputStream;
import java.io.EOFException;
import java.io.IOException;
import java.io.OutputStream;
import java.net.Socket;
import java.nio.BufferUnderflowException;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;
import java.util.concurrent.BlockingQueue;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.Semaphore;

/** One client: frames are read on the calling thread and replies are written by a second thread. */
final class Connection implements AutoCloseable {
    private static final int MAX_ERROR_TEXT_BYTES = 1024;
    private static final int LINGER_MILLIS = 500;
    private static final Outgoing END = new Outgoing(new byte[0], false);

    private record Outgoing(byte[] frame, boolean isAnswer) {}

    private final Socket socket;
    private final RequestHandler handler;
    private final BlockingQueue<Outgoing> outgoing = new LinkedBlockingQueue<>();
    private final int maxWaiting;
    /** Requests we may still accept before answering one. At zero we stop reading, so TCP holds the client back. */
    private final Semaphore room;
    private final Thread writer = new Thread(this::writeLoop, "mc-world-bridge-writer");

    Connection(Socket socket, RequestHandler handler, int maxWaiting) {
        this.socket = socket;
        this.handler = handler;
        this.maxWaiting = maxWaiting;
        this.room = new Semaphore(maxWaiting);
        writer.setDaemon(true);
    }

    /** Serves the client until it disconnects or breaks the protocol. */
    void run() throws IOException {
        socket.setTcpNoDelay(true);
        writer.start();
        DataInputStream in = new DataInputStream(new BufferedInputStream(socket.getInputStream()));
        boolean greeted = false;
        while (true) {
            int length;
            try {
                length = in.readInt();
            } catch (EOFException clientLeft) {
                return;
            }
            room.acquireUninterruptibly();
            if (length < Protocol.HEADER_BYTES || length > Protocol.MAX_FRAME_BYTES) {
                replyError(0, Protocol.BAD_FRAME, "illegal frame length " + Integer.toUnsignedString(length));
                finish(in);
                return;
            }
            byte[] frame = in.readNBytes(length);
            if (frame.length < length) {
                return;
            }
            ByteBuffer buffer = ByteBuffer.wrap(frame);
            Request request = new Request(Byte.toUnsignedInt(buffer.get()), buffer.getInt(), buffer, this);
            if (greeted) {
                dispatch(request);
            } else if (greet(request)) {
                greeted = true;
            } else {
                finish(in);
                return;
            }
        }
    }

    private boolean greet(Request request) {
        if (request.type() != Protocol.HELLO || request.payload().remaining() != Short.BYTES) {
            request.error(Protocol.BAD_VERSION, "the first message must be HELLO with a u16 version");
            return false;
        }
        int version = Short.toUnsignedInt(request.payload().getShort());
        if (version != Protocol.VERSION) {
            request.error(Protocol.BAD_VERSION, "this plugin speaks version " + Protocol.VERSION + ", not " + version);
            return false;
        }
        request.ok(ByteBuffer.allocate(2 * Short.BYTES).putShort((short) Protocol.VERSION)
                .putShort((short) maxWaiting).array());
        return true;
    }

    private void dispatch(Request request) {
        try {
            handler.handle(request);
        } catch (BufferUnderflowException tooShort) {
            request.error(Protocol.BAD_FRAME, "payload is too short for its type");
        } catch (Protocol.MalformedPayload malformed) {
            request.error(Protocol.BAD_FRAME, malformed.getMessage());
        }
    }

    void replyError(int id, int code, String message) {
        byte[] text = message.getBytes(StandardCharsets.UTF_8);
        if (text.length > MAX_ERROR_TEXT_BYTES) {
            text = Arrays.copyOf(text, MAX_ERROR_TEXT_BYTES);
        }
        reply(Protocol.ERROR, id, ByteBuffer.allocate(2 * Short.BYTES + text.length)
                .putShort((short) code).putShort((short) text.length).put(text).array());
    }

    void reply(int type, int id, byte[] body) {
        outgoing.add(new Outgoing(frame(type, id, body), true));
    }

    /** Sends a message that answers no request. */
    void event(int type, byte[] body) {
        outgoing.add(new Outgoing(frame(type, 0, body), false));
    }

    private static byte[] frame(int type, int id, byte[] body) {
        return ByteBuffer.allocate(Integer.BYTES + Protocol.HEADER_BYTES + body.length)
                .putInt(Protocol.HEADER_BYTES + body.length).put((byte) type).putInt(id).put(body).array();
    }

    private void writeLoop() {
        try {
            OutputStream out = socket.getOutputStream();
            for (Outgoing next = outgoing.take(); next != END; next = outgoing.take()) {
                out.write(next.frame());
                if (next.isAnswer()) {
                    room.release();
                }
            }
            socket.shutdownOutput();
        } catch (IOException | InterruptedException gone) {
            close();
        } finally {
            // Wake the reader if it is waiting for a permit; its next read then sees the closed socket.
            room.release(maxWaiting);
        }
    }

    /**
     * Sends what is queued, then reads and drops input for a moment. Closing with unread input makes TCP
     * reset the connection, which could destroy the error message before the client reads it.
     */
    private void finish(DataInputStream in) throws IOException {
        outgoing.add(END);
        socket.setSoTimeout(LINGER_MILLIS);
        long deadline = System.nanoTime() + LINGER_MILLIS * 1_000_000L;
        byte[] dropped = new byte[8192];
        try {
            while (System.nanoTime() < deadline && in.read(dropped) >= 0) {
                // Keep dropping.
            }
        } catch (IOException doneWaiting) {
            // Timed out or the client left; either way the caller closes the socket.
        }
    }

    @Override
    public void close() {
        writer.interrupt();
        try {
            socket.close();
        } catch (IOException alreadyGone) {
            // Nothing left to release.
        }
    }
}
