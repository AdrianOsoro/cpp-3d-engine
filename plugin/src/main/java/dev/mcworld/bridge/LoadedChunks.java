package dev.mcworld.bridge;

import java.util.HashMap;
import java.util.Map;
import java.util.logging.Level;
import org.bukkit.Chunk;
import org.bukkit.World;
import org.bukkit.plugin.Plugin;

/** Loads the chunks a build needs without blocking the server, and keeps them loaded. Main thread only. */
final class LoadedChunks {
    private final Plugin plugin;
    private final World world;
    /** A null value means the chunk has been asked for but is not here yet. */
    private Map<Long, Chunk> chunks = new HashMap<>();

    LoadedChunks(Plugin plugin, World world) {
        this.plugin = plugin;
        this.world = world;
    }

    void request(int x, int z) {
        long key = Chunk.getChunkKey(x, z);
        if (chunks.containsKey(key)) {
            return;
        }
        chunks.put(key, null);
        Map<Long, Chunk> wanted = chunks;
        world.getChunkAtAsync(x, z, true).whenComplete((chunk, problem) -> {
            if (wanted != chunks) {
                return; // Released while loading.
            }
            if (problem != null) {
                plugin.getLogger().log(Level.SEVERE, "Could not load chunk " + x + " " + z, problem);
                return;
            }
            chunk.addPluginChunkTicket(plugin);
            chunks.put(key, chunk);
        });
    }

    /** Returns the chunk, or null if it is still loading. */
    Chunk get(int x, int z) {
        request(x, z);
        return chunks.get(Chunk.getChunkKey(x, z));
    }

    void releaseAll() {
        chunks = new HashMap<>();
        world.removePluginChunkTickets(plugin);
    }
}
