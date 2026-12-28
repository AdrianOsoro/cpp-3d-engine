package dev.mcworld.bridge;

import java.io.ByteArrayOutputStream;
import java.io.DataOutputStream;
import java.io.IOException;
import java.io.UncheckedIOException;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.regex.Pattern;

/** What a block holds besides its state, as in PROTOCOL.md: a sign's words, a banner's patterns or a lectern's book. */
sealed interface Extra {
    int COLOURS = 16;
    int MAX_ITEMS = 512;
    int LINES = 4;
    int MAX_LINE_BYTES = 64;
    int MAX_LAYERS = 6;
    int MAX_LAYER_NAME_BYTES = 32;
    int MAX_TITLE_BYTES = 32;
    int MAX_PAGES = 16;
    int MAX_PAGE_BYTES = 512;
    Pattern CONTROL = Pattern.compile("[\\x00-\\x1f\\x7f]");
    Pattern CONTROL_IN_PAGE = Pattern.compile("[\\x00-\\x09\\x0b-\\x1f\\x7f]");
    Pattern NAME = Pattern.compile("[a-z_]+");

    /** Only in answers: there is no sign, banner or lectern here. */
    record Nothing() implements Extra {}

    record Side(int colour, boolean glowing, List<String> lines) {}

    record SignText(Side front, Side back) implements Extra {}

    record Layer(String shape, int colour) {}

    record Cloth(List<Layer> layers) implements Extra {}

    /** No pages means no book. */
    record Book(String title, String author, List<String> pages) implements Extra {}

    record Place(int x, int y, int z) {
        static Place read(ByteBuffer in) {
            return new Place(in.getInt(), in.getInt(), in.getInt());
        }
    }

    record Placed(Place place, Extra extra) {}

    static List<Placed> readAll(ByteBuffer in) {
        int count = readCount(in);
        List<Placed> all = new ArrayList<>(count);
        for (int i = 0; i < count; i++) {
            all.add(new Placed(Place.read(in), read(in)));
        }
        return all;
    }

    static int readCount(ByteBuffer in) {
        int count = Short.toUnsignedInt(in.getShort());
        if (count > MAX_ITEMS) {
            throw new Protocol.MalformedPayload(count + " places in one message; the limit is " + MAX_ITEMS);
        }
        return count;
    }

    static Extra read(ByteBuffer in) {
        int kind = in.get();
        return switch (kind) {
            case 1 -> new SignText(readSide(in), readSide(in));
            case 2 -> {
                int count = limited(in.get(), MAX_LAYERS, "patterns");
                List<Layer> layers = new ArrayList<>(count);
                for (int i = 0; i < count; i++) {
                    String shape = text(in, MAX_LAYER_NAME_BYTES, CONTROL);
                    if (!NAME.matcher(shape).matches()) {
                        throw new Protocol.MalformedPayload("not the name of a pattern: " + shape);
                    }
                    layers.add(new Layer(shape, colour(in)));
                }
                yield new Cloth(layers);
            }
            case 3 -> {
                String title = text(in, MAX_TITLE_BYTES, CONTROL);
                String author = text(in, MAX_TITLE_BYTES, CONTROL);
                int count = limited(in.get(), MAX_PAGES, "pages");
                List<String> pages = new ArrayList<>(count);
                for (int i = 0; i < count; i++) {
                    pages.add(text(in, MAX_PAGE_BYTES, CONTROL_IN_PAGE));
                }
                yield new Book(title, author, pages);
            }
            default -> throw new Protocol.MalformedPayload("unknown kind of extra: " + kind);
        };
    }

    private static Side readSide(ByteBuffer in) {
        int colour = colour(in);
        boolean glowing = in.get() != 0;
        List<String> lines = new ArrayList<>(LINES);
        for (int i = 0; i < LINES; i++) {
            lines.add(text(in, MAX_LINE_BYTES, CONTROL));
        }
        return new Side(colour, glowing, lines);
    }

    private static int colour(ByteBuffer in) {
        return limited(in.get(), COLOURS - 1, "as a colour");
    }

    private static int limited(byte value, int most, String what) {
        int number = Byte.toUnsignedInt(value);
        if (number > most) {
            throw new Protocol.MalformedPayload(number + " " + what + "; the limit is " + most);
        }
        return number;
    }

    private static String text(ByteBuffer in, int mostBytes, Pattern refused) {
        String text = Protocol.readString(in);
        if (text.getBytes(StandardCharsets.UTF_8).length > mostBytes || refused.matcher(text).find()) {
            throw new Protocol.MalformedPayload("text is longer than " + mostBytes + " bytes or has a control character");
        }
        return text;
    }

    static byte[] writeAll(List<Placed> all) {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        try (DataOutputStream out = new DataOutputStream(bytes)) {
            out.writeShort(all.size());
            for (Placed placed : all) {
                out.writeInt(placed.place().x());
                out.writeInt(placed.place().y());
                out.writeInt(placed.place().z());
                write(out, placed.extra());
            }
        } catch (IOException impossible) {
            throw new UncheckedIOException(impossible); // Nothing is written to but memory.
        }
        return bytes.toByteArray();
    }

    private static void write(DataOutputStream out, Extra extra) throws IOException {
        switch (extra) {
            case Nothing nothing -> out.writeByte(0);
            case SignText sign -> {
                out.writeByte(1);
                for (Side side : List.of(sign.front(), sign.back())) {
                    out.writeByte(side.colour());
                    out.writeBoolean(side.glowing());
                    for (String line : side.lines()) {
                        write(out, line);
                    }
                }
            }
            case Cloth cloth -> {
                out.writeByte(2);
                out.writeByte(cloth.layers().size());
                for (Layer layer : cloth.layers()) {
                    write(out, layer.shape());
                    out.writeByte(layer.colour());
                }
            }
            case Book book -> {
                out.writeByte(3);
                write(out, book.title());
                write(out, book.author());
                out.writeByte(book.pages().size());
                for (String page : book.pages()) {
                    write(out, page);
                }
            }
        }
    }

    private static void write(DataOutputStream out, String text) throws IOException {
        byte[] bytes = text.getBytes(StandardCharsets.UTF_8);
        out.writeShort(bytes.length);
        out.write(bytes);
    }
}
