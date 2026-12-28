package dev.mcworld.bridge;

import io.papermc.paper.registry.RegistryAccess;
import io.papermc.paper.registry.RegistryKey;
import java.nio.ByteBuffer;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Queue;
import java.util.concurrent.ConcurrentLinkedQueue;
import java.util.logging.Level;
import org.bukkit.Chunk;
import org.bukkit.HeightMap;
import org.bukkit.Location;
import org.bukkit.Material;
import org.bukkit.NamespacedKey;
import org.bukkit.World;
import org.bukkit.block.Biome;
import org.bukkit.block.Block;
import org.bukkit.block.data.BlockData;
import org.bukkit.entity.Player;
import org.bukkit.plugin.Plugin;

/**
 * Applies requests to the world in the order they arrived, a limited amount per tick. Messages are decoded on the
 * socket thread; everything that touches the world runs from {@link #tick()} on the main thread.
 */
final class WorldBuilder implements RequestHandler {
    private static final byte[] EMPTY = new byte[0];
    private static final int MAX_FILL_CHUNKS = 4096;
    private static final int TICKS_BETWEEN_PROGRESS = 20;

    /** One request. {@code run} does as much as the budget allows and returns true once it has answered. */
    private interface Job {
        /** Asks for the chunks the job needs, so they load while earlier jobs run. */
        default void prepare() {}

        boolean run(TickBudget budget);
    }

    private record Queued(Request request, Job job) {}

    private static final Queued CLIENT_LEFT = new Queued(null, null);

    private final Plugin plugin;
    private final World world;
    private final int blocksPerTick;
    private final long nanosPerTick;
    private final LoadedChunks chunks;
    private final Arrival arrival;

    private final Queue<Queued> arrived = new ConcurrentLinkedQueue<>();
    private final ArrayDeque<Queued> waiting = new ArrayDeque<>();
    private final List<BlockData> palette = new ArrayList<>();
    private final Map<BlockData, Character> paletteIndex = new HashMap<>();

    private boolean building;
    private long buildStarted;
    private long blocksPlaced;
    private double slowestTickMillis;
    private int ticksSinceProgress;

    WorldBuilder(Plugin plugin, World world, Arrival arrival, int blocksPerTick, int millisPerTick) {
        this.plugin = plugin;
        this.world = world;
        this.arrival = arrival;
        this.blocksPerTick = blocksPerTick;
        this.nanosPerTick = millisPerTick * 1_000_000L;
        this.chunks = new LoadedChunks(plugin, world);
    }

    // ---- Socket thread ----

    @Override
    public void handle(Request request) {
        ByteBuffer in = request.payload();
        Job job = switch (request.type()) {
            case Protocol.DEFINE_PALETTE -> definePalette(request, in);
            case Protocol.SET_BLOCKS -> new SetSection(request, in);
            case Protocol.FILL_REGION -> new FillRegion(request, in);
            case Protocol.GET_SECTION -> new GetSection(request, in);
            case Protocol.GET_PLAYER_POS -> playerPosition(request, in);
            case Protocol.SET_ARRIVAL -> setArrival(request, in);
            case Protocol.SET_BIOME -> new SetBiome(request, in);
            case Protocol.DONE -> budget -> finish(request);
            default -> null;
        };
        if (job == null) {
            request.error(Protocol.UNKNOWN_TYPE, "unknown message type " + request.type());
            return;
        }
        Protocol.requireEnd(in);
        arrived.add(new Queued(request, job));
    }

    @Override
    public void disconnected() {
        // Goes through the queue so that it runs on the main thread, before anything the next client sends.
        arrived.add(CLIENT_LEFT);
    }

    private Job definePalette(Request request, ByteBuffer in) {
        int first = Short.toUnsignedInt(in.getShort());
        int count = Short.toUnsignedInt(in.getShort());
        List<String> states = new ArrayList<>(count);
        for (int i = 0; i < count; i++) {
            states.add(Protocol.readString(in));
        }
        return budget -> {
            if (first == 0) {
                palette.clear();
                paletteIndex.clear();
            }
            if (first != palette.size()) {
                throw new Refusal(Protocol.NOT_IN_PALETTE,
                        "this part of the palette starts at " + first + ", but " + palette.size() + " are defined");
            }
            if (first + states.size() > Protocol.UNTOUCHED) {
                throw new Refusal(Protocol.TOO_MANY, "a palette has at most " + Protocol.UNTOUCHED + " blocks");
            }
            ByteBuffer same = ByteBuffer.allocate(states.size() * Character.BYTES);
            for (String state : states) {
                BlockData data;
                try {
                    data = plugin.getServer().createBlockData(state);
                } catch (IllegalArgumentException unknown) {
                    throw new Refusal(Protocol.UNKNOWN_BLOCK, "unknown block: " + state);
                }
                paletteIndex.putIfAbsent(data, (char) palette.size());
                same.putChar(paletteIndex.get(data));
                palette.add(data);
            }
            request.ok(same.array());
            return true;
        };
    }

    private Job playerPosition(Request request, ByteBuffer in) {
        String name = Protocol.readString(in);
        return budget -> {
            Player player = plugin.getServer().getPlayerExact(name);
            if (player == null) {
                throw new Refusal(Protocol.PLAYER_OFFLINE, "player is not online: " + name);
            }
            Location at = player.getLocation();
            // Player.isOnGround repeats what the client claims, so look at the block under the feet instead.
            boolean onGround = player.getLocation().subtract(0, 0.05, 0).getBlock().isSolid();
            request.ok(ByteBuffer.allocate(3 * Double.BYTES + 2 * Float.BYTES + 1)
                    .putDouble(at.getX()).putDouble(at.getY()).putDouble(at.getZ())
                    .putFloat(at.getYaw()).putFloat(at.getPitch()).put((byte) (onGround ? 1 : 0)).array());
            return true;
        };
    }

    private Job setArrival(Request request, ByteBuffer in) {
        int x = in.getInt();
        int y = in.getInt();
        int z = in.getInt();
        int yaw = in.getInt();
        Protocol.requireHorizontal(x, z);
        return budget -> {
            requireHeight(y, y);
            arrival.set(new Location(world, x + 0.5, y, z + 0.5, yaw % 360, 0));
            request.ok(EMPTY);
            return true;
        };
    }

    // ---- Main thread ----

    void tick() {
        for (Queued next = arrived.poll(); next != null; next = arrived.poll()) {
            if (next == CLIENT_LEFT) {
                // Nobody waits for the rest any more, and the next client should not have to.
                waiting.clear();
                reset();
                continue;
            }
            next.job().prepare();
            waiting.add(next);
        }
        TickBudget budget = new TickBudget(blocksPerTick, nanosPerTick);
        while (!waiting.isEmpty() && !budget.isSpent()) {
            if (!run(waiting.peek(), budget)) {
                break;
            }
            waiting.poll();
        }
        if (building && ++ticksSinceProgress >= TICKS_BETWEEN_PROGRESS && !waiting.isEmpty()) {
            ticksSinceProgress = 0;
            waiting.peek().request().connection().event(Protocol.PROGRESS, ByteBuffer.allocate(Long.BYTES + Integer.BYTES)
                    .putLong(blocksPlaced).putInt(waiting.size()).array());
        }
    }

    /** Records how long a whole server tick took, including the work of everything else on the server. */
    void tickEnded(double millis) {
        if (building) {
            slowestTickMillis = Math.max(slowestTickMillis, millis);
        }
    }

    private boolean run(Queued queued, TickBudget budget) {
        try {
            return queued.job().run(budget);
        } catch (Refusal refusal) {
            queued.request().error(refusal.code, refusal.getMessage());
        } catch (RuntimeException bug) {
            plugin.getLogger().log(Level.SEVERE, "Request failed", bug);
            queued.request().error(Protocol.INTERNAL, "internal error; see the server log");
        }
        return true;
    }

    private boolean finish(Request request) {
        long elapsedMillis = building ? (System.nanoTime() - buildStarted) / 1_000_000 : 0;
        request.ok(ByteBuffer.allocate(Long.BYTES + 2 * Integer.BYTES).putLong(blocksPlaced)
                .putInt((int) elapsedMillis).putInt((int) (slowestTickMillis * 1000)).array());
        endBuild();
        return true;
    }

    private void reset() {
        palette.clear();
        paletteIndex.clear();
        endBuild();
    }

    private void endBuild() {
        building = false;
        blocksPlaced = 0;
        slowestTickMillis = 0;
        ticksSinceProgress = 0;
        chunks.releaseAll();
    }

    private void buildStarts() {
        if (!building) {
            building = true;
            buildStarted = System.nanoTime();
        }
    }

    private BlockData fromPalette(int index) {
        if (index >= palette.size()) {
            throw new Refusal(Protocol.NOT_IN_PALETTE,
                    "block " + index + " is not in the palette, which has " + palette.size());
        }
        return palette.get(index);
    }

    private void requireHeight(int lowest, int highest) {
        if (lowest < world.getMinHeight() || highest >= world.getMaxHeight()) {
            throw new Refusal(Protocol.OUTSIDE_HEIGHT, "y must be from " + world.getMinHeight() + " to "
                    + (world.getMaxHeight() - 1) + ", not " + (lowest < world.getMinHeight() ? lowest : highest));
        }
    }

    /** Compares in sections, because a huge section number would overflow as a block height. */
    private void requireSection(int sectionY) {
        if (sectionY < world.getMinHeight() >> 4 || sectionY >= world.getMaxHeight() >> 4) {
            throw new Refusal(Protocol.OUTSIDE_HEIGHT, "section height " + sectionY + " is outside the world");
        }
    }

    /** Places a block without letting it, or its neighbours, react. */
    private void place(Block block, BlockData data) {
        block.setBlockData(data, false);
        blocksPlaced++;
    }

    private final class SetSection implements Job {
        private final Request request;
        private final int sectionX;
        private final int sectionY;
        private final int sectionZ;
        private final char[] cells;
        private int next;
        /** The highest block of each column when the job began; air above it is air already. */
        private int[] surface;

        SetSection(Request request, ByteBuffer in) {
            this.request = request;
            sectionX = in.getInt();
            sectionY = in.getInt();
            sectionZ = in.getInt();
            Protocol.requireSectionHorizontal(sectionX, sectionZ);
            cells = Protocol.readRuns(in);
        }

        @Override
        public void prepare() {
            chunks.request(sectionX, sectionZ);
        }

        @Override
        public boolean run(TickBudget budget) {
            if (next == 0) {
                requireSection(sectionY);
                for (char cell : cells) {
                    if (cell != Protocol.UNTOUCHED) {
                        fromPalette(cell);
                    }
                }
                buildStarts();
            }
            Chunk chunk = chunks.get(sectionX, sectionZ);
            if (chunk == null) {
                return false;
            }
            if (surface == null) {
                surface = new int[256];
                for (int i = 0; i < surface.length; i++) {
                    surface[i] = world.getHighestBlockYAt((sectionX << 4) + (i & 15), (sectionZ << 4) + (i >> 4),
                            HeightMap.WORLD_SURFACE);
                }
            }
            for (; next < cells.length; next++) {
                char cell = cells[next];
                if (cell == Protocol.UNTOUCHED) {
                    continue;
                }
                if ((sectionY << 4) + (next >> 8) > surface[next & 255] && fromPalette(cell).getMaterial() == Material.AIR) {
                    continue;
                }
                if (!budget.takeBlock()) {
                    return false;
                }
                place(chunk.getBlock(next & 15, (sectionY << 4) + (next >> 8), next >> 4 & 15), fromPalette(cell));
            }
            request.ok(EMPTY);
            return true;
        }
    }

    private final class FillRegion implements Job {
        private final Request request;
        private final int lowX;
        private final int lowY;
        private final int lowZ;
        private final int highX;
        private final int highY;
        private final int highZ;
        private final int block;
        private int chunkX;
        private int chunkZ;
        private int x;
        private int y;
        private int z;
        private boolean started;

        FillRegion(Request request, ByteBuffer in) {
            this.request = request;
            lowX = in.getInt();
            lowY = in.getInt();
            lowZ = in.getInt();
            highX = in.getInt();
            highY = in.getInt();
            highZ = in.getInt();
            block = in.getChar();
            Protocol.requireHorizontal(lowX, lowZ);
            Protocol.requireHorizontal(highX, highZ);
            if (lowX > highX || lowY > highY || lowZ > highZ) {
                throw new Protocol.MalformedPayload("the region's first corner must be its lowest");
            }
            long chunkCount = ((long) (highX >> 4) - (lowX >> 4) + 1) * ((long) (highZ >> 4) - (lowZ >> 4) + 1);
            if (chunkCount > MAX_FILL_CHUNKS) {
                throw new Protocol.MalformedPayload(
                        "the region covers " + chunkCount + " chunks; the limit is " + MAX_FILL_CHUNKS);
            }
        }

        @Override
        public void prepare() {
            for (int cz = lowZ >> 4; cz <= highZ >> 4; cz++) {
                for (int cx = lowX >> 4; cx <= highX >> 4; cx++) {
                    chunks.request(cx, cz);
                }
            }
        }

        @Override
        public boolean run(TickBudget budget) {
            BlockData data = fromPalette(block);
            if (!started) {
                requireHeight(lowY, highY);
                buildStarts();
                started = true;
                enterChunk(lowX >> 4, lowZ >> 4);
            }
            while (true) {
                Chunk chunk = chunks.get(chunkX, chunkZ);
                if (chunk == null || !fillChunk(chunk, data, budget)) {
                    return false;
                }
                if (chunkX < highX >> 4) {
                    enterChunk(chunkX + 1, chunkZ);
                } else if (chunkZ < highZ >> 4) {
                    enterChunk(lowX >> 4, chunkZ + 1);
                } else {
                    request.ok(EMPTY);
                    return true;
                }
            }
        }

        private void enterChunk(int newChunkX, int newChunkZ) {
            chunkX = newChunkX;
            chunkZ = newChunkZ;
            x = firstX();
            y = lowY;
            z = firstZ();
        }

        private int firstX() {
            return Math.max(lowX, chunkX << 4);
        }

        private int firstZ() {
            return Math.max(lowZ, chunkZ << 4);
        }

        /** Continues from x, y, z and returns false if the budget ran out first. */
        private boolean fillChunk(Chunk chunk, BlockData data, TickBudget budget) {
            int lastX = Math.min(highX, (chunkX << 4) + 15);
            int lastZ = Math.min(highZ, (chunkZ << 4) + 15);
            for (; y <= highY; y++) {
                for (; z <= lastZ; z++) {
                    for (; x <= lastX; x++) {
                        if (!budget.takeBlock()) {
                            return false;
                        }
                        place(chunk.getBlock(x & 15, y, z & 15), data);
                    }
                    x = firstX();
                }
                z = firstZ();
            }
            return true;
        }
    }

    /** Colours one chunk from the bottom of the world to its top, and shows it at once to those who see it. */
    private final class SetBiome implements Job {
        private static final int CELL = ChunkBiomes.CELL;

        private final Request request;
        private final ChunkBiomes wanted;
        private Biome[] biomes;
        private int next;
        private boolean changed;

        SetBiome(Request request, ByteBuffer in) {
            this.request = request;
            this.wanted = ChunkBiomes.read(in);
        }

        @Override
        public void prepare() {
            chunks.request(wanted.chunkX(), wanted.chunkZ());
        }

        @Override
        public boolean run(TickBudget budget) {
            if (biomes == null) {
                biomes = wanted.names().stream().map(WorldBuilder::biomeNamed).toArray(Biome[]::new);
                buildStarts();
            }
            if (chunks.get(wanted.chunkX(), wanted.chunkZ()) == null) {
                return false;
            }
            int bottom = world.getMinHeight();
            int levels = (world.getMaxHeight() - bottom) / CELL;
            for (; next < levels * ChunkBiomes.COLUMNS; next++) {
                if (!budget.takeBlock()) {
                    return false;
                }
                int column = next / levels;
                int x = (wanted.chunkX() << 4) + column % CELL * CELL;
                int z = (wanted.chunkZ() << 4) + column / CELL * CELL;
                int y = bottom + next % levels * CELL;
                Biome biome = biomes[wanted.columns()[column]];
                if (!world.getBiome(x, y, z).equals(biome)) {
                    world.setBiome(x, y, z, biome);
                    changed = true;
                }
            }
            if (changed) {
                world.refreshChunk(wanted.chunkX(), wanted.chunkZ());
                budget.takeSection();
            }
            request.ok(EMPTY);
            return true;
        }
    }

    private static Biome biomeNamed(String name) {
        NamespacedKey key = NamespacedKey.fromString(name);
        Biome biome = key == null ? null : RegistryAccess.registryAccess().getRegistry(RegistryKey.BIOME).get(key);
        if (biome == null) {
            throw new Refusal(Protocol.UNKNOWN_BLOCK, "unknown biome: " + name);
        }
        return biome;
    }

    private final class GetSection implements Job {
        private final Request request;
        private final int sectionX;
        private final int sectionY;
        private final int sectionZ;

        GetSection(Request request, ByteBuffer in) {
            this.request = request;
            sectionX = in.getInt();
            sectionY = in.getInt();
            sectionZ = in.getInt();
            Protocol.requireSectionHorizontal(sectionX, sectionZ);
        }

        @Override
        public void prepare() {
            chunks.request(sectionX, sectionZ);
        }

        @Override
        public boolean run(TickBudget budget) {
            requireSection(sectionY);
            Chunk chunk = chunks.get(sectionX, sectionZ);
            if (chunk == null) {
                return false;
            }
            char[] cells = new char[Protocol.SECTION_CELLS];
            for (int i = 0; i < cells.length; i++) {
                BlockData data = chunk.getBlock(i & 15, (sectionY << 4) + (i >> 8), i >> 4 & 15).getBlockData();
                cells[i] = paletteIndex.getOrDefault(data, (char) Protocol.UNTOUCHED);
            }
            budget.takeSection();
            request.ok(Protocol.writeRuns(cells));
            return true;
        }
    }
}
