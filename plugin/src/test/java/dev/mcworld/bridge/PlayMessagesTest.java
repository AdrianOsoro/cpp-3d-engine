package dev.mcworld.bridge;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.nio.BufferUnderflowException;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.function.Consumer;
import org.junit.jupiter.api.Test;

class PlayMessagesTest {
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

    private static void exchange(ByteBuffer out, String player, int gives, String item, int count) {
        out.putShort((short) 1);
        string(out, player);
        out.put((byte) gives);
        string(out, item);
        out.put((byte) count);
        string(out, "Bread roll");
        string(out, "");
    }

    @Test
    void readsAnExchange() {
        PlayMessages.Exchange one = PlayMessages.readExchanges(write(out -> exchange(out, "Ann_1", 1, "bread", 3))).getFirst();
        assertEquals(new PlayMessages.Exchange("Ann_1", true, "bread", 3, "Bread roll", ""), one);
    }

    @Test
    void refusesExchangesThatCannotBeRight() {
        refuses(PlayMessages::readExchanges, out -> exchange(out, "Ann", 1, "bread", 0));
        refuses(PlayMessages::readExchanges, out -> exchange(out, "Ann", 1, "bread", 65));
        refuses(PlayMessages::readExchanges, out -> exchange(out, "Ann", 2, "bread", 1));
        refuses(PlayMessages::readExchanges, out -> exchange(out, "@a", 1, "bread", 1));
        refuses(PlayMessages::readExchanges, out -> exchange(out, "", 1, "bread", 1));
        refuses(PlayMessages::readExchanges, out -> exchange(out, "Ann", 1, "bread{evil:1}", 1));
    }

    private static void menu(ByteBuffer out, int choices) {
        string(out, "Ann");
        out.putInt(7);
        string(out, "Which floor?");
        out.putShort((short) choices);
        for (int i = 0; i < choices; i++) {
            string(out, "stone_button");
            string(out, "Floor " + i);
            string(out, "");
        }
    }

    @Test
    void menusHoldOneTo54Choices() {
        assertEquals(54, PlayMessages.readMenu(write(out -> menu(out, 54))).choices().size());
        refuses(PlayMessages::readMenu, out -> menu(out, 0));
        refuses(PlayMessages::readMenu, out -> menu(out, 55));
    }

    private static void box(ByteBuffer out, int... corners) {
        for (int corner : corners) {
            out.putInt(corner);
        }
        out.putShort((short) 1);
        string(out, "iron_door");
    }

    @Test
    void searchesAreSmallAndTheRightWayRound() {
        assertEquals("iron_door", PlayMessages.readBox(write(out -> box(out, 0, 32, 0, 6, 287, 6))).names().getFirst());
        refuses(PlayMessages::readBox, out -> box(out, 5, 0, 0, 4, 1, 1));
        refuses(PlayMessages::readBox, out -> box(out, 0, 0, 0, 63, 63, 63));
        refuses(PlayMessages::readBox, out -> box(out, -20_000_000, -2_000_000_000, 0, 20_000_000, 2_000_000_000, 1));
    }

    private static void handle(ByteBuffer out, float width, float height) {
        out.putShort((short) 1).putInt(5).putDouble(0).putDouble(65).putDouble(0).putFloat(width).putFloat(height);
    }

    @Test
    void handlesHaveSensibleSizes() {
        assertEquals(2, PlayMessages.readHandles(write(out -> handle(out, 2, 1))).getFirst().width());
        for (float bad : new float[] {0, -1, 9, Float.NaN, Float.POSITIVE_INFINITY}) {
            refuses(PlayMessages::readHandles, out -> handle(out, bad, 1));
            refuses(PlayMessages::readHandles, out -> handle(out, 1, bad));
        }
    }

    @Test
    void wordsGoToKnownPlacesAndSoundsHaveNames() {
        for (int where : new int[] {4, 255}) {
            refuses(PlayMessages::readWords, out -> {
                out.putShort((short) 1);
                string(out, "Ann");
                out.put((byte) where);
                string(out, "hello");
            });
        }
        refuses(PlayMessages::readWords, out -> {
            out.putShort((short) 1);
            string(out, "Ann");
            out.put((byte) 3);
            string(out, "not a sound");
        });
    }

    @Test
    void cutShortMessagesAreRefused() {
        ByteBuffer whole = write(out -> exchange(out, "Ann", 1, "bread", 3));
        for (int length = 0; length < whole.limit(); length++) {
            ByteBuffer part = whole.duplicate().limit(length);
            assertTrue(
                    assertThrows(RuntimeException.class, () -> PlayMessages.readExchanges(part)) instanceof RuntimeException error
                            && (error instanceof BufferUnderflowException || error instanceof Protocol.MalformedPayload));
        }
    }

    @Test
    void eventsAreEncodedAsDocumentedAndNeverTooLong() {
        ByteBuffer event = ByteBuffer.wrap(new PlayMessages.Event(PlayMessages.CLICKED_BLOCK, "Ann", 9, 2, 1, -2, 3, "stone").encode());
        assertEquals(PlayMessages.CLICKED_BLOCK, event.get());
        assertEquals("Ann", Protocol.readString(event));
        assertEquals(9, event.getInt());
        assertEquals(PlayMessages.SNEAKING, event.get());
        assertEquals(1, event.getInt());
        assertEquals(-2, event.getInt());
        assertEquals(3, event.getInt());
        assertEquals("stone", Protocol.readString(event));
        assertFalse(event.hasRemaining());
        byte[] chatty = new PlayMessages.Event(PlayMessages.COMMAND, "Ann", 0, 0, 0, 0, 0, "é".repeat(5000)).encode();
        assertTrue(chatty.length < 2 * PlayMessages.MAX_TEXT);
    }
}
