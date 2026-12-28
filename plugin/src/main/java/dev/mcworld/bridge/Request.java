package dev.mcworld.bridge;

import java.nio.ByteBuffer;

/** One decoded frame. The handler must call exactly one of ok or error, from any thread. */
record Request(int type, int id, ByteBuffer payload, Connection connection) {
    void ok(byte[] body) {
        connection.reply(Protocol.OK, id, body);
    }

    void error(int code, String message) {
        connection.replyError(id, code, message);
    }
}
