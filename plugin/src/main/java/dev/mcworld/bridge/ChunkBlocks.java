package dev.mcworld.bridge;

import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.List;
import org.bukkit.Material;
import org.bukkit.block.data.BlockData;
import org.bukkit.generator.ChunkGenerator.ChunkData;

/** The sections sent for one chunk, still packed as runs. Later ones go over earlier ones. */
final class ChunkBlocks {
    record Section(int y, ByteBuffer runs) {}

    final List<Section> sections = new ArrayList<>();
    /** The highest palette index used, or -1. */
    private int highestIndex = -1;
    private BlockData[] palette;
    private volatile long filled;

    /** Checks and keeps a section. Socket thread. */
    void add(int y, ByteBuffer in) {
        int start = in.position();
        for (char cell : Protocol.readRuns(in)) {
            if (cell != Protocol.UNTOUCHED && cell > highestIndex) {
                highestIndex = cell;
            }
        }
        sections.add(new Section(y, in.slice(start, in.position() - start)));
    }

    int highestIndex() {
        return highestIndex;
    }

    /** What the indexes mean. Must be set before another thread may call {@link #fill}. */
    void setPalette(BlockData[] palette) {
        this.palette = palette;
    }

    /** How many blocks other than air {@link #fill} has set. */
    long filled() {
        return filled;
    }

    /** Writes everything into a chunk that is empty and that no other thread sees yet. */
    void fill(ChunkData chunk) {
        long count = 0;
        for (int i = 0; i < sections.size(); i++) {
            Section section = sections.get(i);
            boolean empty = sections.subList(0, i).stream().noneMatch(earlier -> earlier.y() == section.y());
            char[] cells = Protocol.readRuns(section.runs().duplicate());
            for (int cell = 0; cell < cells.length; cell++) {
                if (cells[cell] == Protocol.UNTOUCHED) {
                    continue;
                }
                BlockData data = palette[cells[cell]];
                boolean air = data.getMaterial() == Material.AIR;
                if (air && empty) {
                    continue;
                }
                chunk.setBlock(cell & 15, (section.y() << 4) + (cell >> 8), cell >> 4 & 15, data);
                count += air ? 0 : 1;
            }
        }
        filled = count;
    }
}
