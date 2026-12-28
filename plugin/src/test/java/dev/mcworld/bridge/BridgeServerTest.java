package dev.mcworld.bridge;

import static org.junit.jupiter.api.Assertions.assertEquals;

import java.io.DataInputStream;
import java.io.DataOutputStream;
import java.io.IOException;
import java.net.Socket;
import java.nio.ByteBuffer;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.logging.Logger;
import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.Timeout;

/** Talks raw bytes to the real socket server, with a stand-in for the world. */
@Timeout(10)
class BridgeServerTest {
    private static final int MAX_WAITING = 8;

    private final AtomicInteger handled = new AtomicInteger();
    private volatile boolean answering = true;
    private BridgeServer server;
    private Socket socket;
    private DataOutputStream out;
    private DataInputStream in;

    private record Reply(int type, int id, ByteBuffer body) {}

    @BeforeEach
    void connect() throws IOException {
        server = new BridgeServer(0, MAX_WAITING, new RequestHandler() {
            @Override
            public void handle(Request request) {
                request.payload().getInt();
                if (answering) {
                    request.ok(new byte[0]);
                }
                handled.incrementAndGet();
            }

            @Override
            public void disconnected() {}
        }, Logger.getAnonymousLogger());
        server.start();
        openSocket();
    }

    @AfterEach
    void disconnect() throws IOException {
        socket.close();
        server.close();
    }

    @Test
    void answersHelloAndLaterRequestsWithTheirIds() throws IOException {
        hello(Protocol.VERSION);
        Reply greeting = read();
        assertEquals(Protocol.OK, greeting.type());
        assertEquals(Protocol.VERSION, greeting.body().getShort());
        assertEquals(MAX_WAITING, greeting.body().getShort());

        send(Protocol.SET_BLOCKS, 77, new byte[4]);
        Reply reply = read();
        assertEquals(Protocol.OK, reply.type());
        assertEquals(77, reply.id());
    }

    @Test
    void acceptsAFrameThatArrivesOneByteAtATime() throws Exception {
        for (byte piece : new byte[] {0, 0, 0, 7, Protocol.HELLO, 0, 0, 0, 9, 0, Protocol.VERSION}) {
            out.write(piece);
            out.flush();
            Thread.sleep(5);
        }
        assertEquals(9, read().id());
    }

    @Test
    void refusesAnotherVersionAndCloses() throws IOException {
        hello(Protocol.VERSION + 1);
        assertError(Protocol.BAD_VERSION, read());
        assertEquals(-1, in.read());
    }

    @Test
    void refusesRequestsBeforeHello() throws IOException {
        send(Protocol.SET_BLOCKS, 1, new byte[4]);
        assertError(Protocol.BAD_VERSION, read());
        assertEquals(-1, in.read());
    }

    @Test
    void reportsAnOversizedFrameEvenWithUnreadInput() throws IOException {
        hello(Protocol.VERSION);
        read();
        out.writeInt(Protocol.MAX_FRAME_BYTES + 1);
        out.write(new byte[20000]);
        assertError(Protocol.BAD_FRAME, read());
        assertEquals(-1, in.read());
    }

    @Test
    void staysOpenAfterAShortPayload() throws IOException {
        hello(Protocol.VERSION);
        read();
        send(Protocol.SET_BLOCKS, 5, new byte[3]);
        assertError(Protocol.BAD_FRAME, read());
        send(Protocol.SET_BLOCKS, 6, new byte[4]);
        assertEquals(Protocol.OK, read().type());
    }

    @Test
    void servesTheNextClientAfterAnAbruptDisconnect() throws IOException {
        hello(Protocol.VERSION);
        read();
        out.writeInt(100);
        socket.setSoLinger(true, 0);
        socket.close();
        openSocket();
        hello(Protocol.VERSION);
        assertEquals(Protocol.OK, read().type());
    }

    @Test
    void stopsReadingWhenTooManyRequestsWait() throws Exception {
        hello(Protocol.VERSION);
        read();
        answering = false;
        for (int id = 0; id < 3 * MAX_WAITING; id++) {
            send(Protocol.SET_BLOCKS, id, new byte[4]);
        }
        Thread.sleep(300);
        assertEquals(MAX_WAITING, handled.get());
    }

    private void openSocket() throws IOException {
        socket = new Socket("127.0.0.1", server.port());
        out = new DataOutputStream(socket.getOutputStream());
        in = new DataInputStream(socket.getInputStream());
    }

    private void hello(int version) throws IOException {
        send(Protocol.HELLO, 1, new byte[] {0, (byte) version});
    }

    private void send(int type, int id, byte[] body) throws IOException {
        out.writeInt(Protocol.HEADER_BYTES + body.length);
        out.writeByte(type);
        out.writeInt(id);
        out.write(body);
    }

    private Reply read() throws IOException {
        byte[] frame = new byte[in.readInt()];
        in.readFully(frame);
        ByteBuffer buffer = ByteBuffer.wrap(frame);
        return new Reply(Byte.toUnsignedInt(buffer.get()), buffer.getInt(), buffer);
    }

    private static void assertError(int code, Reply reply) {
        assertEquals(Protocol.ERROR, reply.type());
        assertEquals(code, reply.body().getShort());
    }
}
