package dev.mcworld.bridge;

import com.destroystokyo.paper.event.server.ServerTickEndEvent;
import java.io.IOException;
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
    private BridgeServer lifeServer;
    private LifeKeeper life;

    @Override
    public void onEnable() {
        saveDefaultConfig();
        FileConfiguration config = getConfig();
        World world = getServer().getWorlds().getFirst();
        // Ivy stays where it was planted.
        world.setGameRule(GameRules.SPREAD_VINES, false);
        Arrival arrival = new Arrival(this, world, config.getIntegerList("spawn"));

        int port = config.getInt("port");
        builder = new WorldBuilder(this, world, arrival, Math.max(1, config.getInt("blocks-per-tick")),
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
        getServer().getPluginManager().registerEvents(arrival, this);
        server.start();
        getLogger().info("Listening on 127.0.0.1:" + port + ", building in world " + world.getName());
        startLife(config, world);
    }

    /** Vehicles, people and animals have a port of their own, so that building can go on while they move. */
    private void startLife(FileConfiguration config, World world) {
        int port = config.getInt("life-port");
        life = new LifeKeeper(this, world, Math.max(1, config.getInt("life-milliseconds-per-tick")));
        life.removeLeftovers();
        try {
            lifeServer = new BridgeServer(port, Math.clamp(config.getInt("max-waiting-batches"), 1, 1024), life, getLogger());
        } catch (IOException problem) {
            getLogger().log(Level.SEVERE, "Cannot listen on 127.0.0.1:" + port + "; nothing will move", problem);
            return;
        }
        getServer().getScheduler().runTaskTimer(this, life::tick, 1, 1);
        getServer().getPluginManager().registerEvents(life, this);
        getServer().getPluginManager().registerEvents(life.play(), this);
        life.play().registerCommands();
        lifeServer.start();
        getLogger().info("Listening on 127.0.0.1:" + port + " for vehicles, people and animals");
    }

    @Override
    public void onDisable() {
        for (BridgeServer each : new BridgeServer[] {server, lifeServer}) {
            if (each == null) {
                continue;
            }
            try {
                each.close();
            } catch (IOException problem) {
                getLogger().log(Level.WARNING, "Could not close the bridge cleanly", problem);
            }
        }
        if (life != null) {
            life.removeAll();
        }
    }

    @EventHandler
    public void onTickEnd(ServerTickEndEvent event) {
        builder.tickEnded(event.getTickDuration());
        if (life != null) {
            life.tickEnded(event.getTickDuration());
        }
    }
}
