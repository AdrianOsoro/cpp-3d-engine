package dev.mcworld.bridge;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertTrue;

import org.junit.jupiter.api.Test;

class PaceTest {
    private static double after(Pace pace, int ticks, double others) {
        for (int i = 0; i < ticks; i++) {
            double building = pace.millis();
            pace.tickEnded(others + building, building);
        }
        return pace.millis();
    }

    @Test
    void givesWayToEverythingElse() {
        Pace pace = new Pace(25, 35);
        assertEquals(25, pace.millis());
        assertEquals(25, after(pace, 200, 5));
        assertEquals(17, after(pace, 200, 18), 0.1);  // so a whole tick takes 35
        assertEquals(3, after(pace, 200, 60));  // never nothing
        assertEquals(25, after(pace, 200, 5));
    }

    @Test
    void oneLongTickChangesLittle() {
        Pace pace = new Pace(25, 35);
        after(pace, 200, 5);
        assertTrue(after(pace, 1, 100) > 20);
    }
}
