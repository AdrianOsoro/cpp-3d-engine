package dev.mcworld.bridge;

import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.List;
import org.bukkit.Chunk;
import org.bukkit.World;
import org.bukkit.block.Block;

/** SET_EXTRAS and GET_EXTRAS: a list of places, done one by one for as long as the tick's budget lasts. */
abstract class ExtraJobs implements WorldBuilder.Job {
    private static final byte[] EMPTY = new byte[0];

    private final World world;
    private final LoadedChunks chunks;
    private int next;

    private ExtraJobs(World world, LoadedChunks chunks) {
        this.world = world;
        this.chunks = chunks;
    }

    abstract int size();

    abstract Extra.Place place(int index);

    abstract void act(int index, Block block);

    abstract void answer();

    @Override
    public void prepare() {
        for (int i = 0; i < size(); i++) {
            chunks.request(place(i).x() >> 4, place(i).z() >> 4);
        }
    }

    @Override
    public boolean run(TickBudget budget) {
        for (; next < size(); next++) {
            Extra.Place at = place(next);
            if (at.y() < world.getMinHeight() || at.y() >= world.getMaxHeight()) {
                throw new Refusal(Protocol.OUTSIDE_HEIGHT, "y " + at.y() + " is outside the world");
            }
            Chunk chunk = chunks.get(at.x() >> 4, at.z() >> 4);
            // These cost far more than a block, so the clock is checked before each.
            if (chunk == null || budget.isSpent()) {
                return false;
            }
            budget.takeBlock();
            act(next, chunk.getBlock(at.x() & 15, at.y(), at.z() & 15));
        }
        answer();
        return true;
    }

    static final class Write extends ExtraJobs {
        private final Request request;
        private final List<Extra.Placed> extras;

        Write(Request request, ByteBuffer in, World world, LoadedChunks chunks) {
            super(world, chunks);
            this.request = request;
            extras = Extra.readAll(in);
        }

        @Override
        int size() {
            return extras.size();
        }

        @Override
        Extra.Place place(int index) {
            return extras.get(index).place();
        }

        @Override
        void act(int index, Block block) {
            ExtraBlocks.put(block, extras.get(index).extra());
        }

        @Override
        void answer() {
            request.ok(EMPTY);
        }
    }

    static final class Read extends ExtraJobs {
        private final Request request;
        private final List<Extra.Place> places = new ArrayList<>();
        private final List<Extra.Placed> found = new ArrayList<>();

        Read(Request request, ByteBuffer in, World world, LoadedChunks chunks) {
            super(world, chunks);
            this.request = request;
            for (int left = Extra.readCount(in); left > 0; left--) {
                places.add(Extra.Place.read(in));
            }
        }

        @Override
        int size() {
            return places.size();
        }

        @Override
        Extra.Place place(int index) {
            return places.get(index);
        }

        @Override
        void act(int index, Block block) {
            found.add(new Extra.Placed(places.get(index), ExtraBlocks.get(block)));
        }

        @Override
        void answer() {
            byte[] body = Extra.writeAll(found);
            if (body.length > Protocol.MAX_FRAME_BYTES - Protocol.HEADER_BYTES) {
                throw new Refusal(Protocol.BAD_FRAME, "the answer is too long; ask for fewer places");
            }
            request.ok(body);
        }
    }
}
