package dev.mcworld.bridge;

/** How much work one server tick may still do. Only time counts: some blocks cost a hundred times as much as others. */
final class TickBudget {
    private static final int BLOCKS_BETWEEN_CLOCK_CHECKS = 256;

    private final long deadline;
    private int blocks;
    private boolean spent;

    TickBudget(long nanos) {
        this.deadline = System.nanoTime() + nanos;
    }

    /** Takes one block from the budget, or returns false if this tick has done enough. */
    boolean takeBlock() {
        if (++blocks % BLOCKS_BETWEEN_CLOCK_CHECKS == 0) {
            spent = spent || System.nanoTime() >= deadline;
        }
        return !spent;
    }

    boolean isSpent() {
        return spent || System.nanoTime() >= deadline;
    }
}
