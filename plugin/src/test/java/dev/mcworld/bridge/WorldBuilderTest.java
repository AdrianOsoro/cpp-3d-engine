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
import org.bukkit.generator.ChunkGenerator;
import org.bukkit.plugin.Plugin;
import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.Timeout;

/** Builds through a real socket in a world made of stand-ins, whose chunks load, or fail to, when the test says so. */
@Timeout(20)
class WorldBuilderTest {
    private static final int STONE = 0;

    private final Map<Long, CompletableFuture<Chunk>> asked = new HashMap<>();
    private final Set<Long> held = new HashSet<>();
    private boolean chunksLoadAtOnce = true;
    private long blocksSet;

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

    private Plugin plugin;
    private World world;
    private SentChunks generator;
    /** Chunks that were saved before, so the server does not create them. */
    private final Set<Long> existing = new HashSet<>();
    private final Map<Long, Integer> created = new HashMap<>();
    private int ticksThatBuilt;
    private long mostBlocksInATick;
    private long nanosPerBlock;

    @BeforeEach
    void start() throws IOException {
        Logger quiet = Logger.getAnonymousLogger();
        quiet.setLevel(Level.OFF);
        Map<String, BlockData> known = new HashMap<>();
        Server bukkit = standIn(Server.class, (proxy, method, args) -> method.getName().equals("createBlockData")
                ? known.computeIfAbsent((String) args[0], name -> standIn(BlockData.class, (p, m, a) -> Material.STONE))
                : unexpected(method));
        Plugin plugin = standIn(Plugin.class, (proxy, method, args) -> switch (method.getName()) {
            case "getLogger" -> quiet;
            case "getServer" -> bukkit;
            default -> unexpected(method);
        });
        World world = standIn(World.class, (proxy, method, args) -> switch (method.getName()) {
            case "getGenerator" -> generator;
            case "getMinHeight" -> -64;
            case "getMaxHeight" -> 320;
            case "getHighestBlockYAt" -> -64;
            case "getChunkAtAsync" -> {
                long key = Chunk.getChunkKey((int) args[0], (int) args[1]);
                CompletableFuture<Chunk> coming = new CompletableFuture<>();
                asked.put(key, coming);
                if (chunksLoadAtOnce) {
                    if (generator != null && !existing.contains(key)) {
                        generator.generateNoise(null, null, (int) args[0], (int) args[1], fresh(key));
                    }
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
        this.plugin = plugin;
        this.world = world;
        serve();
    }

    /** Starts over with a world that has our generator, as the server sets it up when bukkit.yml names it. */
    private void serveWithGenerator() throws Exception {
        stop();
        ticking = true;
        generator = new SentChunks();
        serve();
    }

    private void serve() throws IOException {
        Logger quiet = plugin.getLogger();
        builder = new WorldBuilder(plugin, world, null, new Pace(25, 35));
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
        if (blocksSet > before) {
            ticksThatBuilt++;
            mostBlocksInATick = Math.max(mostBlocksInATick, blocksSet - before);
        }
    }

    private Chunk chunk(long key) {
        return standIn(Chunk.class, (proxy, method, args) -> switch (method.getName()) {
            case "getX" -> (int) key;
            case "getZ" -> (int) (key >> 32);
            case "addPluginChunkTicket" -> held.add(key);
            case "getBlock" -> standIn(Block.class, (p, m, a) -> {
                blocksSet++;
                for (long end = System.nanoTime() + nanosPerBlock; System.nanoTime() < end; ) {
                    Thread.onSpinWait();
                }
                return null;
            });
            default -> unexpected(method);
        });
    }

    /** A chunk that is just being created; counts what is put into it. */
    private ChunkGenerator.ChunkData fresh(long key) {
        created.put(key, 0);
        return standIn(ChunkGenerator.ChunkData.class, (proxy, method, args) -> method.getName().equals("setBlock")
                ? created.merge(key, 1, Integer::sum)
                : unexpected(method));
    }

    private static Consumer<ByteBuffer> chunk(int x, int z, boolean more, int... sections) {
        return body -> {
            body.putInt(x).putInt(z).put((byte) (more ? 1 : 0)).putShort((short) sections.length);
            for (int y : sections) {
                body.putInt(y).putShort((short) Protocol.SECTION_CELLS).putShort((short) STONE);
            }
        };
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
    void oneLargeRequestIsSpreadOverManyTicks() throws Exception {
        synchronized (this) {
            nanosPerBlock = 2_000;  // so no more than 12,500 fit into the 25 ms that a tick has for building
        }
        int blocks = 40 * 40 * 200;
        client.send(Protocol.FILL_REGION, 3, body -> body.putInt(-7).putInt(0).putInt(5).putInt(32).putInt(199).putInt(44)
                .putShort((short) STONE));
        client.expectOk(3);
        synchronized (this) {
            assertEquals(blocks, blocksSet);  // none left out and none twice where a tick ended
            assertTrue(mostBlocksInATick <= 12_500 + 256, "a tick placed " + mostBlocksInATick);
            assertTrue(ticksThatBuilt >= blocks / (12_500 + 256));
        }
    }

    @Test
    void aNewChunkIsCreatedWithItsBlocksAndAnOldOneIsBuiltOver() throws Exception {
        serveWithGenerator();
        existing.add(Chunk.getChunkKey(5, 5));
        client.send(Protocol.SET_CHUNK, 3, chunk(4, 5, true, 0, 1));
        client.send(Protocol.SET_CHUNK, 4, chunk(4, 5, false, 2));
        client.send(Protocol.SET_CHUNK, 5, chunk(5, 5, false, 0, 7));
        for (int id = 3; id <= 5; id++) {
            client.expectOk(id);
        }
        synchronized (this) {
            assertEquals(Map.of(Chunk.getChunkKey(4, 5), 3 * Protocol.SECTION_CELLS), created);
            assertEquals(2 * Protocol.SECTION_CELLS, blocksSet);
        }
        client.send(Protocol.DONE, 6, body -> {});
        client.expectOk(6);
        eventually(held::isEmpty);
    }

    @Test
    void withoutOurGeneratorAChunkIsPlaced() throws Exception {
        client.send(Protocol.SET_CHUNK, 3, chunk(4, 5, false, 0, 1));
        client.expectOk(3);
        synchronized (this) {
            assertEquals(2 * Protocol.SECTION_CELLS, blocksSet);
        }
    }

    @Test
    void aChunkIsNotBegunBeforeThoseBesideItAreHere() throws Exception {
        serveWithGenerator();
        synchronized (this) {  // no tick in between
            client.send(Protocol.SET_CHUNK, 3, chunk(0, 0, false, 0));
            Thread.sleep(200);
            builder.tick();
            assertTrue(asked.isEmpty());
        }
        client.expectOk(3);  // nothing more comes, so it goes ahead
    }

    @Test
    void nonsenseInAChunkIsRefusedBeforeAnythingIsPlaced() throws Exception {
        serveWithGenerator();
        client.send(Protocol.SET_CHUNK, 3, chunk(0, 0, true, 0));
        client.send(Protocol.SET_CHUNK, 4, chunk(0, 0, false, 5000));
        client.expectError(3, Protocol.OUTSIDE_HEIGHT);
        client.expectError(4, Protocol.OUTSIDE_HEIGHT);
        client.send(Protocol.SET_CHUNK, 5, chunk(0, 0, true, 0));
        client.send(Protocol.SET_CHUNK, 6, chunk(1, 0, false, 0));
        client.expectError(6, Protocol.BAD_FRAME);
        client.send(Protocol.SET_CHUNK, 7, body -> body.putInt(0).putInt(0).put((byte) 0).putShort((short) 0));  // its end
        client.expectOk(5);
        client.expectOk(7);
        synchronized (this) {
            assertEquals(0, blocksSet);
            assertEquals(Map.of(Chunk.getChunkKey(0, 0), Protocol.SECTION_CELLS), created);
        }
        client.send(Protocol.SET_CHUNK, 8, body -> body.putInt(0).putInt(0).put((byte) 0).putShort((short) 0));
        client.expectOk(8);  // asks whether this message is known
    }

    @Test
    void whatAClientThatLeftHadSentIsForgotten() throws Exception {
        serveWithGenerator();
        synchronized (this) {
            chunksLoadAtOnce = false;
        }
        client.send(Protocol.SET_CHUNK, 3, chunk(0, 0, false, 0));
        eventually(() -> asked.size() == 1);
        client.close();
        try (Client next = Client.greeted(server.port())) {
            next.send(Protocol.DEFINE_PALETTE, 2, body -> palette(body, 0, "minecraft:stone"));
            next.expectOk(2);
        }
        synchronized (this) {
            generator.generateNoise(null, null, 0, 0, fresh(Chunk.getChunkKey(0, 0)));
            assertEquals(Map.of(Chunk.getChunkKey(0, 0), 0), created);  // empty, so nobody takes it for finished
        }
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
