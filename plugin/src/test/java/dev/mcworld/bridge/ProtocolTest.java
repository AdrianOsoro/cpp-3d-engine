package dev.mcworld.bridge;

import static org.junit.jupiter.api.Assertions.assertArrayEquals;
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertThrows;

import java.nio.ByteBuffer;
import org.junit.jupiter.api.Test;

class ProtocolTest {
    @Test
    void sectionsSurviveTheTrip() {
        char[] cells = new char[Protocol.SECTION_CELLS];
        for (int i = 0; i < cells.length; i++) {
            cells[i] = (char) (i * i % 7 / 3);
        }
        cells[cells.length - 1] = Protocol.UNTOUCHED;
        assertArrayEquals(cells, Protocol.readRuns(ByteBuffer.wrap(Protocol.writeRuns(cells))));
        assertEquals(4, Protocol.writeRuns(new char[Protocol.SECTION_CELLS]).length);
    }

    @Test
    void refusesRunsThatDoNotCoverASection() {
        for (short count : new short[] {0, 4097, -1}) {
            ByteBuffer runs = ByteBuffer.allocate(4).putShort(count).putShort((short) 1).flip();
            assertThrows(Protocol.MalformedPayload.class, () -> Protocol.readRuns(runs));
        }
    }
}
