package dev.mcworld.bridge;

import java.io.IOException;
import java.util.logging.Level;
import org.bukkit.World;
import org.bukkit.block.data.BlockData;
import org.bukkit.plugin.java.JavaPlugin;

/** Connects the socket server to the world. World access happens only on Paper's main thread. */
public final class BridgePlugin extends JavaPlugin {
    private static final byte[] EMPTY = new byte[0];

    private BridgeServer server;

    @Override
    public void onEnable() {
        try {
            server = new BridgeServer(Protocol.PORT, this::handle, getLogger());
        } catch (IOException problem) {
            getLogger().log(Level.SEVERE, "Cannot listen on 127.0.0.1:" + Protocol.PORT, problem);
            getServer().getPluginManager().disablePlugin(this);
            return;
        }
        server.start();
        getLogger().info("Listening on 127.0.0.1:" + Protocol.PORT);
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

    private void handle(Request request) {
        switch (request.type()) {
            case Protocol.SET_BLOCK -> {
                int x = request.payload().getInt();
                int y = request.payload().getInt();
                int z = request.payload().getInt();
                String block = Protocol.readString(request.payload());
                onMainThread(request, () -> setBlock(request, x, y, z, block));
            }
            default -> request.error(Protocol.UNKNOWN_TYPE, "unknown message type " + request.type());
        }
    }

    private void onMainThread(Request request, Runnable work) {
        getServer().getScheduler().runTask(this, () -> {
            try {
                work.run();
            } catch (RuntimeException bug) {
                getLogger().log(Level.SEVERE, "Request type " + request.type() + " failed", bug);
                request.error(Protocol.INTERNAL, "internal error; see the server log");
            }
        });
    }

    private void setBlock(Request request, int x, int y, int z, String block) {
        World world = getServer().getWorlds().getFirst();
        BlockData data;
        try {
            data = getServer().createBlockData(block);
        } catch (IllegalArgumentException unknown) {
            request.error(Protocol.UNKNOWN_BLOCK, "unknown block: " + block);
            return;
        }
        if (y < world.getMinHeight() || y >= world.getMaxHeight()) {
            request.error(Protocol.OUTSIDE_HEIGHT,
                    "y must be from " + world.getMinHeight() + " to " + (world.getMaxHeight() - 1) + ", not " + y);
            return;
        }
        if (!world.isChunkLoaded(x >> 4, z >> 4)) {
            request.error(Protocol.CHUNK_NOT_LOADED, "no loaded chunk at x=" + x + " z=" + z + "; stand nearer");
            return;
        }
        world.getBlockAt(x, y, z).setBlockData(data, false);
        request.ok(EMPTY);
    }
}
