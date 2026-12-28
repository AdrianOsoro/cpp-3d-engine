package dev.mcworld.bridge;

import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;

/** Constants and value encoding from PROTOCOL.md. */
final class Protocol {
    static final int VERSION = 2;
    static final int HEADER_BYTES = 5;
    static final int MAX_FRAME_BYTES = 65536;
    static final int SECTION_CELLS = 4096;
    /** Palette index for a cell that a build leaves alone, or that a read cannot name. */
    static final int UNTOUCHED = 0xffff;
    /** How far from the middle anything may be, in blocks; the game itself ends a little further out. */
    static final double MAX_HORIZONTAL = 29_999_000;

    static final int HELLO = 0x01;
    static final int GET_SECTION = 0x03;
    static final int GET_PLAYER_POS = 0x04;
    static final int LIST_PLAYERS = 0x05;
    static final int GET_STATUS = 0x06;
    static final int GET_GROUND = 0x07;
    static final int DEFINE_PALETTE = 0x10;
    static final int SET_BLOCKS = 0x11;
    static final int FILL_REGION = 0x12;
    static final int DONE = 0x13;
    static final int SET_ARRIVAL = 0x14;
    static final int DEFINE_MODEL = 0x20;
    static final int SPAWN_MODELS = 0x21;
    static final int MOVE = 0x22;
    static final int SPAWN_MOBS = 0x23;
    static final int WALK_MOBS = 0x24;
    static final int REMOVE = 0x25;
    static final int GET_PLACES = 0x26;
    static final int GET_EVENTS = 0x30;
    static final int SEAT = 0x31;
    static final int SET_DOWN = 0x32;
    static final int TELL = 0x33;
    static final int SHOW_MENU = 0x34;
    static final int EXCHANGE = 0x35;
    static final int SPAWN_HANDLES = 0x36;
    static final int SEND_FAR = 0x37;
    static final int FIND_BLOCKS = 0x38;
    static final int SET_DOORS = 0x39;
    static final int OK = 0x80;
    static final int ERROR = 0x81;
    static final int PROGRESS = 0xc1;

    static final int BAD_FRAME = 1;
    static final int BAD_VERSION = 2;
    static final int UNKNOWN_TYPE = 3;
    static final int UNKNOWN_BLOCK = 4;
    static final int PLAYER_OFFLINE = 5;
    static final int INTERNAL = 7;
    static final int OUTSIDE_HEIGHT = 8;
    static final int NOT_IN_PALETTE = 9;
    static final int BAD_THING = 10;
    static final int TOO_MANY = 11;

    private Protocol() {}

    /** The payload does not fit its message type. */
    static final class MalformedPayload extends RuntimeException {
        private static final long serialVersionUID = 1L;

        MalformedPayload(String message) {
            super(message);
        }
    }

    static String readString(ByteBuffer payload) {
        byte[] bytes = new byte[Short.toUnsignedInt(payload.getShort())];
        payload.get(bytes);
        return new String(bytes, StandardCharsets.UTF_8);
    }

    static void requireEnd(ByteBuffer payload) {
        if (payload.hasRemaining()) {
            throw new MalformedPayload(payload.remaining() + " unexpected bytes at the end");
        }
    }

    static void requireHorizontal(double x, double z) {
        // Written so that NaN fails too.
        if (!(Math.abs(x) <= MAX_HORIZONTAL && Math.abs(z) <= MAX_HORIZONTAL)) {
            throw new MalformedPayload("the place " + x + ", " + z + " is outside the world");
        }
    }

    /** The same for a section or chunk, whose place in blocks may be too large for an int. */
    static void requireSectionHorizontal(int sectionX, int sectionZ) {
        requireHorizontal(sectionX * 16.0, sectionZ * 16.0);
    }

    /** Expands runs of (u16 count, u16 block) into one palette index per cell of a section. */
    static char[] readRuns(ByteBuffer payload) {
        char[] cells = new char[SECTION_CELLS];
        int filled = 0;
        while (filled < SECTION_CELLS) {
            int count = Short.toUnsignedInt(payload.getShort());
            char block = payload.getChar();
            if (count == 0 || count > SECTION_CELLS - filled) {
                throw new MalformedPayload("runs do not cover a section exactly");
            }
            Arrays.fill(cells, filled, filled + count, block);
            filled += count;
        }
        return cells;
    }

    static byte[] writeRuns(char[] cells) {
        ByteBuffer out = ByteBuffer.allocate(cells.length * 2 * Short.BYTES);
        for (int start = 0; start < cells.length;) {
            int end = start + 1;
            while (end < cells.length && cells[end] == cells[start]) {
                end++;
            }
            out.putShort((short) (end - start)).putChar(cells[start]);
            start = end;
        }
        return Arrays.copyOf(out.array(), out.position());
    }
}
