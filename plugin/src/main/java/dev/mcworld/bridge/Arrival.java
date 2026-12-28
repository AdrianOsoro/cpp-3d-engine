package dev.mcworld.bridge;

import io.papermc.paper.event.player.AsyncPlayerSpawnLocationEvent;
import java.util.List;
import net.kyori.adventure.text.Component;
import org.bukkit.Location;
import org.bukkit.NamespacedKey;
import org.bukkit.World;
import org.bukkit.entity.Player;
import org.bukkit.event.EventHandler;
import org.bukkit.event.Listener;
import org.bukkit.event.player.PlayerJoinEvent;
import org.bukkit.persistence.PersistentDataType;
import org.bukkit.plugin.Plugin;

/** Where everyone appears when they log in: the newest build, once the client has named one. */
final class Arrival implements Listener {
    private final World world;
    /** Marks a world whose spawn a client chose, so that the setting in config.yml no longer applies. */
    private final NamespacedKey chosen;
    /** Logging in happens off the main thread, so that thread gets its own finished copy. */
    private volatile Location place;

    Arrival(Plugin plugin, World world, List<Integer> firstSpawn) {
        this.world = world;
        chosen = new NamespacedKey(plugin, "arrival");
        if (world.getPersistentDataContainer().has(chosen)) {
            // The world remembers only the block, so step back to its middle.
            place = world.getSpawnLocation().toCenterLocation();
            place.setY(world.getSpawnLocation().getY());
        } else if (firstSpawn.size() == 3) {
            world.setSpawnLocation(firstSpawn.get(0), firstSpawn.get(1), firstSpawn.get(2));
        }
    }

    void set(Location newPlace) {
        boolean first = place == null;
        world.setSpawnLocation(newPlace);
        world.getPersistentDataContainer().set(chosen, PersistentDataType.BOOLEAN, true);
        place = newPlace.clone();
        if (first) {
            world.getPlayers().forEach(player -> player.teleportAsync(newPlace.clone()));
        }
    }

    /** Whoever is early finds no ground at all, so they float where they are until the first place is ready. */
    @EventHandler
    public void onJoin(PlayerJoinEvent event) {
        Player player = event.getPlayer();
        if (place != null || !player.getWorld().equals(world) || standsOverGround(player)) {
            return;
        }
        player.setAllowFlight(true);
        player.setFlying(true);
        player.sendMessage(Component.text("The ground here is still being built. You will be taken there as soon as it is ready."));
    }

    private boolean standsOverGround(Player player) {
        Location at = player.getLocation();
        return world.getHighestBlockYAt(at) > world.getMinHeight();
    }

    @EventHandler
    public void onLogin(AsyncPlayerSpawnLocationEvent event) {
        Location here = place;
        if (here != null) {
            event.setSpawnLocation(here.clone());
        }
    }
}
