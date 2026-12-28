package dev.mcworld.bridge;

import java.util.HashMap;
import java.util.HashSet;
import java.util.Map;
import java.util.Set;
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
    private final Set<Long> failed = new HashSet<>();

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
                failed.add(key);
                return;
            }
            chunk.addPluginChunkTicket(plugin);
            chunks.put(key, chunk);
        });
    }

    /** Returns the chunk, or null if it is still loading. If it cannot be loaded, a later request tries again. */
    Chunk get(int x, int z) {
        request(x, z);
        long key = Chunk.getChunkKey(x, z);
        if (failed.remove(key)) {
            chunks.remove(key);
            throw new Refusal(Protocol.INTERNAL, "chunk " + x + " " + z + " cannot be loaded; see the server log");
        }
        return chunks.get(key);
    }

    void releaseAll() {
        chunks = new HashMap<>();
        failed.clear();
        world.removePluginChunkTickets(plugin);
    }
}
