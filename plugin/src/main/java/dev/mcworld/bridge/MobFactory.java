package dev.mcworld.bridge;

import com.destroystokyo.paper.entity.ai.Goal;
import com.destroystokyo.paper.entity.ai.GoalKey;
import com.destroystokyo.paper.entity.ai.MobGoals;
import com.destroystokyo.paper.entity.ai.VanillaGoal;
import io.papermc.paper.datacomponent.item.ResolvableProfile;
import io.papermc.paper.registry.RegistryAccess;
import io.papermc.paper.registry.RegistryKey;
import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import net.kyori.adventure.key.Key;
import net.kyori.adventure.text.Component;
import org.bukkit.Bukkit;
import org.bukkit.Color;
import org.bukkit.Keyed;
import org.bukkit.Location;
import org.bukkit.Material;
import org.bukkit.NamespacedKey;
import org.bukkit.Registry;
import org.bukkit.attribute.Attribute;
import org.bukkit.attribute.AttributeInstance;
import org.bukkit.DyeColor;
import org.bukkit.entity.Ageable;
import org.bukkit.entity.Cat;
import org.bukkit.entity.Chicken;
import org.bukkit.entity.Cow;
import org.bukkit.entity.Entity;
import org.bukkit.entity.EntityType;
import org.bukkit.entity.Fox;
import org.bukkit.entity.Frog;
import org.bukkit.entity.Horse;
import org.bukkit.entity.LivingEntity;
import org.bukkit.entity.Llama;
import org.bukkit.entity.Mannequin;
import org.bukkit.entity.Mob;
import org.bukkit.entity.Parrot;
import org.bukkit.entity.Pig;
import org.bukkit.entity.Rabbit;
import org.bukkit.entity.Sheep;
import org.bukkit.entity.TropicalFish;
import org.bukkit.entity.Villager;
import org.bukkit.entity.WanderingTrader;
import org.bukkit.entity.Wolf;
import org.bukkit.event.entity.CreatureSpawnEvent.SpawnReason;
import org.bukkit.inventory.EquipmentSlot;
import org.bukkit.inventory.ItemStack;
import org.bukkit.inventory.meta.LeatherArmorMeta;
import org.bukkit.profile.PlayerTextures;

/** Turns a mob's name and options into an entity. Main thread only. */
final class MobFactory {
    /** What a mob with a limited mind keeps doing by itself. */
    private static final Set<GoalKey<?>> KEPT = Set.of(VanillaGoal.FLOAT, VanillaGoal.FOX_FLOAT,
            VanillaGoal.LOOK_AT_PLAYER, VanillaGoal.FOX_LOOK_AT_PLAYER, VanillaGoal.RANDOM_LOOK_AROUND);
    private static final Map<String, EquipmentSlot> SLOTS = Map.of("hand", EquipmentSlot.HAND, "offhand",
            EquipmentSlot.OFF_HAND, "head", EquipmentSlot.HEAD, "chest", EquipmentSlot.CHEST, "legs", EquipmentSlot.LEGS,
            "feet", EquipmentSlot.FEET);

    private MobFactory() {}

    /** Checks everything that can be wrong with a request, so that a refused message leaves nothing behind. */
    static Class<? extends LivingEntity> check(LifeMessages.NewMob mob) {
        NamespacedKey key = NamespacedKey.fromString(mob.type());
        EntityType type = key == null ? null : Registry.ENTITY_TYPE.get(key);
        if (type == null || !type.isSpawnable() || type.getEntityClass() == null
                || !LivingEntity.class.isAssignableFrom(type.getEntityClass())) {
            throw new Refusal(Protocol.BAD_THING, "not a mob: " + mob.type());
        }
        Class<? extends LivingEntity> living = type.getEntityClass().asSubclass(LivingEntity.class);
        mob.options().forEach((option, value) -> {
            if (SLOTS.containsKey(option)) {
                item(value);
            } else if (option.equals("scale")) {
                scale(value);
            } else if (option.equals("ride")) {
                rideOn(value);
            } else if (option.equals("collar")) {
                choice(DyeColor.class, value);
            } else if (option.equals("profession")) {
                named(Registry.VILLAGER_PROFESSION, value);
            }
        });
        return living;
    }

    static Entity spawn(Class<? extends LivingEntity> type, LifeMessages.NewMob mob, Location at, String tag) {
        return at.getWorld().spawn(at, type, SpawnReason.CUSTOM, false, entity -> {
            entity.addScoreboardTag(tag);
            prepare(entity, mob);
        });
    }

    /** The id of the thing to sit on. */
    static int rideOn(String value) {
        try {
            return Integer.parseUnsignedInt(value);
        } catch (NumberFormatException wrong) {
            throw new Refusal(Protocol.BAD_THING, "not an id to ride on: " + value);
        }
    }

    private static void prepare(LivingEntity entity, LifeMessages.NewMob mob) {
        Map<String, String> options = mob.options();
        entity.setPersistent(false);
        entity.setInvulnerable(true);
        entity.setCanPickupItems(false);
        entity.setCollidable(false);
        if (options.containsKey("variant")) {
            setVariant(entity, options.get("variant"));
        }
        if (entity instanceof Ageable ageable) {
            if (Boolean.parseBoolean(options.get("baby"))) {
                ageable.setBaby();
            } else {
                ageable.setAdult();
            }
        }
        if (entity instanceof Villager villager && options.containsKey("profession")) {
            villager.setProfession(named(Registry.VILLAGER_PROFESSION, options.get("profession")));
            villager.setVillagerExperience(1); // otherwise it gives up the job when it finds no workplace
        }
        if (entity instanceof WanderingTrader trader) {
            trader.setDespawnDelay(0);
        }
        if (entity instanceof Chicken chicken) {
            chicken.setEggLayTime(Integer.MAX_VALUE); // eggs would stay in the world
        }
        if (options.containsKey("collar")) {
            Pets.wear(entity, choice(DyeColor.class, options.get("collar")));
        }
        if (options.containsKey("scale")) {
            AttributeInstance scale = entity.getAttribute(Attribute.SCALE);
            if (scale != null) {
                scale.setBaseValue(scale(options.get("scale")));
            }
        }
        if (options.containsKey("name")) {
            entity.customName(Component.text(options.get("name")));
        }
        if (entity.getEquipment() != null) {
            SLOTS.forEach((option, slot) -> {
                if (options.containsKey(option)) {
                    entity.getEquipment().setItem(slot, item(options.get(option)));
                }
            });
        }
        if (entity instanceof Mannequin mannequin) {
            mannequin.setDescription(null);
            mannequin.setImmovable(true);
            mannequin.setGravity(false);
        }
        if (entity instanceof Mob living) {
            living.setPersistenceRequired(true); // it must not vanish by itself when no player is near
            switch (mob.mind()) {
                case NONE -> living.setAI(false);
                case LIMITED -> limitMind(living);
                case FULL -> living.addScoreboardTag(LifeKeeper.FREE_TAG);
            }
        }
    }

    private static void limitMind(Mob mob) {
        MobGoals goals = Bukkit.getMobGoals();
        List<Goal<Mob>> all = new ArrayList<>(goals.getAllGoals(mob));
        for (Goal<Mob> goal : all) {
            if (!KEPT.contains(goal.getKey())) {
                goals.removeGoal(mob, goal);
            }
        }
    }

    private static void setVariant(LivingEntity entity, String name) {
        switch (entity) {
            case Mannequin it -> it.setProfile(skin(name));
            case Villager it -> it.setVillagerType(named(Registry.VILLAGER_TYPE, name));
            case Cat it -> it.setCatType(named(registry(RegistryKey.CAT_VARIANT), name));
            case Wolf it -> it.setVariant(named(registry(RegistryKey.WOLF_VARIANT), name));
            case Frog it -> it.setVariant(named(registry(RegistryKey.FROG_VARIANT), name));
            case Cow it -> it.setVariant(named(registry(RegistryKey.COW_VARIANT), name));
            case Pig it -> it.setVariant(named(registry(RegistryKey.PIG_VARIANT), name));
            case Chicken it -> it.setVariant(named(registry(RegistryKey.CHICKEN_VARIANT), name));
            case Sheep it -> it.setColor(choice(DyeColor.class, name));
            case Horse it -> it.setColor(choice(Horse.Color.class, name));
            case Llama it -> it.setColor(choice(Llama.Color.class, name));
            case Parrot it -> it.setVariant(choice(Parrot.Variant.class, name));
            case Fox it -> it.setFoxType(choice(Fox.Type.class, name));
            case Rabbit it -> it.setRabbitType(choice(Rabbit.Type.class, name));
            case TropicalFish it -> it.setBodyColor(choice(DyeColor.class, name));
            default -> throw new Refusal(Protocol.BAD_THING, entity.getType().key() + " has no variants");
        }
    }

    /** One of the game's own skins, such as "wide/kai" or "slim/zuri". */
    private static ResolvableProfile skin(String name) {
        if (!name.matches("(wide|slim)/[a-z]+")) {
            throw new Refusal(Protocol.BAD_THING, "a skin looks like wide/kai, not " + name);
        }
        return ResolvableProfile.resolvableProfile().skinPatch(patch -> patch.body(Key.key("entity/player/" + name))
                .model(name.startsWith("slim") ? PlayerTextures.SkinModel.SLIM : PlayerTextures.SkinModel.CLASSIC)).build();
    }

    private static <T extends Keyed> T named(Registry<T> registry, String name) {
        NamespacedKey key = NamespacedKey.fromString(name);
        T found = key == null ? null : registry.get(key);
        if (found == null) {
            throw new Refusal(Protocol.BAD_THING, "unknown variant or profession: " + name);
        }
        return found;
    }

    private static <T extends Enum<T>> T choice(Class<T> type, String name) {
        try {
            return Enum.valueOf(type, name.toUpperCase(Locale.ROOT));
        } catch (IllegalArgumentException unknown) {
            throw new Refusal(Protocol.BAD_THING, "unknown variant: " + name);
        }
    }

    private static <T extends Keyed> Registry<T> registry(RegistryKey<T> key) {
        return RegistryAccess.registryAccess().getRegistry(key);
    }

    /** An item's name, for leather clothes also with a colour: leather_boots#aa3322. */
    private static ItemStack item(String text) {
        String[] parts = text.split("#", 2);
        Material material = Material.matchMaterial(parts[0]);
        if (material == null || !material.isItem()) {
            throw new Refusal(Protocol.BAD_THING, "unknown item: " + text);
        }
        ItemStack item = new ItemStack(material);
        if (parts.length == 2) {
            if (!parts[1].matches("[0-9a-fA-F]{6}") || !(item.getItemMeta() instanceof LeatherArmorMeta)) {
                throw new Refusal(Protocol.BAD_THING, "only leather clothes take a colour, such as #aa3322: " + text);
            }
            item.editMeta(LeatherArmorMeta.class, meta -> meta.setColor(Color.fromRGB(Integer.parseInt(parts[1], 16))));
        }
        return item;
    }

    private static double scale(String text) {
        try {
            double scale = Double.parseDouble(text);
            if (scale >= 0.1 && scale <= 4) {
                return scale;
            }
        } catch (NumberFormatException wrong) {
            // Refused below.
        }
        throw new Refusal(Protocol.BAD_THING, "a scale is from 0.1 to 4, not " + text);
    }
}
