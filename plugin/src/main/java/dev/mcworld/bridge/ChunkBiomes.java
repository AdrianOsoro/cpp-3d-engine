package dev.mcworld.bridge;

import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.List;

/** The payload of SET_BIOME: the biomes of one chunk, by column. */
record ChunkBiomes(int chunkX, int chunkZ, List<String> names, byte[] columns) {
    /** The game keeps one biome for every 4 blocks. */
    static final int CELL = 4;
    static final int COLUMNS = 16;

    static ChunkBiomes read(ByteBuffer in) {
        int chunkX = in.getInt();
        int chunkZ = in.getInt();
        int count = Byte.toUnsignedInt(in.get());
        if (count < 1 || count > COLUMNS) {
            throw new Protocol.MalformedPayload("a chunk has 1 to " + COLUMNS + " biomes, not " + count);
        }
        List<String> names = new ArrayList<>(count);
        for (int i = 0; i < count; i++) {
            names.add(Protocol.readString(in));
        }
        byte[] columns = new byte[COLUMNS];
        in.get(columns);
        for (byte column : columns) {
            if (Byte.toUnsignedInt(column) >= count) {
                throw new Protocol.MalformedPayload(
                        "biome " + Byte.toUnsignedInt(column) + " of " + count + " does not exist");
            }
        }
        return new ChunkBiomes(chunkX, chunkZ, names, columns);
    }
}
