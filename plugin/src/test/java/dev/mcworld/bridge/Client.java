package dev.mcworld.bridge;

import static org.junit.jupiter.api.Assertions.assertEquals;

import java.io.DataInputStream;
import java.io.DataOutputStream;
import java.io.IOException;
import java.net.Socket;
import java.nio.ByteBuffer;
import java.util.function.Consumer;

/** The other end of the connection, for tests: sends frames and reads replies. */
final class Client implements AutoCloseable {
    record Reply(int type, int id, ByteBuffer body) {}

    final Socket socket;
    final DataOutputStream out;
    final DataInputStream in;

    Client(int port) throws IOException {
        socket = new Socket("127.0.0.1", port);
        socket.setSoTimeout(5000);  // an answer that never comes is a failure, not an endless test
        out = new DataOutputStream(socket.getOutputStream());
        in = new DataInputStream(socket.getInputStream());
    }

    static Client greeted(int port) throws IOException {
        Client client = new Client(port);
        client.send(Protocol.HELLO, 1, body -> body.putShort((short) Protocol.VERSION));
        assertEquals(Protocol.OK, client.read().type());
        return client;
    }

    void send(int type, int id, Consumer<ByteBuffer> writer) throws IOException {
        ByteBuffer body = ByteBuffer.allocate(Protocol.MAX_FRAME_BYTES);
        writer.accept(body);
        out.writeInt(Protocol.HEADER_BYTES + body.position());
        out.writeByte(type);
        out.writeInt(id);
        out.write(body.array(), 0, body.position());
        out.flush();
    }

    /** The next answer. News about progress is passed over, but not for ever. */
    Reply read() throws IOException {
        Reply reply = readFrame();
        for (int i = 0; i < 100 && reply.type() == Protocol.PROGRESS; i++) {
            reply = readFrame();
        }
        return reply;
    }

    private Reply readFrame() throws IOException {
        byte[] frame = new byte[in.readInt()];
        in.readFully(frame);
        ByteBuffer buffer = ByteBuffer.wrap(frame);
        return new Reply(Byte.toUnsignedInt(buffer.get()), buffer.getInt(), buffer);
    }

    void expectOk(int id) throws IOException {
        Reply reply = read();
        assertEquals(Protocol.OK, reply.type());
        assertEquals(id, reply.id());
    }

    void expectError(int id, int code) throws IOException {
        Reply reply = read();
        assertEquals(Protocol.ERROR, reply.type());
        assertEquals(id, reply.id());
        assertEquals(code, reply.body().getShort());
    }

    @Override
    public void close() throws IOException {
        socket.close();
    }
}
