package dev.mcworld.bridge;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.io.IOException;
import java.lang.reflect.InvocationHandler;
import java.lang.reflect.Proxy;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.concurrent.CompletableFuture;
import java.util.function.Consumer;
import java.util.logging.Level;
import java.util.logging.Logger;
import org.bukkit.Chunk;
import org.bukkit.Material;
import org.bukkit.Server;
import org.bukkit.World;
import org.bukkit.block.Block;
import org.bukkit.block.data.BlockData;
import org.bukkit.entity.Player;
import org.bukkit.plugin.Plugin;
import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.Timeout;

/** Builds through a real socket in a world made of stand-ins, whose chunks load, or fail to, when the test says so. */
@Timeout(20)
class WorldBuilderTest {
    private static final int STONE = 0;
    private static final int BLOCKS_PER_TICK = 20_000;

    private final Map<Long, CompletableFuture<Chunk>> asked = new HashMap<>();
    private final Set<Long> held = new HashSet<>();
    private boolean chunksLoadAtOnce = true;
    private long blocksSet;
    private long mostBlocksInATick;
    private List<Player> players = List.of();

    private WorldBuilder builder;
    private BridgeServer server;
    private Client client;
    private volatile boolean ticking = true;
    private Thread ticker;

    @SuppressWarnings("unchecked")
    private static <T> T standIn(Class<T> type, InvocationHandler handler) {
        return (T) Proxy.newProxyInstance(type.getClassLoader(), new Class<?>[] {type}, (proxy, method, args) -> switch (method.getName()) {
            case "hashCode" -> System.identityHashCode(proxy);
            case "equals" -> proxy == args[0];
            case "toString" -> type.getSimpleName();
            default -> handler.invoke(proxy, method, args);
        });
    }

    private static Object unexpected(java.lang.reflect.Method method) {
        throw new UnsupportedOperationException(method.toString());
    }

    @BeforeEach
    void start() throws IOException {
        Logger quiet = Logger.getAnonymousLogger();
        quiet.setLevel(Level.OFF);
        Map<String, BlockData> known = new HashMap<>();
        Server bukkit = standIn(Server.class, (proxy, method, args) -> switch (method.getName()) {
            case "createBlockData" ->
                    known.computeIfAbsent((String) args[0], name -> standIn(BlockData.class, (p, m, a) -> Material.STONE));
            case "getOnlinePlayers" -> players;
            default -> unexpected(method);
        });
        Plugin plugin = standIn(Plugin.class, (proxy, method, args) -> switch (method.getName()) {
            case "getLogger" -> quiet;
            case "getServer" -> bukkit;
            default -> unexpected(method);
        });
        World world = standIn(World.class, (proxy, method, args) -> switch (method.getName()) {
            case "getMinHeight" -> -64;
            case "getMaxHeight" -> 320;
            case "getHighestBlockYAt" -> -64;
            case "getChunkAtAsync" -> {
                long key = Chunk.getChunkKey((int) args[0], (int) args[1]);
                CompletableFuture<Chunk> coming = new CompletableFuture<>();
                asked.put(key, coming);
                if (chunksLoadAtOnce) {
                    coming.complete(chunk(key));
                }
                yield coming;
            }
            case "removePluginChunkTickets" -> {
                held.clear();
                yield null;
            }
            default -> unexpected(method);
        });
        builder = new WorldBuilder(plugin, world, null, BLOCKS_PER_TICK, 25, 5_000);
        server = new BridgeServer(0, 8, builder, quiet);
        server.start();
        ticker = Thread.ofPlatform().start(() -> {
            while (ticking) {
                tick();
                try {
                    Thread.sleep(2);
                } catch (InterruptedException over) {
                    return;
                }
            }
        });
        client = Client.greeted(server.port());
        client.send(Protocol.DEFINE_PALETTE, 2, body -> palette(body, 0, "minecraft:stone"));
        client.expectOk(2);
    }

    @AfterEach
    void stop() throws Exception {
        client.close();
        server.close();
        ticking = false;
        ticker.join();
    }

    private synchronized void tick() {
        long before = blocksSet;
        builder.tick();
        mostBlocksInATick = Math.max(mostBlocksInATick, blocksSet - before);
    }

    private Chunk chunk(long key) {
        return standIn(Chunk.class, (proxy, method, args) -> switch (method.getName()) {
            case "addPluginChunkTicket" -> held.add(key);
            case "getBlock" -> standIn(Block.class, (p, m, a) -> {
                blocksSet++;
                return null;
            });
            default -> unexpected(method);
        });
    }

    private static void palette(ByteBuffer body, int first, String... states) {
        body.putShort((short) first).putShort((short) states.length);
        for (String state : states) {
            byte[] text = state.getBytes(StandardCharsets.UTF_8);
            body.putShort((short) text.length).put(text);
        }
    }

    private static Consumer<ByteBuffer> section(int x, int y, int z) {
        return body -> body.putInt(x).putInt(y).putInt(z).putShort((short) Protocol.SECTION_CELLS).putShort((short) STONE);
    }

    private void eventually(java.util.function.BooleanSupplier condition) throws InterruptedException {
        for (int i = 0; i < 1000; i++) {
            synchronized (this) {
                if (condition.getAsBoolean()) {
                    return;
                }
            }
            Thread.sleep(5);
        }
        assertTrue(condition.getAsBoolean());
    }

    @Test
    void holdsChunksOnlyWhileBuilding() throws Exception {
        client.send(Protocol.SET_BLOCKS, 3, section(4, 0, 5));
        client.expectOk(3);
        synchronized (this) {
            assertEquals(1, held.size());
            assertEquals(Protocol.SECTION_CELLS, blocksSet);
        }
        client.send(Protocol.DONE, 4, body -> {});
        client.expectOk(4);
        eventually(held::isEmpty);

        client.send(Protocol.SET_BLOCKS, 5, section(4, 0, 5));
        client.expectOk(5);
        client.close();
        eventually(held::isEmpty);
    }

    @Test
    void aChunkThatArrivesAfterTheClientLeftIsNotHeld() throws Exception {
        synchronized (this) {
            chunksLoadAtOnce = false;
        }
        client.send(Protocol.GET_SECTION, 3, body -> body.putInt(1).putInt(0).putInt(1));
        eventually(() -> asked.size() == 1);
        client.close();
        // The waiting question of the client that left must not keep the next one from being served.
        try (Client next = Client.greeted(server.port())) {
            next.send(Protocol.DEFINE_PALETTE, 2, body -> palette(body, 0, "minecraft:stone"));
            next.expectOk(2);
        }
        synchronized (this) {
            asked.forEach((key, coming) -> coming.complete(chunk(key)));
            assertTrue(held.isEmpty());
        }
    }

    @Test
    void aChunkThatCannotBeLoadedIsAnErrorAndNotAnEndlessWait() throws Exception {
        synchronized (this) {
            chunksLoadAtOnce = false;
        }
        client.send(Protocol.SET_BLOCKS, 3, section(0, 0, 0));
        eventually(() -> asked.size() == 1);
        synchronized (this) {
            asked.values().iterator().next().completeExceptionally(new IOException("damaged file"));
            chunksLoadAtOnce = true;
        }
        client.expectError(3, Protocol.INTERNAL);
        client.send(Protocol.SET_BLOCKS, 4, section(0, 0, 0));  // it may work the next time
        client.expectOk(4);
    }

    @Test
    void takesLongTicksOnlyWhileNobodyIsThere() throws Exception {
        int wanted = 128 * 128 * 4;
        Consumer<ByteBuffer> floor = body -> body.putInt(0).putInt(0).putInt(0).putInt(127).putInt(3).putInt(127)
                .putShort((short) STONE);
        client.send(Protocol.FILL_REGION, 3, floor);
        client.expectOk(3);
        synchronized (this) {
            assertEquals(wanted, blocksSet);
            assertEquals(wanted, mostBlocksInATick);
            mostBlocksInATick = 0;
            players = List.of(standIn(Player.class, (proxy, method, args) -> unexpected(method)));
        }
        client.send(Protocol.FILL_REGION, 4, floor);
        client.expectOk(4);
        synchronized (this) {
            assertEquals(2 * wanted, blocksSet);
            assertTrue(mostBlocksInATick <= BLOCKS_PER_TICK);
        }
    }

    @Test
    void refusesPlacesOutsideTheWorld() throws Exception {
        int[] bad = {Integer.MAX_VALUE, Integer.MIN_VALUE, 1 << 27, -(1 << 27), 2_000_000};
        for (int far : bad) {
            client.send(Protocol.SET_BLOCKS, 5, section(far, 0, 0));
            client.expectError(5, Protocol.BAD_FRAME);
            client.send(Protocol.GET_SECTION, 6, body -> body.putInt(0).putInt(0).putInt(far));
            client.expectError(6, Protocol.BAD_FRAME);
        }
        for (int far : new int[] {Integer.MAX_VALUE, Integer.MIN_VALUE, 30_000_001}) {
            client.send(Protocol.FILL_REGION, 7, body -> body.putInt(far).putInt(0).putInt(0).putInt(far).putInt(0)
                    .putInt(0).putShort((short) STONE));
            client.expectError(7, Protocol.BAD_FRAME);
            client.send(Protocol.SET_ARRIVAL, 8, body -> body.putInt(far).putInt(70).putInt(0).putInt(0));
            client.expectError(8, Protocol.BAD_FRAME);
        }
        client.send(Protocol.SET_BLOCKS, 9, section(0, Integer.MAX_VALUE, 0));
        client.expectError(9, Protocol.OUTSIDE_HEIGHT);
        client.send(Protocol.SET_BLOCKS, 10, section(1_874_000, 0, -1_874_000));
        client.expectOk(10);
    }

    @Test
    void refusesMoreBlocksThanAnIndexCanCount() throws Exception {
        int first = 0;
        int part = 13_107;  // five times this is 65535, and index 65535 means "leave alone"
        String[] states = new String[part];
        java.util.Arrays.fill(states, "x");
        for (; first < Protocol.UNTOUCHED; first += part) {
            int start = first;
            client.send(Protocol.DEFINE_PALETTE, 3, body -> palette(body, start, states));
            client.expectOk(3);
        }
        assertEquals(Protocol.UNTOUCHED, first);
        client.send(Protocol.DEFINE_PALETTE, 4, body -> palette(body, Protocol.UNTOUCHED, "x", "y"));
        client.expectError(4, Protocol.TOO_MANY);
    }
}
