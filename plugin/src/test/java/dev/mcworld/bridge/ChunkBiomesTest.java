package dev.mcworld.bridge;

import static org.junit.jupiter.api.Assertions.assertArrayEquals;
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertThrows;

import java.nio.BufferUnderflowException;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.List;
import org.junit.jupiter.api.Test;

class ChunkBiomesTest {
    private static ByteBuffer message(int count, List<String> names, byte... columns) {
        ByteBuffer out = ByteBuffer.allocate(256).putInt(-32).putInt(7).put((byte) count);
        for (String name : names) {
            byte[] text = name.getBytes(StandardCharsets.UTF_8);
            out.putShort((short) text.length).put(text);
        }
        return out.put(columns).flip();
    }

    @Test
    void readsTheBiomesOfAChunk() {
        byte[] columns = {0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1, 0, 0, 1, 1};
        ByteBuffer in = message(2, List.of("minecraft:plains", "mc_world:bush"), columns);
        ChunkBiomes read = ChunkBiomes.read(in);
        assertEquals(-32, read.chunkX());
        assertEquals(7, read.chunkZ());
        assertEquals(List.of("minecraft:plains", "mc_world:bush"), read.names());
        assertArrayEquals(columns, read.columns());
        assertEquals(0, in.remaining());
    }

    @Test
    void refusesWhatDoesNotFit() {
        byte[] sixteen = new byte[16];
        assertThrows(Protocol.MalformedPayload.class, () -> ChunkBiomes.read(message(0, List.of(), sixteen)));
        assertThrows(Protocol.MalformedPayload.class, () -> ChunkBiomes.read(message(17, List.of("a"), sixteen)));
        assertThrows(BufferUnderflowException.class, () -> ChunkBiomes.read(message(1, List.of("a"), new byte[15])));
        byte[] beyond = new byte[16];
        beyond[15] = 1;
        assertThrows(Protocol.MalformedPayload.class, () -> ChunkBiomes.read(message(1, List.of("a"), beyond)));
    }
}
