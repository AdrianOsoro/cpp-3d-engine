package dev.mcworld.bridge;

import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.function.Function;

/** Decodes and checks the messages about moving things. Knows nothing about Paper, so it can be tested alone. */
final class LifeMessages {
    static final int MAX_PARTS = 64;
    static final int MAX_ITEMS = 1024;
    /** Part offsets and sizes, in blocks. The client stops drawing a display that reaches further than this anyway. */
    static final float MAX_PART_REACH = 32;
    static final int MAX_TICKS = 59; // what a display's teleport duration allows
    static final int MAX_GROUND_REACH = 64;
    static final double MAX_HORIZONTAL = 29_999_000;
    static final double MAX_SPEED = 4;

    /** How much of its own mind a mob keeps. */
    enum Mind {
        /** A puppet: it only goes where MOVE puts it. */
        NONE,
        /** It looks around and swims, but only walks where WALK_MOBS sends it. */
        LIMITED,
        /** It behaves as in the ordinary game. */
        FULL
    }

    record Part(String block, boolean shines, float[] offset, float[] size, float[] rotation) {
        /** A part looks as large as its two longer sides make it. */
        double apparentSize() {
            float[] sides = size.clone();
            Arrays.sort(sides);
            return Math.sqrt((double) sides[1] * sides[2]);
        }
    }

    record Model(int index, List<Part> parts) {
        /**
         * How far away a part is still drawn, in blocks: small ones vanish first, but the largest of a small model stay.
         * src/life/vehicles.cpp has the same rule.
         */
        double seenFrom(Part part) {
            double largest = parts.stream().mapToDouble(Part::apparentSize).max().orElse(1);
            double size = part.apparentSize();
            return Math.clamp(Math.max(size * 150, size / largest * 110), 32, 128);
        }
    }

    record Place(double x, double y, double z) {}

    record NewModel(int id, int model, Place at, float yaw, float pitch) {}

    record Step(int id, Place to, float yaw, float pitch) {}

    record Moves(int ticks, List<Step> steps) {}

    record NewMob(int id, String type, Mind mind, Map<String, String> options, Place at, float yaw) {}

    record Walk(int id, Place to, float speed) {}

    record Column(int x, int y, int z) {}

    record GroundQuestions(int reach, List<Column> columns) {}

    private static final Set<String> OPTIONS = Set.of("variant", "profession", "scale", "baby", "name", "hand", "offhand",
            "head", "chest", "legs", "feet", "ride");

    private LifeMessages() {}

    static Model readModel(ByteBuffer in) {
        int index = Short.toUnsignedInt(in.getShort());
        int count = Byte.toUnsignedInt(in.get());
        if (count == 0 || count > MAX_PARTS) {
            throw new Protocol.MalformedPayload("a model has 1 to " + MAX_PARTS + " parts, not " + count);
        }
        List<Part> parts = new ArrayList<>(count);
        for (int i = 0; i < count; i++) {
            String name = Protocol.readString(in);
            boolean shines = name.endsWith("*");
            String block = shines ? name.substring(0, name.length() - 1) : name;
            float[] offset = readFloats(in, 3);
            float[] size = readFloats(in, 3);
            float[] rotation = readFloats(in, 4);
            for (int axis = 0; axis < 3; axis++) {
                if (Math.abs(offset[axis]) > MAX_PART_REACH || size[axis] <= 0 || size[axis] > MAX_PART_REACH) {
                    throw new Protocol.MalformedPayload("part " + i + " is larger or further out than " + MAX_PART_REACH);
                }
            }
            double length = 0;
            for (float value : rotation) {
                length += value * value;
            }
            if (Math.abs(length - 1) > 0.01) {
                throw new Protocol.MalformedPayload("the rotation of part " + i + " is not a unit quaternion");
            }
            parts.add(new Part(block, shines, offset, size, rotation));
        }
        Protocol.requireEnd(in);
        return new Model(index, parts);
    }

    static List<NewModel> readNewModels(ByteBuffer in) {
        return readItems(in, item -> new NewModel(item.getInt(), Short.toUnsignedInt(item.getShort()), readPlace(item),
                readFinite(item), readFinite(item)));
    }

    static Moves readMoves(ByteBuffer in) {
        int ticks = Byte.toUnsignedInt(in.get());
        if (ticks > MAX_TICKS) {
            throw new Protocol.MalformedPayload("a move may take at most " + MAX_TICKS + " ticks, not " + ticks);
        }
        return new Moves(ticks,
                readItems(in, item -> new Step(item.getInt(), readPlace(item), readFinite(item), readFinite(item))));
    }

    static List<NewMob> readNewMobs(ByteBuffer in) {
        return readItems(in, item -> {
            int id = item.getInt();
            String type = Protocol.readString(item);
            int mind = Byte.toUnsignedInt(item.get());
            if (mind >= Mind.values().length) {
                throw new Protocol.MalformedPayload("unknown mind " + mind);
            }
            Map<String, String> options = readOptions(Protocol.readString(item));
            return new NewMob(id, type, Mind.values()[mind], options, readPlace(item), readFinite(item));
        });
    }

    /** "variant=red;scale=0.8" */
    static Map<String, String> readOptions(String text) {
        Map<String, String> options = new HashMap<>();
        if (text.isEmpty()) {
            return options;
        }
        for (String pair : text.split(";", -1)) {
            int equals = pair.indexOf('=');
            String key = equals < 0 ? pair : pair.substring(0, equals);
            if (equals < 0 || !OPTIONS.contains(key)) {
                throw new Protocol.MalformedPayload("unknown option: " + pair);
            }
            if (options.put(key, pair.substring(equals + 1)) != null) {
                throw new Protocol.MalformedPayload("option given twice: " + key);
            }
        }
        return options;
    }

    static List<Walk> readWalks(ByteBuffer in) {
        return readItems(in, item -> {
            Walk walk = new Walk(item.getInt(), readPlace(item), readFinite(item));
            if (walk.speed() <= 0 || walk.speed() > MAX_SPEED) {
                throw new Protocol.MalformedPayload("a walking speed is above 0 and at most " + MAX_SPEED);
            }
            return walk;
        });
    }

    static List<Integer> readIds(ByteBuffer in) {
        return readItems(in, ByteBuffer::getInt);
    }

    static GroundQuestions readGroundQuestions(ByteBuffer in) {
        int reach = Byte.toUnsignedInt(in.get());
        if (reach > MAX_GROUND_REACH) {
            throw new Protocol.MalformedPayload("the reach is at most " + MAX_GROUND_REACH + ", not " + reach);
        }
        return new GroundQuestions(reach, readItems(in, item -> {
            Column column = new Column(item.getInt(), item.getInt(), item.getInt());
            requireHorizontal(column.x(), column.z());
            return column;
        }));
    }

    private static <T> List<T> readItems(ByteBuffer in, Function<ByteBuffer, T> read) {
        int count = Short.toUnsignedInt(in.getShort());
        if (count > MAX_ITEMS) {
            throw new Protocol.MalformedPayload("at most " + MAX_ITEMS + " in one message, not " + count);
        }
        List<T> items = new ArrayList<>(count);
        for (int i = 0; i < count; i++) {
            items.add(read.apply(in));
        }
        Protocol.requireEnd(in);
        return items;
    }

    private static Place readPlace(ByteBuffer in) {
        Place place = new Place(in.getDouble(), in.getDouble(), in.getDouble());
        requireHorizontal(place.x(), place.z());
        if (!Double.isFinite(place.y())) {
            throw new Protocol.MalformedPayload("a height is not a number");
        }
        return place;
    }

    private static void requireHorizontal(double x, double z) {
        // Written so that NaN fails too.
        if (!(Math.abs(x) <= MAX_HORIZONTAL && Math.abs(z) <= MAX_HORIZONTAL)) {
            throw new Protocol.MalformedPayload("the place " + x + ", " + z + " is outside the world");
        }
    }

    private static float readFinite(ByteBuffer in) {
        float value = in.getFloat();
        if (!Float.isFinite(value)) {
            throw new Protocol.MalformedPayload("a number is not finite");
        }
        return value;
    }

    private static float[] readFloats(ByteBuffer in, int count) {
        float[] values = new float[count];
        for (int i = 0; i < count; i++) {
            values[i] = readFinite(in);
        }
        return values;
    }
}
