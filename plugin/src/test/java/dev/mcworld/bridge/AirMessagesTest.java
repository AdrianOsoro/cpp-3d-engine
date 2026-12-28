package dev.mcworld.bridge;

import static org.junit.jupiter.api.Assertions.assertArrayEquals;
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.nio.BufferUnderflowException;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.List;
import java.util.function.Consumer;
import org.junit.jupiter.api.Test;

class AirMessagesTest {
    private static ByteBuffer write(Consumer<ByteBuffer> writer) {
        ByteBuffer out = ByteBuffer.allocate(65536);
        writer.accept(out);
        return out.flip();
    }

    private static void string(ByteBuffer out, String text) {
        byte[] bytes = text.getBytes(StandardCharsets.UTF_8);
        out.putShort((short) bytes.length).put(bytes);
    }

    private static void refuses(Consumer<ByteBuffer> reader, Consumer<ByteBuffer> writer) {
        assertThrows(Protocol.MalformedPayload.class, () -> reader.accept(write(writer)));
    }

    private static void sound(ByteBuffer out, int category, float volume, float pitch, double x) {
        string(out, "Ann");
        out.putShort((short) 1);
        string(out, "minecraft:block.bell.use");
        out.put((byte) category).putFloat(volume).putFloat(pitch).putDouble(x).putDouble(70).putDouble(-3).putInt(9);
    }

    @Test
    void readsSounds() {
        assertEquals(new AirMessages.Sounds("Ann", List.of(new AirMessages.Sound("minecraft:block.bell.use", 8, 0.5f, 1.5f,
                new AirMessages.Place(2.5, 70, -3), 9))),
                AirMessages.readSounds(write(out -> sound(out, 8, 0.5f, 1.5f, 2.5))));
    }

    @Test
    void refusesSoundsThatCannotBePlayed() {
        refuses(AirMessages::readSounds, out -> sound(out, 10, 1, 1, 0));
        for (float volume : new float[] {0, -1, 17, Float.NaN}) {
            refuses(AirMessages::readSounds, out -> sound(out, 8, volume, 1, 0));
        }
        for (float pitch : new float[] {0.4f, 2.1f, Float.NaN}) {
            refuses(AirMessages::readSounds, out -> sound(out, 8, 1, pitch, 0));
        }
        for (double x : new double[] {4e7, Double.NaN, Double.POSITIVE_INFINITY}) {
            refuses(AirMessages::readSounds, out -> sound(out, 8, 1, 1, x));
        }
        assertThrows(BufferUnderflowException.class, () -> AirMessages.readSounds(write(out -> string(out, "Ann"))));
    }

    private static void particles(ByteBuffer out, int count, float spread, float speed, float size) {
        string(out, "Ann");
        out.putShort((short) 1);
        string(out, "minecraft:dust");
        out.putShort((short) count).putDouble(1).putDouble(2).putDouble(3).putFloat(spread).putFloat(0).putFloat(0)
                .putFloat(speed).putInt(0xff102030).putFloat(size);
    }

    @Test
    void readsParticlesAndTheirLimits() {
        AirMessages.Particles one = AirMessages.readParticles(write(out -> particles(out, 20, 1.5f, 0.1f, 2)))
                .particles().getFirst();
        assertEquals("minecraft:dust", one.type());
        assertEquals(20, one.count());
        assertArrayEquals(new float[] {1.5f, 0, 0}, one.spread());
        assertEquals(0xff102030, one.colour());
        refuses(AirMessages::readParticles, out -> particles(out, 501, 1, 0, 1));
        refuses(AirMessages::readParticles, out -> particles(out, 1, 33, 0, 1));
        refuses(AirMessages::readParticles, out -> particles(out, 1, Float.NaN, 0, 1));
        refuses(AirMessages::readParticles, out -> particles(out, 1, 1, -1, 1));
        refuses(AirMessages::readParticles, out -> particles(out, 1, 1, 0, 0));
    }

    @Test
    void readsTheSkyAndTheWeather() {
        assertEquals(new AirMessages.Sky(-1, 0.5f), AirMessages.readSky(write(out -> out.putLong(-1).putFloat(0.5f))));
        for (float rate : new float[] {0, -1, 101, Float.NaN}) {
            refuses(AirMessages::readSky, out -> out.putLong(0).putFloat(rate));
        }
        assertEquals(List.of(new AirMessages.Weather("Ann", 2)), AirMessages.readWeather(write(out -> {
            out.putShort((short) 1);
            string(out, "Ann");
            out.put((byte) 2);
        })));
        refuses(AirMessages::readWeather, out -> {
            out.putShort((short) 1);
            string(out, "Ann");
            out.put((byte) 3);
        });
    }

    @Test
    void readsFireworks() {
        assertEquals(List.of(new AirMessages.Burst(new AirMessages.Place(1, 90, 2), 1, 0xff0000, 0x00ff00, true, false)),
                AirMessages.readBursts(write(out -> out.putShort((short) 1).putDouble(1).putDouble(90).putDouble(2)
                        .put((byte) 1).putInt(0xff0000).putInt(0x00ff00).put((byte) 1))));
        refuses(AirMessages::readBursts, out -> out.putShort((short) 1).putDouble(1).putDouble(90).putDouble(2)
                .put((byte) 5).putInt(0).putInt(0).put((byte) 0));
    }

    private static void search(ByteBuffer out, int questions, String names, int where, int most) {
        out.putInt(-3).putInt(4).put((byte) questions);
        for (int i = 0; i < questions; i++) {
            string(out, names);
            out.put((byte) where).putShort((short) most);
        }
    }

    @Test
    void readsWhichBlocksToLookFor() {
        assertEquals(new AirMessages.Search(-3, 4, List.of(new AirMessages.Wanted(List.of("bell", "*_leaves"),
                AirMessages.Where.IN_ROOM, 16))), AirMessages.readSearch(write(out -> search(out, 1, "bell|*_leaves", 4, 16))));
        refuses(AirMessages::readSearch, out -> search(out, 0, "bell", 0, 1));
        refuses(AirMessages::readSearch, out -> search(out, 1, "bell", 5, 1));
        refuses(AirMessages::readSearch, out -> search(out, 1, "bell|", 0, 1));
        refuses(AirMessages::readSearch, out -> search(out, 2, "bell", 0, 5000));
        assertTrue(AirMessages.matches("*_leaves", "oak_leaves"));
        assertTrue(AirMessages.matches("bell", "bell"));
        assertFalse(AirMessages.matches("bell", "bluebell"));
    }

    @Test
    void readsBlocksToShowAndLampsToLight() {
        assertEquals(new AirMessages.ShownBlocks("Ann", "", List.of(new AirMessages.Cell(1, 64, -2))),
                AirMessages.readShownBlocks(write(out -> {
                    string(out, "Ann");
                    string(out, "");
                    out.putShort((short) 1).putInt(1).putInt(64).putInt(-2);
                })));
        assertEquals(new AirMessages.Shine(true, List.of(7)),
                AirMessages.readShine(write(out -> out.put((byte) 1).putShort((short) 1).putInt(7))));
        refuses(AirMessages::readShine, out -> out.put((byte) 2).putShort((short) 0));
    }
}
