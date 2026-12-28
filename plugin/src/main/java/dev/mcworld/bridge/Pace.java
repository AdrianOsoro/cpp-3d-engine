package dev.mcworld.bridge;

/** How long building may take in the next tick: less while the rest of the server has much to do. */
final class Pace {
    private static final double LEAST_MILLIS = 3;  // so that a build always gets on
    /** How much the newest tick counts. Lower would be steadier, higher quicker to give way. */
    private static final double NEWEST = 0.1;

    private final double mostMillis;
    private final double wholeTickMillis;
    private double othersMillis;

    /** Building takes {@code most} a tick, and less when a tick would otherwise be longer than {@code wholeTick}. */
    Pace(double mostMillis, double wholeTickMillis) {
        this.mostMillis = mostMillis;
        this.wholeTickMillis = wholeTickMillis;
    }

    double millis() {
        return Math.min(mostMillis, Math.max(LEAST_MILLIS, wholeTickMillis - othersMillis));
    }

    void tickEnded(double tickMillis, double buildingMillis) {
        othersMillis += NEWEST * (Math.max(0, tickMillis - buildingMillis) - othersMillis);
    }
}
