package dev.mcworld.bridge;

import static org.junit.jupiter.api.Assertions.assertArrayEquals;
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertThrows;

import java.nio.BufferUnderflowException;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.List;
import java.util.Map;
import java.util.function.Consumer;
import org.junit.jupiter.api.Test;

class LifeMessagesTest {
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

    private static void part(ByteBuffer out, float offset, float size, float turn) {
        string(out, "minecraft:stone");
        out.putFloat(offset).putFloat(0).putFloat(0);
        out.putFloat(size).putFloat(1).putFloat(1);
        out.putFloat(0).putFloat(0).putFloat(0).putFloat(turn);
    }

    @Test
    void readsAModel() {
        LifeMessages.Model model = LifeMessages.readModel(write(out -> {
            out.putShort((short) 7).put((byte) 1);
            part(out, -1.5f, 2, 1);
        }));
        assertEquals(7, model.index());
        assertEquals("minecraft:stone", model.parts().getFirst().block());
        assertArrayEquals(new float[] {-1.5f, 0, 0}, model.parts().getFirst().offset());
        assertArrayEquals(new float[] {2, 1, 1}, model.parts().getFirst().size());
    }

    @Test
    void readsGesturesItemsAndEffects() {
        assertEquals(List.of(new LifeMessages.Act(5, LifeMessages.Gesture.CROUCH)),
                LifeMessages.readActs(write(out -> out.putShort((short) 1).putInt(5).put((byte) 3))));
        refuses(LifeMessages::readActs, out -> out.putShort((short) 1).putInt(5).put((byte) 9));

        Consumer<ByteBuffer> place = out -> out.putDouble(1.5).putDouble(65).putDouble(-2);
        LifeMessages.NewItem item = LifeMessages.readNewItems(write(out -> {
            out.putShort((short) 1).putInt(6);
            string(out, "minecraft:bread");
            place.accept(out);
            out.putFloat(10).putFloat(90).putFloat(0.5f);
        })).getFirst();
        assertEquals(new LifeMessages.NewItem(6, "minecraft:bread", new LifeMessages.Place(1.5, 65, -2), 10, 90, 0.5f), item);
        refuses(LifeMessages::readNewItems, out -> {
            out.putShort((short) 1).putInt(6);
            string(out, "minecraft:bread");
            place.accept(out);
            out.putFloat(10).putFloat(90).putFloat(0);
        });

        assertEquals(LifeMessages.EffectKind.MUSIC, LifeMessages.readEffects(write(out -> {
            out.putShort((short) 1).put((byte) 3);
            place.accept(out);
            out.putFloat(1);
        })).getFirst().kind());
        refuses(LifeMessages::readEffects, out -> {
            out.putShort((short) 1).put((byte) 3);
            place.accept(out);
            out.putFloat(3);
        });
    }

    @Test
    void refusesModelsThatCannotBeRight() {
        refuses(LifeMessages::readModel, out -> out.putShort((short) 7).put((byte) 0));
        refuses(LifeMessages::readModel, out -> out.putShort((short) 7).put((byte) (LifeMessages.MAX_PARTS + 1)));
        for (float[] bad : new float[][] {{33, 1, 1}, {0, 0, 1}, {0, 33, 1}, {0, 1, 0.5f}, {Float.NaN, 1, 1}}) {
            refuses(LifeMessages::readModel, out -> {
                out.putShort((short) 7).put((byte) 1);
                part(out, bad[0], bad[1], bad[2]);
            });
        }
    }

    @Test
    void readsMoves() {
        LifeMessages.Moves moves = LifeMessages.readMoves(write(out -> out.put((byte) 3).putShort((short) 1).putInt(-2)
                .putDouble(1.5).putDouble(64).putDouble(-9).putFloat(90).putFloat(-4)));
        assertEquals(new LifeMessages.Moves(3, List.of(
                new LifeMessages.Step(-2, new LifeMessages.Place(1.5, 64, -9), 90, -4))), moves);
    }

    @Test
    void refusesPlacesOutsideTheWorldAndTooManyThings() {
        for (double bad : new double[] {4e7, Double.NaN, Double.NEGATIVE_INFINITY}) {
            refuses(LifeMessages::readMoves, out -> out.put((byte) 3).putShort((short) 1).putInt(1)
                    .putDouble(bad).putDouble(64).putDouble(0).putFloat(0).putFloat(0));
        }
        refuses(LifeMessages::readMoves, out -> out.put((byte) 60).putShort((short) 0));
        refuses(LifeMessages::readIds, out -> out.putShort((short) (LifeMessages.MAX_ITEMS + 1)));
        refuses(LifeMessages::readIds, out -> out.putShort((short) 0).put((byte) 1));
        assertThrows(BufferUnderflowException.class,
                () -> LifeMessages.readIds(write(out -> out.putShort((short) 2).putInt(1))));
    }

    @Test
    void readsMobsAndTheirOptions() {
        List<LifeMessages.NewMob> mobs = LifeMessages.readNewMobs(write(out -> {
            out.putShort((short) 1).putInt(5);
            string(out, "minecraft:cow");
            out.put((byte) 1);
            string(out, "variant=cold;scale=0.8");
            out.putDouble(1).putDouble(2).putDouble(3).putFloat(45);
        }));
        assertEquals(List.of(new LifeMessages.NewMob(5, "minecraft:cow", LifeMessages.Mind.LIMITED,
                Map.of("variant", "cold", "scale", "0.8"), new LifeMessages.Place(1, 2, 3), 45)), mobs);
        assertEquals(Map.of(), LifeMessages.readOptions(""));
        for (String bad : new String[] {"colour=red", "variant", "scale=1;scale=2", "scale=1;"}) {
            assertThrows(Protocol.MalformedPayload.class, () -> LifeMessages.readOptions(bad));
        }
    }

    @Test
    void refusesWalkingAtImpossibleSpeeds() {
        for (float bad : new float[] {0, -1, 5}) {
            refuses(LifeMessages::readWalks, out -> out.putShort((short) 1).putInt(1).putDouble(0).putDouble(0)
                    .putDouble(0).putFloat(bad));
        }
    }

    @Test
    void readsQuestionsAboutTheGround() {
        assertEquals(new LifeMessages.GroundQuestions(6, List.of(new LifeMessages.Column(1, 70, -3))),
                LifeMessages.readGroundQuestions(write(out -> out.put((byte) 6).putShort((short) 1).putInt(1).putInt(70)
                        .putInt(-3))));
        refuses(LifeMessages::readGroundQuestions, out -> out.put((byte) 65).putShort((short) 0));
    }
}
