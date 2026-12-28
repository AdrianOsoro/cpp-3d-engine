package dev.mcworld.bridge;

import io.papermc.paper.entity.CollarColorable;
import io.papermc.paper.entity.Leashable;
import org.bukkit.DyeColor;
import org.bukkit.entity.Cat;
import org.bukkit.entity.Entity;
import org.bukkit.entity.LivingEntity;
import org.bukkit.entity.Sittable;
import org.bukkit.entity.Tameable;
import org.bukkit.entity.Wolf;

/** How the pets of our own people hold themselves, and who holds their lead. Main thread only. */
final class Pets {
    private Pets() {}

    static boolean isPet(Entity entity) {
        return entity instanceof Tameable || entity instanceof Leashable leashable && leashable.isLeashed();
    }

    /** A collar is only seen on tame animals. It belongs to nobody, so the game lets no player give it orders. */
    static void wear(LivingEntity entity, DyeColor colour) {
        if (!(entity instanceof CollarColorable collared) || !(entity instanceof Tameable tameable)) {
            throw new Refusal(Protocol.BAD_THING, entity.getType().key() + " wears no collar");
        }
        tameable.setTamed(true);
        collared.setCollarColor(colour);
    }

    /** Returns false if this animal cannot do that. */
    static boolean set(Entity entity, LifeMessages.Posture posture, Entity holder) {
        if (posture != LifeMessages.Posture.STAND && !(entity instanceof Sittable)) {
            return false;
        }
        if (entity instanceof Sittable sittable) {
            sittable.setSitting(posture == LifeMessages.Posture.SIT);
        }
        if (entity instanceof Cat cat) {
            cat.setLyingDown(posture == LifeMessages.Posture.LIE);
        }
        if (entity instanceof Wolf wolf) {
            wolf.setInterested(posture == LifeMessages.Posture.LISTEN);
        }
        return hold(entity, holder);
    }

    static void letGo(Entity entity) {
        hold(entity, null);
    }

    private static boolean hold(Entity entity, Entity holder) {
        if (!(entity instanceof Leashable leashable)) {
            return holder == null;
        }
        Entity now = leashable.isLeashed() ? leashable.getLeashHolder() : null;
        return now == holder || leashable.setLeashHolder(holder);
    }
}
