package dev.mcworld.bridge;

import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.List;
import java.util.function.Function;

/** Decodes and checks the messages about sound, sight, weather and light. Knows nothing about Paper. */
final class AirMessages {
    static final int MAX_ITEMS = 1024;
    static final float MAX_VOLUME = 16; // heard 256 blocks away
    static final float MIN_PITCH = 0.5f; // the game's own limits
    static final float MAX_PITCH = 2;
    static final int MAX_PARTICLES = 500;
    static final float MAX_SPREAD = 32;
    static final float MAX_CLOCK_RATE = 100;
    static final int CATEGORIES = 10;
    static final int WEATHERS = 3;
    static final int BURST_SHAPES = 5;
    static final int MAX_QUESTIONS = 32;
    static final int MAX_FOUND = 8192;
    private static final double MAX_HORIZONTAL = 29_999_000;

    record Place(double x, double y, double z) {}

    /** Follows a moving thing if `follows` is not 0. */
    record Sound(String name, int category, float volume, float pitch, Place at, int follows) {}

    record Sounds(String player, List<Sound> sounds) {}

    record Particles(String type, int count, Place at, float[] spread, float speed, int colour, float size) {}

    record ParticleShow(String player, List<Particles> particles) {}

    /** A time below 0 leaves the time as it is. */
    record Sky(long time, float rate) {}

    record Weather(String player, int kind) {}

    record Burst(Place at, int shape, int colour, int fade, boolean flicker, boolean trail) {}

    /** Which of the blocks with a name are meant. */
    enum Where {
        ANYWHERE,
        /** Air above. */
        OPEN_ABOVE,
        /** The same block above and below, and air on a side: the outside of falling water. */
        SHEET,
        /** Air below. */
        OPEN_BELOW,
        /** A roof above, and something on each of the four sides. */
        IN_ROOM
    }

    record Wanted(List<String> names, Where where, int most) {}

    record Search(int chunkX, int chunkZ, List<Wanted> wanted) {}

    record Cell(int x, int y, int z) {}

    /** An empty block name shows what is really there. */
    record ShownBlocks(String player, String block, List<Cell> cells) {}

    record Shine(boolean on, List<Integer> ids) {}

    private AirMessages() {}

    static Sounds readSounds(ByteBuffer in) {
        return new Sounds(Protocol.readString(in), readItems(in, item -> {
            Sound sound = new Sound(Protocol.readString(item), Byte.toUnsignedInt(item.get()), item.getFloat(),
                    item.getFloat(), readPlace(item), item.getInt());
            require(sound.category() < CATEGORIES, "unknown sound category");
            require(sound.volume() > 0 && sound.volume() <= MAX_VOLUME, "a volume is above 0 and at most " + MAX_VOLUME);
            require(sound.pitch() >= MIN_PITCH && sound.pitch() <= MAX_PITCH, "a pitch is from 0.5 to 2");
            return sound;
        }));
    }

    static ParticleShow readParticles(ByteBuffer in) {
        return new ParticleShow(Protocol.readString(in), readItems(in, item -> {
            Particles one = new Particles(Protocol.readString(item), Short.toUnsignedInt(item.getShort()), readPlace(item),
                    new float[] {item.getFloat(), item.getFloat(), item.getFloat()}, item.getFloat(), item.getInt(),
                    item.getFloat());
            require(one.count() <= MAX_PARTICLES, "at most " + MAX_PARTICLES + " particles at one place");
            for (float spread : one.spread()) {
                require(Math.abs(spread) <= MAX_SPREAD, "particles spread at most " + MAX_SPREAD + " blocks");
            }
            require(one.speed() >= 0 && one.speed() <= 10, "a particle's speed is from 0 to 10");
            require(one.size() >= 0.01f && one.size() <= 4, "a particle's size is from 0.01 to 4");
            return one;
        }));
    }

    static Sky readSky(ByteBuffer in) {
        Sky sky = new Sky(in.getLong(), in.getFloat());
        Protocol.requireEnd(in);
        require(sky.rate() > 0 && sky.rate() <= MAX_CLOCK_RATE, "the clock's rate is above 0 and at most " + MAX_CLOCK_RATE);
        return sky;
    }

    static List<Weather> readWeather(ByteBuffer in) {
        return readItems(in, item -> {
            Weather one = new Weather(Protocol.readString(item), Byte.toUnsignedInt(item.get()));
            require(one.kind() < WEATHERS, "unknown weather");
            return one;
        });
    }

    static List<Burst> readBursts(ByteBuffer in) {
        return readItems(in, item -> {
            Place at = readPlace(item);
            int shape = Byte.toUnsignedInt(item.get());
            int colour = item.getInt();
            int fade = item.getInt();
            int flags = Byte.toUnsignedInt(item.get());
            require(shape < BURST_SHAPES, "unknown shape of fireworks");
            require(flags < 4, "unknown flags for fireworks");
            return new Burst(at, shape, colour & 0xffffff, fade & 0xffffff, (flags & 1) != 0, (flags & 2) != 0);
        });
    }

    static List<Place> readPlaces(ByteBuffer in) {
        return readItems(in, AirMessages::readPlace);
    }

    static Search readSearch(ByteBuffer in) {
        int chunkX = in.getInt();
        int chunkZ = in.getInt();
        requireHorizontal(chunkX * 16.0, chunkZ * 16.0);
        int count = Byte.toUnsignedInt(in.get());
        require(count >= 1 && count <= MAX_QUESTIONS, "1 to " + MAX_QUESTIONS + " kinds of block in one search");
        List<Wanted> wanted = new ArrayList<>();
        int found = 0;
        for (int i = 0; i < count; i++) {
            List<String> names = List.of(Protocol.readString(in).split("\\|", -1));
            int where = Byte.toUnsignedInt(in.get());
            int most = Short.toUnsignedInt(in.getShort());
            require(where < Where.values().length, "unknown place to look: " + where);
            require(names.stream().noneMatch(name -> name.isEmpty() || name.equals("*")), "a block name is empty");
            found += most;
            wanted.add(new Wanted(names, Where.values()[where], most));
        }
        require(found <= MAX_FOUND, "at most " + MAX_FOUND + " blocks in one search");
        Protocol.requireEnd(in);
        return new Search(chunkX, chunkZ, wanted);
    }

    /** "*_leaves" means every name that ends so. */
    static boolean matches(String pattern, String name) {
        return pattern.startsWith("*") ? name.endsWith(pattern.substring(1)) : name.equals(pattern);
    }

    static ShownBlocks readShownBlocks(ByteBuffer in) {
        return new ShownBlocks(Protocol.readString(in), Protocol.readString(in), readItems(in, item -> {
            Cell cell = new Cell(item.getInt(), item.getInt(), item.getInt());
            requireHorizontal(cell.x(), cell.z());
            return cell;
        }));
    }

    static Shine readShine(ByteBuffer in) {
        int on = Byte.toUnsignedInt(in.get());
        require(on < 2, "lamps are on (1) or off (0)");
        return new Shine(on == 1, readItems(in, ByteBuffer::getInt));
    }

    private static <T> List<T> readItems(ByteBuffer in, Function<ByteBuffer, T> read) {
        int count = Short.toUnsignedInt(in.getShort());
        require(count <= MAX_ITEMS, "at most " + MAX_ITEMS + " in one message");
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
        require(Math.abs(place.y()) <= 4096, "a height is out of reach");
        return place;
    }

    private static void requireHorizontal(double x, double z) {
        require(Math.abs(x) <= MAX_HORIZONTAL && Math.abs(z) <= MAX_HORIZONTAL, "a place is outside the world");
    }

    /** Conditions are written so that a number that is none fails them. */
    private static void require(boolean condition, String otherwise) {
        if (!condition) {
            throw new Protocol.MalformedPayload(otherwise);
        }
    }
}
