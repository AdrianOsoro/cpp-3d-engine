package dev.mcworld.bridge;

import java.util.Map;
import java.util.Random;
import java.util.concurrent.ConcurrentHashMap;
import org.bukkit.Chunk;
import org.bukkit.generator.ChunkGenerator;
import org.bukkit.generator.WorldInfo;

/**
 * Hands chunks that the client sent to the server at the moment it creates them, on the server's helper threads. Light is
 * then worked out once, and the main thread has next to nothing to do. It invents nothing: a chunk nobody has sent stays
 * as empty as the world's own generator leaves it. The server calls this from several threads at once.
 */
final class SentChunks extends ChunkGenerator {
    private final Map<Long, ChunkBlocks> waiting = new ConcurrentHashMap<>();

    void offer(int x, int z, ChunkBlocks blocks) {
        waiting.put(Chunk.getChunkKey(x, z), blocks);
    }

    /** Returns true if the server has not used the chunk's blocks: it existed already, and they must be placed one by one. */
    boolean takeBack(int x, int z) {
        return waiting.remove(Chunk.getChunkKey(x, z)) != null;
    }

    void clear() {
        waiting.clear();
    }

    @Override
    public void generateNoise(WorldInfo world, Random random, int x, int z, ChunkData chunk) {
        ChunkBlocks blocks = waiting.remove(Chunk.getChunkKey(x, z));
        if (blocks != null) {
            blocks.fill(chunk);
        }
    }
}
