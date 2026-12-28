package dev.mcworld.bridge;

import java.nio.ByteBuffer;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Set;
import java.util.HashSet;
import java.util.Map;
import java.util.Queue;
import java.util.concurrent.ConcurrentLinkedQueue;
import java.util.logging.Level;
import org.bukkit.Chunk;
import org.bukkit.HeightMap;
import org.bukkit.Location;
import org.bukkit.Material;
import org.bukkit.World;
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
    /** More at once would not be created faster, but would arrive all in the same few ticks. */
    private static final int MOST_CHUNKS_UNDER_WAY = 128;
    /** How far round a chunk the server begins others when it creates one. */
    private static final int NEIGHBOURS_BEGUN = 2;
    private static final int TICKS_UNTIL_NOTHING_COMES = 5;

    /** One request. {@code run} does as much as the budget allows and returns true once it has answered. */
    interface Job {
        /** Asks for the chunks the job needs, so they load while earlier jobs run. */
        default void prepare() {}

        boolean run(TickBudget budget);
    }

    private record Queued(Request request, Job job) {}

    private static final Queued CLIENT_LEFT = new Queued(null, null);

    private final Plugin plugin;
    private final World world;
    private final Pace pace;
    private final LoadedChunks chunks;
    private final Arrival arrival;
    /** Null if the world has another generator, such as one that was set up before this plugin had its own. */
    private final SentChunks generator;

    private final Queue<Queued> arrived = new ConcurrentLinkedQueue<>();
    private final ArrayDeque<Queued> waiting = new ArrayDeque<>();
    private final List<BlockData> palette = new ArrayList<>();
    private final Map<BlockData, Character> paletteIndex = new HashMap<>();
    /** The palette for the threads that create chunks; made when it is first needed. */
    private BlockData[] paletteArray;
    /** Chunks that were offered to the generator since the last DONE. */
    private final Set<Long> sentHere = new HashSet<>();
    private int ticksSinceArrival;
    /** The chunk of which more is to come. Socket thread only. */
    private ChunkSent unfinished;

    private boolean building;
    private long buildStarted;
    private long blocksPlaced;
    private int chunksCreated;
    private int chunksBuiltOver;
    private double slowestTickMillis;
    private double spentMillis;
    private int ticksSinceProgress;

    WorldBuilder(Plugin plugin, World world, Arrival arrival, Pace pace) {
        this.plugin = plugin;
        this.world = world;
        this.arrival = arrival;
        this.pace = pace;
        this.chunks = new LoadedChunks(plugin, world);
        this.generator = world != null && world.getGenerator() instanceof SentChunks ours ? ours : null;
    }

    // ---- Socket thread ----

    @Override
    public void handle(Request request) {
        ByteBuffer in = request.payload();
        Job job = switch (request.type()) {
            case Protocol.DEFINE_PALETTE -> definePalette(request, in);
            case Protocol.SET_BLOCKS -> new SetSection(request, in);
            case Protocol.SET_CHUNK -> setChunk(request, in);
            case Protocol.FILL_REGION -> new FillRegion(request, in);
            case Protocol.GET_SECTION -> new GetSection(request, in);
            case Protocol.GET_PLAYER_POS -> playerPosition(request, in);
            case Protocol.SET_ARRIVAL -> setArrival(request, in);
            case Protocol.SET_EXTRAS -> new ExtraJobs.Write(request, in, world, chunks);
            case Protocol.GET_EXTRAS -> new ExtraJobs.Read(request, in, world, chunks);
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
        unfinished = null;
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
            paletteArray = null;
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
        long began = System.nanoTime();
        ticksSinceArrival = arrived.isEmpty() ? ticksSinceArrival + 1 : 0;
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
        startChunks();
        TickBudget budget = new TickBudget((long) (pace.millis() * 1e6));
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
        spentMillis = (System.nanoTime() - began) / 1e6;
    }

    /** Records how long a whole server tick took, including the work of everything else on the server. */
    void tickEnded(double millis) {
        pace.tickEnded(millis, spentMillis);
        spentMillis = 0;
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
        if (chunksCreated > 0) {
            plugin.getLogger().info(chunksCreated + " chunks were created with their blocks, " + chunksBuiltOver + " existed before");
        }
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
        chunksCreated = 0;
        chunksBuiltOver = 0;
        slowestTickMillis = 0;
        ticksSinceProgress = 0;
        sentHere.clear();
        if (generator != null) {
            generator.clear();
        }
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
        private final Placing placing;
        /** Found while the section is read, beside the server's own thread; -1 if it leaves everything alone. */
        private final int highestIndex;

        SetSection(Request request, ByteBuffer in) {
            this.request = request;
            sectionX = in.getInt();
            sectionY = in.getInt();
            sectionZ = in.getInt();
            Protocol.requireSectionHorizontal(sectionX, sectionZ);
            char[] cells = Protocol.readRuns(in);
            placing = new Placing(sectionY, cells);
            int highest = -1;
            for (char cell : cells) {
                if (cell != Protocol.UNTOUCHED && cell > highest) {
                    highest = cell;
                }
            }
            highestIndex = highest;
        }

        @Override
        public void prepare() {
            chunks.request(sectionX, sectionZ);
        }

        @Override
        public boolean run(TickBudget budget) {
            if (placing.next == 0) {
                requireSection(sectionY);
                if (highestIndex >= 0) {
                    fromPalette(highestIndex);  // refuses the section before anything of it is placed
                }
                buildStarts();
            }
            Chunk chunk = chunks.get(sectionX, sectionZ);
            if (chunk == null || !placing.go(chunk, budget)) {
                return false;
            }
            request.ok(EMPTY);
            return true;
        }
    }

    /** Places one section's blocks one by one, over as many ticks as it takes. */
    private final class Placing {
        private final int sectionY;
        private final char[] cells;
        private int next;
        /** The highest block of each column when this began; air above it is air already. */
        private int[] surface;

        Placing(int sectionY, char[] cells) {
            this.sectionY = sectionY;
            this.cells = cells;
        }

        boolean go(Chunk chunk, TickBudget budget) {
            if (surface == null) {
                surface = new int[256];
                for (int i = 0; i < surface.length; i++) {
                    surface[i] = world.getHighestBlockYAt((chunk.getX() << 4) + (i & 15), (chunk.getZ() << 4) + (i >> 4),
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
            return true;
        }
    }

    private SetChunk setChunk(Request request, ByteBuffer in) {
        int x = in.getInt();
        int z = in.getInt();
        Protocol.requireSectionHorizontal(x, z);
        boolean more = in.get() != 0;
        if (unfinished != null && (unfinished.x != x || unfinished.z != z)) {
            throw new Protocol.MalformedPayload("the chunk " + unfinished.x + " " + unfinished.z + " has not been sent to its end");
        }
        ChunkSent chunk = unfinished != null ? unfinished : new ChunkSent(x, z);
        for (int left = Short.toUnsignedInt(in.getShort()); left > 0; left--) {
            chunk.blocks.add(in.getInt(), in);
        }
        unfinished = more ? chunk : null;
        return new SetChunk(request, chunk, !more);
    }

    /** A chunk on its way into the world: offered to the server's generator, or placed if it exists already. */
    private final class ChunkSent {
        private final int x;
        private final int z;
        private final ChunkBlocks blocks = new ChunkBlocks();
        private final List<Request> parts = new ArrayList<>();
        private boolean offered;
        private boolean started;
        private Refusal refusal;
        private boolean loaded;
        private Throwable problem;
        private boolean mustBePlaced;
        private int section;
        private Placing placing;

        ChunkSent(int x, int z) {
            this.x = x;
            this.z = z;
        }

        /** From here on the server finds the blocks if it creates the chunk, for whatever reason. */
        void offer() {
            offered = true;
            if (blocks.sections.isEmpty()) {
                return;  // a way to ask whether this message is known
            }
            try {
                for (ChunkBlocks.Section each : blocks.sections) {
                    requireSection(each.y());
                }
                if (blocks.highestIndex() >= 0) {
                    fromPalette(blocks.highestIndex());
                }
            } catch (Refusal wrong) {
                refusal = wrong;
                return;
            }
            buildStarts();
            if (paletteArray == null) {
                paletteArray = palette.toArray(BlockData[]::new);
            }
            blocks.setPalette(paletteArray);
            sentHere.add(Chunk.getChunkKey(x, z));
            if (generator != null) {
                generator.offer(x, z, blocks);
            }
        }

        void load() {
            started = true;
            if (refusal != null || blocks.sections.isEmpty()) {
                return;
            }
            if (generator == null) {
                mustBePlaced = true;
                chunks.request(x, z);
                return;
            }
            // Not held with a ticket: that would have twice as many chunks round it begun, all of them empty.
            world.getChunkAtAsync(x, z, true).whenComplete((chunk, wrong) -> {
                problem = wrong;
                loaded = true;
            });
        }

        /** Returns true once all of it is in the world. */
        boolean run(TickBudget budget) {
            if (refusal != null) {
                throw refusal;
            }
            if (blocks.sections.isEmpty()) {
                return true;
            }
            if (!mustBePlaced) {
                if (!loaded) {
                    return false;
                }
                if (problem != null) {
                    plugin.getLogger().log(Level.SEVERE, "Could not create chunk " + x + " " + z, problem);
                    throw new Refusal(Protocol.INTERNAL, "chunk " + x + " " + z + " cannot be created; see the server log");
                }
                if (!generator.takeBack(x, z)) {
                    blocksPlaced += blocks.filled();
                    chunksCreated++;
                    return true;
                }
                mustBePlaced = true;
                chunksBuiltOver++;
            }
            Chunk chunk = chunks.get(x, z);
            if (chunk == null) {
                return false;
            }
            for (; section < blocks.sections.size(); section++, placing = null) {
                if (placing == null) {
                    ChunkBlocks.Section next = blocks.sections.get(section);
                    placing = new Placing(next.y(), Protocol.readRuns(next.runs().duplicate()));
                }
                if (!placing.go(chunk, budget)) {
                    return false;
                }
            }
            return true;
        }
    }

    /** One message of a chunk. The last one does the work and answers all of them. */
    private final class SetChunk implements Job {
        private final Request request;
        private final ChunkSent chunk;
        private final boolean last;

        SetChunk(Request request, ChunkSent chunk, boolean last) {
            this.request = request;
            this.chunk = chunk;
            this.last = last;
        }

        @Override
        public boolean run(TickBudget budget) {
            if (!last) {
                chunk.parts.add(request);
                return true;
            }
            if (!chunk.started) {
                return false;
            }
            try {
                if (!chunk.run(budget)) {
                    return false;
                }
            } catch (Refusal refusal) {
                chunk.parts.forEach(part -> part.error(refusal.code, refusal.getMessage()));
                throw refusal;
            }
            chunk.parts.forEach(part -> part.ok(EMPTY));
            request.ok(EMPTY);
            return true;
        }
    }

    /**
     * Has the chunks at the front of the queue loaded or created. Creating a chunk also begins its neighbours, and a chunk
     * that was begun empty can no longer be filled by the generator. So all are offered at once, and each waits until those
     * round it are offered too, unless nothing more comes.
     */
    private void startChunks() {
        List<ChunkSent> ready = new ArrayList<>();
        for (Queued queued : waiting) {
            if (!(queued.job() instanceof SetChunk next)) {
                break;  // what comes before must be done first, such as a new palette
            }
            if (next.last) {
                if (!next.chunk.offered) {
                    next.chunk.offer();
                }
                ready.add(next.chunk);
            }
        }
        for (ChunkSent chunk : ready.subList(0, Math.min(ready.size(), MOST_CHUNKS_UNDER_WAY))) {
            if (!chunk.started) {
                if (ticksSinceArrival < TICKS_UNTIL_NOTHING_COMES && !neighboursAreHere(chunk)) {
                    return;
                }
                chunk.load();
            }
        }
    }

    private boolean neighboursAreHere(ChunkSent chunk) {
        for (int x = chunk.x - NEIGHBOURS_BEGUN; x <= chunk.x + NEIGHBOURS_BEGUN; x++) {
            for (int z = chunk.z - NEIGHBOURS_BEGUN; z <= chunk.z + NEIGHBOURS_BEGUN; z++) {
                // The client sends a region at a time, so those of the next one are not on their way.
                boolean sameRegion = x >> 5 == chunk.x >> 5 && z >> 5 == chunk.z >> 5;
                if (sameRegion && !sentHere.contains(Chunk.getChunkKey(x, z))) {
                    return false;
                }
            }
        }
        return true;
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
            request.ok(Protocol.writeRuns(cells));
            return true;
        }
    }
}
