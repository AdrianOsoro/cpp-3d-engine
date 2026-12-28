package dev.mcworld.bridge;

import io.papermc.paper.plugin.bootstrap.BootstrapContext;
import io.papermc.paper.plugin.bootstrap.PluginBootstrap;
import io.papermc.paper.plugin.lifecycle.event.types.LifecycleEvents;
import java.io.IOException;
import java.io.UncheckedIOException;
import java.net.URI;
import java.net.URISyntaxException;

/**
 * Gives the server the data pack inside this jar, which holds the biomes called {@code mc_world:...}. Biomes are fixed
 * before any world is loaded, so this runs long before the plugin itself starts.
 */
@SuppressWarnings("UnstableApiUsage") // The only way to bring biomes without unpacking files into the world's folder.
public final class BiomePack implements PluginBootstrap {
    @Override
    public void bootstrap(BootstrapContext context) {
        context.getLifecycleManager().registerEventHandler(LifecycleEvents.DATAPACK_DISCOVERY, event -> {
            try {
                URI pack = BiomePack.class.getResource("/datapack").toURI();
                event.registrar().discoverPack(pack, "biomes");
            } catch (IOException problem) {
                throw new UncheckedIOException("cannot read the biomes in the plugin's jar", problem);
            } catch (URISyntaxException impossible) {
                throw new IllegalStateException(impossible);
            }
        });
    }
}
