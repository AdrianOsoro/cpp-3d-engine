package dev.mcworld.bridge;

import com.destroystokyo.paper.event.server.ServerTickEndEvent;
import java.io.IOException;
import java.util.List;
import java.util.logging.Level;
import org.bukkit.GameRules;
import org.bukkit.World;
import org.bukkit.configuration.file.FileConfiguration;
import org.bukkit.event.EventHandler;
import org.bukkit.event.Listener;
import org.bukkit.plugin.java.JavaPlugin;

/** Reads the settings and connects the socket server to the world. */
public final class BridgePlugin extends JavaPlugin implements Listener {
    private BridgeServer server;
    private WorldBuilder builder;

    @Override
    public void onEnable() {
        saveDefaultConfig();
        FileConfiguration config = getConfig();
        World world = getServer().getWorlds().getFirst();
        // Ivy stays where it was planted.
        world.setGameRule(GameRules.SPREAD_VINES, false);
        List<Integer> spawn = config.getIntegerList("spawn");
        if (spawn.size() == 3) {
            world.setSpawnLocation(spawn.get(0), spawn.get(1), spawn.get(2));
        }

        int port = config.getInt("port");
        builder = new WorldBuilder(this, world, Math.max(1, config.getInt("blocks-per-tick")),
                Math.max(1, config.getInt("max-milliseconds-per-tick")));
        try {
            server = new BridgeServer(port, Math.clamp(config.getInt("max-waiting-batches"), 1, 1024), builder,
                    getLogger());
        } catch (IOException problem) {
            getLogger().log(Level.SEVERE, "Cannot listen on 127.0.0.1:" + port, problem);
            getServer().getPluginManager().disablePlugin(this);
            return;
        }
        getServer().getScheduler().runTaskTimer(this, builder::tick, 1, 1);
        getServer().getPluginManager().registerEvents(this, this);
        server.start();
        getLogger().info("Listening on 127.0.0.1:" + port + ", building in world " + world.getName());
    }

    @Override
    public void onDisable() {
        if (server == null) {
            return;
        }
        try {
            server.close();
        } catch (IOException problem) {
            getLogger().log(Level.WARNING, "Could not close the bridge cleanly", problem);
        }
    }

    @EventHandler
    public void onTickEnd(ServerTickEndEvent event) {
        builder.tickEnded(event.getTickDuration());
    }
}
