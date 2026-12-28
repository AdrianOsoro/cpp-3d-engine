package dev.mcworld.bridge;

import org.bukkit.Location;
import org.bukkit.Particle;
import org.bukkit.Sound;
import org.bukkit.SoundCategory;
import org.bukkit.World;
import org.bukkit.entity.Entity;
import org.bukkit.entity.ItemDisplay;
import org.bukkit.entity.LivingEntity;
import org.bukkit.entity.Mannequin;
import org.bukkit.entity.Pose;
import org.bukkit.util.Transformation;
import org.joml.Quaternionf;
import org.joml.Vector3f;

/** The small things that make people look busy: gestures, goods on show, smoke and sounds. Main thread only. */
final class Shows {
    private static final double SEEN_FROM = 40; // particles, in blocks
    private static final float ITEM_VIEW_RANGE = 0.6f; // of the usual 64 blocks; goods are small

    private Shows() {}

    /** Returns false if this kind of thing cannot do that. */
    static boolean act(Entity entity, LifeMessages.Gesture gesture) {
        if (!(entity instanceof LivingEntity living)) {
            return false;
        }
        switch (gesture) {
            case SWING -> living.swingMainHand();
            case SWING_OFF_HAND -> living.swingOffHand();
            case STAND -> pose(living, Pose.STANDING);
            case CROUCH -> pose(living, Pose.SNEAKING);
            case LIE -> pose(living, Pose.SLEEPING);
        }
        return true;
    }

    private static void pose(LivingEntity living, Pose pose) {
        if (living instanceof Mannequin) {
            living.setPose(pose, true);
        }
    }

    static ItemDisplay item(Location at, LifeMessages.NewItem item, String tag) {
        return at.getWorld().spawn(at, ItemDisplay.class, display -> {
            display.addScoreboardTag(tag);
            display.setPersistent(false);
            display.setItemStack(MobFactory.item(item.item()));
            display.setItemDisplayTransform(ItemDisplay.ItemDisplayTransform.FIXED);
            display.setTransformation(new Transformation(new Vector3f(), new Quaternionf(),
                    new Vector3f(item.scale()), new Quaternionf()));
            display.setViewRange(ITEM_VIEW_RANGE);
        });
    }

    static void effect(World world, Location at, LifeMessages.EffectKind kind, float pitch) {
        switch (kind) {
            case SMOKE -> particles(world, Particle.CAMPFIRE_COSY_SMOKE, at, 1, 0.1, 0.01);
            case STEAM -> particles(world, Particle.WHITE_SMOKE, at, 3, 0.15, 0.01);
            case SPARKS -> {
                particles(world, Particle.CRIT, at, 5, 0.15, 0.1);
                sound(world, at, Sound.BLOCK_ANVIL_USE, 0.12f, pitch);
            }
            case MUSIC -> {
                particles(world, Particle.NOTE, at, 1, 0.3, 1);
                sound(world, at, Sound.BLOCK_NOTE_BLOCK_GUITAR, 0.6f, pitch);
            }
            case SIZZLE -> sound(world, at, Sound.BLOCK_SMOKER_SMOKE, 0.5f, pitch);
            case KNOCK -> sound(world, at, Sound.BLOCK_WOOD_HIT, 0.4f, pitch);
            case SWEEP -> sound(world, at, Sound.ITEM_BRUSH_BRUSHING_GENERIC, 0.3f, pitch);
        }
    }

    private static void particles(World world, Particle particle, Location at, int count, double spread, double speed) {
        particle.builder().location(at).count(count).offset(spread, spread, spread).speed(speed)
                .receivers((int) SEEN_FROM, true).spawn();
    }

    private static void sound(World world, Location at, Sound sound, float volume, float pitch) {
        world.playSound(at, sound, SoundCategory.NEUTRAL, volume, pitch);
    }
}
