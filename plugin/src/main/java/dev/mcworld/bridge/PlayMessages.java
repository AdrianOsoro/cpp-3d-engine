package dev.mcworld.bridge;

import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.List;
import java.util.regex.Pattern;

/** Decodes and checks the messages about players, 0x30 to 0x3f. Knows nothing about Paper, so it can be tested alone. */
final class PlayMessages {
    static final int MAX_TEXT = 512;
    static final int MAX_CHOICES = 54;
    static final int MAX_COUNT = 64;
    static final int MAX_BOX = 32768;
    static final int MAX_BOX_NAMES = 16;
    static final int MAX_MATCHES = 256;
    static final float MAX_HANDLE = 8;
    private static final Pattern NAME = Pattern.compile("[A-Za-z0-9_.*-]{1,40}");
    private static final Pattern KEY = Pattern.compile("[a-z0-9_.:/-]{1,80}");

    enum Where { CHAT, ACTION_BAR, TITLE, SOUND }

    record Seating(String player, int thing, LifeMessages.Place refuge) {}

    record Standing(String player, LifeMessages.Place to, float yaw) {}

    record Words(String player, Where where, String text) {}

    record Choice(String item, String name, String note) {}

    record Menu(String player, int number, String title, List<Choice> choices) {}

    record Exchange(String player, boolean gives, String item, int count, String label, String tag) {}

    record Handle(int id, LifeMessages.Place at, float width, float height) {}

    record Box(LifeMessages.Column lowest, LifeMessages.Column highest, List<String> names) {}

    record Door(LifeMessages.Column at, boolean open) {}

    /** What a player did. Every kind has the same fields; those that do not apply are 0 or empty. */
    record Event(int kind, String player, int thing, int flags, int x, int y, int z, String text) {
        byte[] encode() {
            byte[] name = cut(player), words = cut(text);
            return ByteBuffer.allocate(1 + 2 + name.length + 4 + 1 + 12 + 2 + words.length).put((byte) kind)
                    .putShort((short) name.length).put(name).putInt(thing).put((byte) flags).putInt(x).putInt(y).putInt(z)
                    .putShort((short) words.length).put(words).array();
        }

        private static byte[] cut(String text) {
            // Cut by characters first, so that none is split; four bytes is the most one can take.
            String shorter = text.length() > MAX_TEXT / 4 ? text.substring(0, MAX_TEXT / 4) : text;
            return shorter.getBytes(StandardCharsets.UTF_8);
        }
    }

    static final int JOINED = 1;
    static final int LEFT = 2;
    static final int CLICKED_THING = 3;
    static final int CLICKED_BLOCK = 4;
    static final int CLICKED_AIR = 5;
    static final int WANTS_OUT = 6;
    static final int PICKED = 7;
    static final int CLOSED = 8;
    static final int COMMAND = 9;
    static final int SENT = 10;
    static final int CAUGHT = 11;
    static final int USED = 12;

    static final int LEFT_BUTTON = 1;
    static final int SNEAKING = 2;

    private PlayMessages() {}

    static List<Seating> readSeatings(ByteBuffer in) {
        return LifeMessages.readItems(in, item -> new Seating(readName(item), item.getInt(), LifeMessages.readPlace(item)));
    }

    static List<Standing> readStandings(ByteBuffer in) {
        return LifeMessages.readItems(in,
                item -> new Standing(readName(item), LifeMessages.readPlace(item), LifeMessages.readFinite(item)));
    }

    static List<Words> readWords(ByteBuffer in) {
        return LifeMessages.readItems(in, item -> {
            String player = readName(item);
            int where = Byte.toUnsignedInt(item.get());
            if (where >= Where.values().length) {
                throw new Protocol.MalformedPayload("unknown place for words: " + where);
            }
            Where place = Where.values()[where];
            String text = readText(item);
            if (place == Where.SOUND) {
                requireKey(text);
            }
            return new Words(player, place, text);
        });
    }

    static Menu readMenu(ByteBuffer in) {
        String player = readName(in);
        int number = in.getInt();
        String title = readText(in);
        List<Choice> choices = LifeMessages.readItems(in, item -> new Choice(requireKey(readText(item)), readText(item), readText(item)));
        if (choices.isEmpty() || choices.size() > MAX_CHOICES) {
            throw new Protocol.MalformedPayload("a menu has 1 to " + MAX_CHOICES + " choices, not " + choices.size());
        }
        return new Menu(player, number, title, choices);
    }

    static List<Exchange> readExchanges(ByteBuffer in) {
        return LifeMessages.readItems(in, item -> {
            Exchange one = new Exchange(readName(item), readFlag(item), requireKey(readText(item)),
                    Byte.toUnsignedInt(item.get()), readText(item), readText(item));
            if (one.count() == 0 || one.count() > MAX_COUNT) {
                throw new Protocol.MalformedPayload("1 to " + MAX_COUNT + " items change hands, not " + one.count());
            }
            return one;
        });
    }

    static List<Handle> readHandles(ByteBuffer in) {
        return LifeMessages.readItems(in, item -> {
            Handle handle = new Handle(item.getInt(), LifeMessages.readPlace(item), LifeMessages.readFinite(item),
                    LifeMessages.readFinite(item));
            for (float size : new float[] {handle.width(), handle.height()}) {
                if (size <= 0 || size > MAX_HANDLE) {
                    throw new Protocol.MalformedPayload("a handle is above 0 and at most " + MAX_HANDLE + " blocks, not " + size);
                }
            }
            return handle;
        });
    }

    static Box readBox(ByteBuffer in) {
        LifeMessages.Column lowest = readBlock(in), highest = readBlock(in);
        List<String> names = LifeMessages.readItems(in, item -> requireKey(readText(item)));
        if (lowest.x() > highest.x() || lowest.y() > highest.y() || lowest.z() > highest.z()) {
            throw new Protocol.MalformedPayload("the box is inside out");
        }
        // As longs: three sides of an int each would overflow.
        long x = 1L + highest.x() - lowest.x(), y = 1L + highest.y() - lowest.y(), z = 1L + highest.z() - lowest.z();
        if (x > MAX_BOX || y > MAX_BOX || z > MAX_BOX || x * y > MAX_BOX || x * y * z > MAX_BOX) {
            throw new Protocol.MalformedPayload("a box has at most " + MAX_BOX + " blocks");
        }
        if (names.isEmpty() || names.size() > MAX_BOX_NAMES) {
            throw new Protocol.MalformedPayload("look for 1 to " + MAX_BOX_NAMES + " kinds of block");
        }
        return new Box(lowest, highest, names);
    }

    static List<Door> readDoors(ByteBuffer in) {
        return LifeMessages.readItems(in, item -> new Door(readBlock(item), readFlag(item)));
    }

    static Standing readJourney(ByteBuffer in) {
        Standing journey = new Standing(readName(in), LifeMessages.readPlace(in), LifeMessages.readFinite(in));
        Protocol.requireEnd(in);
        return journey;
    }

    private static LifeMessages.Column readBlock(ByteBuffer in) {
        LifeMessages.Column at = new LifeMessages.Column(in.getInt(), in.getInt(), in.getInt());
        LifeMessages.requireHorizontal(at.x(), at.z());
        return at;
    }

    private static boolean readFlag(ByteBuffer in) {
        int flag = in.get();
        if (flag != 0 && flag != 1) {
            throw new Protocol.MalformedPayload("yes is 1 and no is 0, not " + flag);
        }
        return flag == 1;
    }

    private static String readName(ByteBuffer in) {
        String name = Protocol.readString(in);
        if (!NAME.matcher(name).matches()) {
            throw new Protocol.MalformedPayload("not the name of a player");
        }
        return name;
    }

    private static String readText(ByteBuffer in) {
        String text = Protocol.readString(in);
        if (text.length() > MAX_TEXT) {
            throw new Protocol.MalformedPayload("a text has at most " + MAX_TEXT + " characters");
        }
        return text;
    }

    private static String requireKey(String text) {
        if (!KEY.matcher(text).matches()) {
            throw new Protocol.MalformedPayload("not a name of the game's: " + text);
        }
        return text;
    }
}
