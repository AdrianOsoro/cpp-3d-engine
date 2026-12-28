package dev.mcworld.bridge;

import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;

/** Constants and string encoding from PROTOCOL.md. */
final class Protocol {
    static final int VERSION = 1;
    static final int PORT = 4711;
    static final int HEADER_BYTES = 5;
    static final int MAX_FRAME_BYTES = 65536;

    static final int HELLO = 0x01;
    static final int SET_BLOCK = 0x02;
    static final int OK = 0x80;
    static final int ERROR = 0x81;

    static final int BAD_FRAME = 1;
    static final int BAD_VERSION = 2;
    static final int UNKNOWN_TYPE = 3;
    static final int UNKNOWN_BLOCK = 4;
    static final int CHUNK_NOT_LOADED = 6;
    static final int INTERNAL = 7;
    static final int OUTSIDE_HEIGHT = 8;

    private Protocol() {}

    static String readString(ByteBuffer payload) {
        byte[] bytes = new byte[Short.toUnsignedInt(payload.getShort())];
        payload.get(bytes);
        return new String(bytes, StandardCharsets.UTF_8);
    }
}
