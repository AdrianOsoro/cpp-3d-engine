package dev.mcworld.bridge;

/** How much work one server tick may still do: a number of blocks and a deadline, whichever ends first. */
final class TickBudget {
    private static final int BLOCKS_BETWEEN_CLOCK_CHECKS = 256;

    private final long deadline;
    private int blocksLeft;

    TickBudget(int blocks, long nanos) {
        this.blocksLeft = blocks;
        this.deadline = System.nanoTime() + nanos;
    }

    /** Takes one block from the budget, or returns false if this tick has done enough. */
    boolean takeBlock() {
        if (blocksLeft <= 0) {
            return false;
        }
        blocksLeft--;
        if (blocksLeft % BLOCKS_BETWEEN_CLOCK_CHECKS == 0 && System.nanoTime() >= deadline) {
            blocksLeft = 0;
        }
        return true;
    }

    /** Takes a whole section at once, for reads. It may overdraw, which only ends the tick. */
    void takeSection() {
        blocksLeft -= Protocol.SECTION_CELLS;
    }

    boolean isSpent() {
        return blocksLeft <= 0 || System.nanoTime() >= deadline;
    }
}
