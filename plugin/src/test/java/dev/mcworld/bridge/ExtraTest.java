package dev.mcworld.bridge;

import static org.junit.jupiter.api.Assertions.assertArrayEquals;
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertThrows;

import java.nio.ByteBuffer;
import java.util.Collections;
import java.util.List;
import org.junit.jupiter.api.Test;

class ExtraTest {
    private static final Extra.Side BLANK = new Extra.Side(15, false, List.of("", "", "", ""));

    private static byte[] encoded(Extra extra) {
        return Extra.writeAll(List.of(new Extra.Placed(new Extra.Place(1, -2, 3), extra)));
    }

    private static void refused(Extra extra) {
        ByteBuffer bytes = ByteBuffer.wrap(encoded(extra));
        assertThrows(Protocol.MalformedPayload.class, () -> Extra.readAll(bytes));
    }

    @Test
    void hasTheSameBytesAsTheGenerator() {
        assertArrayEquals(
                new byte[] {0, 1, 0, 0, 0, 1, -1, -1, -1, -2, 0, 0, 0, 3, 2, 1, 0, 5, 'c', 'r', 'o', 's', 's', 14},
                encoded(new Extra.Cloth(List.of(new Extra.Layer("cross", 14)))));
    }

    @Test
    void survivesTheTrip() {
        List<Extra.Placed> all = List.of(
                new Extra.Placed(new Extra.Place(-5, 70, 512),
                        new Extra.SignText(new Extra.Side(0, true, List.of("", "Fern & Söhne", "↑ 480 m", "")), BLANK)),
                new Extra.Placed(new Extra.Place(0, 64, 0), new Extra.Cloth(List.of(new Extra.Layer("border", 4)))),
                new Extra.Placed(new Extra.Place(9, 9, 9), new Extra.Book("T", "A", List.of("one\ntwo", ""))));
        ByteBuffer bytes = ByteBuffer.wrap(Extra.writeAll(all));
        assertEquals(all, Extra.readAll(bytes));
        assertFalse(bytes.hasRemaining());
    }

    @Test
    void refusesWhatIsTooLongOrTooMany() {
        refused(new Extra.SignText(new Extra.Side(0, false, List.of("a".repeat(65), "", "", "")), BLANK));
        refused(new Extra.SignText(new Extra.Side(0, false, List.of("two\nlines", "", "", "")), BLANK));
        refused(new Extra.SignText(new Extra.Side(16, false, List.of("", "", "", "")), BLANK));
        refused(new Extra.Cloth(Collections.nCopies(7, new Extra.Layer("cross", 1))));
        refused(new Extra.Cloth(List.of(new Extra.Layer("../cross", 1))));
        refused(new Extra.Book("a".repeat(33), "", List.of("x")));
        refused(new Extra.Book("", "", Collections.nCopies(17, "x")));
        refused(new Extra.Book("", "", List.of("a".repeat(513))));
        refused(new Extra.Nothing());
        assertThrows(Protocol.MalformedPayload.class, () -> Extra.readAll(ByteBuffer.wrap(new byte[] {2, 1})));
    }
}
