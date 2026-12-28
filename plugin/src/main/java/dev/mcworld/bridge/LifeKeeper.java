package dev.mcworld.bridge;

import com.destroystokyo.paper.event.entity.EntityPathfindEvent;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Queue;
import java.util.Set;
import java.util.UUID;
import java.util.concurrent.ConcurrentLinkedQueue;
import java.util.logging.Level;
import java.util.stream.IntStream;
import org.bukkit.HeightMap;
import org.bukkit.Location;
import org.bukkit.World;
import org.bukkit.block.Block;
import org.bukkit.block.data.BlockData;
import org.bukkit.entity.BlockDisplay;
import org.bukkit.entity.Display;
import org.bukkit.entity.Entity;
import org.bukkit.entity.LivingEntity;
import org.bukkit.entity.Mob;
import org.bukkit.entity.Player;
import org.bukkit.event.EventHandler;
import org.bukkit.event.Listener;
import org.bukkit.event.entity.CreatureSpawnEvent;
import org.bukkit.event.entity.EntityBreedEvent;
import org.bukkit.event.entity.EntityChangeBlockEvent;
import org.bukkit.event.entity.EntityInteractEvent;
import org.bukkit.event.world.EntitiesLoadEvent;
import org.bukkit.plugin.Plugin;
import org.bukkit.util.Transformation;
import org.joml.Quaternionf;
import org.joml.Vector3f;

/**
 * Creates, moves and removes vehicles, people and animals as a client says. It decides nothing itself. Everything it
 * makes is left out of the saved world, carries a tag, and goes when the client disconnects or the plugin stops.
 */
final class LifeKeeper implements RequestHandler, Listener {
    private static final String TAG = "mc_world_life";
    /** Added to mobs that keep their whole mind. */
    static final String FREE_TAG = "mc_world_life_free";
    private static final int MAX_THINGS = 2048;
    private static final int MAX_ENTITIES = 16384;
    private static final int MAX_MODELS = 1024;
    private static final float VIEW_RANGE = 2; // twice the usual 64 blocks

    private static final int NOT_PLACED = 0;
    private static final int PLACED = 1;

    private static final int NO_GROUND = 0;
    private static final int GROUND = 1;
    private static final int WATER = 2;
    private static final int NOT_LOADED = 3;
    private static final int MAX_DEPTH = 32;

    /** Does as much as the budget allows and returns true once it has answered. */
    private interface Job {
        boolean run(TickBudget budget);
    }

    private record Queued(Request request, Job job) {}

    private record ReadyPart(BlockData block, Transformation shape) {}

    /** A model or a mob. A model's first part carries the others, so moving it moves them all. */
    private static final class Thing {
        final Entity root;
        final List<Entity> others;
        Location walkingTo;

        Thing(Entity root, List<Entity> others) {
            this.root = root;
            this.others = others;
        }

        boolean isHere() {
            return root.isValid();
        }
    }

    private final Plugin plugin;
    private final World world;
    private final long nanosPerTick;
    private final Queue<Queued> arrived = new ConcurrentLinkedQueue<>();
    private final ArrayDeque<Queued> waiting = new ArrayDeque<>();
    private final Map<Integer, List<ReadyPart>> models = new HashMap<>();
    private final Map<Integer, Thing> things = new HashMap<>();
    private final Map<UUID, Thing> byEntity = new HashMap<>();
    private int entityCount;

    private double tickMillis;
    private double slowestMillis;
    private int ticks;

    LifeKeeper(Plugin plugin, World world, int millisPerTick) {
        this.plugin = plugin;
        this.world = world;
        this.nanosPerTick = millisPerTick * 1_000_000L;
    }

    // ---- Socket thread ----

    @Override
    public void handle(Request request) {
        ByteBuffer in = request.payload();
        Job job = switch (request.type()) {
            case Protocol.LIST_PLAYERS -> ready(in, budget -> listPlayers(request));
            case Protocol.GET_STATUS -> ready(in, budget -> status(request));
            case Protocol.GET_GROUND -> new FindGround(request, LifeMessages.readGroundQuestions(in));
            case Protocol.DEFINE_MODEL -> defineModel(request, LifeMessages.readModel(in));
            case Protocol.SPAWN_MODELS -> new SpawnModels(request, LifeMessages.readNewModels(in));
            case Protocol.MOVE -> new Move(request, LifeMessages.readMoves(in));
            case Protocol.SPAWN_MOBS -> new SpawnMobs(request, LifeMessages.readNewMobs(in));
            case Protocol.WALK_MOBS -> new WalkMobs(request, LifeMessages.readWalks(in));
            case Protocol.REMOVE -> remove(request, LifeMessages.readIds(in));
            case Protocol.GET_PLACES -> places(request, LifeMessages.readIds(in));
            case Protocol.ACT -> act(request, LifeMessages.readActs(in));
            case Protocol.SPAWN_ITEMS -> new SpawnItems(request, LifeMessages.readNewItems(in));
            case Protocol.EFFECT -> effects(request, LifeMessages.readEffects(in));
            case Protocol.GET_CLOCK -> ready(in, budget -> clock(request));
            default -> null;
        };
        if (job == null) {
            request.error(Protocol.UNKNOWN_TYPE, "message type " + request.type() + " is not known on this port");
            return;
        }
        arrived.add(new Queued(request, job));
    }

    private static Job ready(ByteBuffer in, Job job) {
        Protocol.requireEnd(in);
        return job;
    }

    @Override
    public void disconnected() {
        // Goes through the queue so that it runs on the main thread, before anything the next client sends.
        arrived.add(new Queued(null, budget -> {
            removeAll();
            return true;
        }));
    }

    // ---- Main thread ----

    void tick() {
        for (Queued next = arrived.poll(); next != null; next = arrived.poll()) {
            waiting.add(next);
        }
        TickBudget budget = new TickBudget(Integer.MAX_VALUE, nanosPerTick);
        while (!waiting.isEmpty() && !budget.isSpent() && run(waiting.peek(), budget)) {
            waiting.poll();
        }
    }

    void tickEnded(double millis) {
        ticks++;
        tickMillis += millis;
        slowestMillis = Math.max(slowestMillis, millis);
    }

    /** Clears what a crash may have left. Nothing should be, because none of it is saved. */
    void removeLeftovers() {
        removeStrangers(world.getEntities());
    }

    void removeAll() {
        for (Thing thing : things.values()) {
            thing.others.forEach(Entity::remove);
            thing.root.remove();
        }
        things.clear();
        byEntity.clear();
        models.clear();
        entityCount = 0;
    }

    private boolean run(Queued queued, TickBudget budget) {
        try {
            return queued.job().run(budget);
        } catch (Refusal refusal) {
            queued.request().error(refusal.code, refusal.getMessage());
        } catch (RuntimeException bug) {
            plugin.getLogger().log(Level.SEVERE, "Request failed", bug);
            if (queued.request() != null) {
                queued.request().error(Protocol.INTERNAL, "internal error; see the server log");
            }
        }
        return true;
    }

    private boolean listPlayers(Request request) {
        List<Player> players = world.getPlayers();
        List<byte[]> names = players.stream().map(player -> player.getName().getBytes(StandardCharsets.UTF_8)).toList();
        int size = Short.BYTES;
        for (byte[] name : names) {
            size += Short.BYTES + name.length + 3 * Double.BYTES + 2 * Float.BYTES;
        }
        ByteBuffer out = ByteBuffer.allocate(size).putShort((short) players.size());
        for (int i = 0; i < names.size(); i++) {
            Location at = players.get(i).getLocation();
            out.putShort((short) names.get(i).length).put(names.get(i)).putDouble(at.getX()).putDouble(at.getY())
                    .putDouble(at.getZ()).putFloat(at.getYaw()).putFloat(at.getPitch());
        }
        request.ok(out.array());
        return true;
    }

    private boolean status(Request request) {
        request.ok(ByteBuffer.allocate(5 * Integer.BYTES).putInt(ticks)
                .putInt((int) (ticks == 0 ? 0 : tickMillis / ticks * 1000)).putInt((int) (slowestMillis * 1000))
                .putInt(things.size()).putInt(entityCount).array());
        ticks = 0;
        tickMillis = 0;
        slowestMillis = 0;
        return true;
    }

    private Job defineModel(Request request, LifeMessages.Model model) {
        return budget -> {
            if (model.index() >= MAX_MODELS) {
                throw new Refusal(Protocol.TOO_MANY, "models are numbered 0 to " + (MAX_MODELS - 1));
            }
            List<ReadyPart> parts = new ArrayList<>();
            for (LifeMessages.Part part : model.parts()) {
                BlockData block;
                try {
                    block = plugin.getServer().createBlockData(part.block());
                } catch (IllegalArgumentException unknown) {
                    throw new Refusal(Protocol.UNKNOWN_BLOCK, "unknown block: " + part.block());
                }
                parts.add(new ReadyPart(block, new Transformation(new Vector3f(part.offset()),
                        new Quaternionf(part.rotation()[0], part.rotation()[1], part.rotation()[2], part.rotation()[3]),
                        new Vector3f(part.size()), new Quaternionf())));
            }
            models.put(model.index(), parts);
            request.ok(new byte[0]);
            return true;
        };
    }

    private Job remove(Request request, List<Integer> ids) {
        return budget -> {
            for (int id : ids) {
                discard(id);
            }
            request.ok(new byte[0]);
            return true;
        };
    }

    private Job places(Request request, List<Integer> ids) {
        return budget -> {
            ByteBuffer out = ByteBuffer.allocate(ids.size() * (1 + 3 * Double.BYTES));
            for (int id : ids) {
                Thing thing = things.get(id);
                boolean here = thing != null && thing.isHere();
                Location at = here ? thing.root.getLocation() : null;
                boolean walking = here && thing.root instanceof Mob mob && mob.getPathfinder().hasPath();
                out.put((byte) (here ? walking ? 2 : 1 : 0)).putDouble(here ? at.getX() : 0)
                        .putDouble(here ? at.getY() : 0).putDouble(here ? at.getZ() : 0);
            }
            request.ok(out.array());
            return true;
        };
    }

    private Job act(Request request, List<LifeMessages.Act> acts) {
        return budget -> {
            byte[] results = new byte[acts.size()];
            for (int i = 0; i < results.length; i++) {
                Thing thing = things.get(acts.get(i).id());
                boolean done = thing != null && thing.isHere() && Shows.act(thing.root, acts.get(i).gesture());
                results[i] = (byte) (done ? PLACED : NOT_PLACED);
            }
            request.ok(results);
            return true;
        };
    }

    private Job effects(Request request, List<LifeMessages.Effect> effects) {
        return budget -> {
            byte[] results = new byte[effects.size()];
            for (int i = 0; i < results.length; i++) {
                LifeMessages.Effect effect = effects.get(i);
                Location at = location(effect.at(), 0, 0);
                if (isLoaded(at)) {
                    Shows.effect(world, at, effect.kind(), effect.pitch());
                    results[i] = PLACED;
                }
            }
            request.ok(results);
            return true;
        };
    }

    private boolean clock(Request request) {
        request.ok(ByteBuffer.allocate(Integer.BYTES + 1).putInt((int) world.getTime())
                .put((byte) (world.hasStorm() ? 1 : 0)).array());
        return true;
    }

    private void remember(int id, Thing thing) {
        things.put(id, thing);
        byEntity.put(thing.root.getUniqueId(), thing);
        entityCount += 1 + thing.others.size();
    }

    private void discard(int id) {
        Thing thing = things.remove(id);
        if (thing != null) {
            forget(thing);
            thing.others.forEach(Entity::remove);
            thing.root.remove();
        }
    }

    private void forget(Thing thing) {
        byEntity.remove(thing.root.getUniqueId());
        entityCount -= 1 + thing.others.size();
    }

    /** Looks before anything is made, so a refused message changes nothing. */
    private void requireNew(IntStream ids, int newEntities) {
        // Things whose chunk was unloaded are gone; their ids may be used again.
        things.values().removeIf(thing -> {
            if (!thing.isHere()) {
                forget(thing);
                thing.others.forEach(Entity::remove);
                return true;
            }
            return false;
        });
        Set<Integer> seen = new HashSet<>();
        ids.forEach(id -> {
            if (things.containsKey(id) || !seen.add(id)) {
                throw new Refusal(Protocol.BAD_THING, "id " + Integer.toUnsignedString(id) + " is in use");
            }
        });
        if (things.size() + seen.size() > MAX_THINGS || entityCount + newEntities > MAX_ENTITIES) {
            throw new Refusal(Protocol.TOO_MANY,
                    "at most " + MAX_THINGS + " things made of " + MAX_ENTITIES + " entities at a time");
        }
    }

    private Location location(LifeMessages.Place place, float yaw, float pitch) {
        if (place.y() < world.getMinHeight() || place.y() >= world.getMaxHeight()) {
            throw new Refusal(Protocol.OUTSIDE_HEIGHT, "height " + place.y() + " is outside the world");
        }
        return new Location(world, place.x(), place.y(), place.z(), yaw, pitch);
    }

    private boolean isLoaded(Location at) {
        return world.isChunkLoaded(at.getBlockX() >> 4, at.getBlockZ() >> 4);
    }

    private final class SpawnModels implements Job {
        private final Request request;
        private final List<LifeMessages.NewModel> wanted;
        private final byte[] results;
        private int next;

        SpawnModels(Request request, List<LifeMessages.NewModel> wanted) {
            this.request = request;
            this.wanted = wanted;
            this.results = new byte[wanted.size()];
        }

        @Override
        public boolean run(TickBudget budget) {
            if (next == 0) {
                int entities = 0;
                for (LifeMessages.NewModel one : wanted) {
                    List<ReadyPart> parts = models.get(one.model());
                    if (parts == null) {
                        throw new Refusal(Protocol.BAD_THING, "model " + one.model() + " is not defined");
                    }
                    location(one.at(), 0, 0);
                    entities += parts.size();
                }
                requireNew(wanted.stream().mapToInt(LifeMessages.NewModel::id), entities);
            }
            for (; next < wanted.size(); next++) {
                if (budget.isSpent()) {
                    return false;
                }
                LifeMessages.NewModel one = wanted.get(next);
                Location at = location(one.at(), one.yaw(), one.pitch());
                results[next] = NOT_PLACED;
                if (isLoaded(at)) {
                    remember(one.id(), build(models.get(one.model()), at));
                    results[next] = PLACED;
                }
            }
            request.ok(results);
            return true;
        }

        private Thing build(List<ReadyPart> parts, Location at) {
            BlockDisplay root = display(parts.getFirst(), at);
            List<Entity> others = new ArrayList<>();
            for (ReadyPart part : parts.subList(1, parts.size())) {
                BlockDisplay other = display(part, at);
                root.addPassenger(other);
                others.add(other);
            }
            return new Thing(root, others);
        }

        private BlockDisplay display(ReadyPart part, Location at) {
            return world.spawn(at, BlockDisplay.class, display -> {
                display.addScoreboardTag(TAG);
                display.setPersistent(false);
                display.setBlock(part.block());
                display.setTransformation(part.shape());
                display.setViewRange(VIEW_RANGE);
            });
        }
    }

    private final class SpawnItems implements Job {
        private final Request request;
        private final List<LifeMessages.NewItem> wanted;
        private final byte[] results;
        private int next;

        SpawnItems(Request request, List<LifeMessages.NewItem> wanted) {
            this.request = request;
            this.wanted = wanted;
            this.results = new byte[wanted.size()];
        }

        @Override
        public boolean run(TickBudget budget) {
            if (next == 0) {
                for (LifeMessages.NewItem one : wanted) {
                    location(one.at(), 0, 0);
                    MobFactory.item(one.item());
                }
                requireNew(wanted.stream().mapToInt(LifeMessages.NewItem::id), wanted.size());
            }
            for (; next < wanted.size(); next++) {
                if (budget.isSpent()) {
                    return false;
                }
                LifeMessages.NewItem one = wanted.get(next);
                Location at = location(one.at(), one.yaw(), one.pitch());
                if (isLoaded(at)) {
                    remember(one.id(), new Thing(Shows.item(at, one, TAG), List.of()));
                    results[next] = PLACED;
                }
            }
            request.ok(results);
            return true;
        }
    }

    private final class SpawnMobs implements Job {
        private final Request request;
        private final List<LifeMessages.NewMob> wanted;
        private final byte[] results;
        private final List<Class<? extends LivingEntity>> types = new ArrayList<>();
        private int next;

        SpawnMobs(Request request, List<LifeMessages.NewMob> wanted) {
            this.request = request;
            this.wanted = wanted;
            this.results = new byte[wanted.size()];
        }

        @Override
        public boolean run(TickBudget budget) {
            if (types.isEmpty()) {
                requireNew(wanted.stream().mapToInt(LifeMessages.NewMob::id), wanted.size());
                for (LifeMessages.NewMob one : wanted) {
                    location(one.at(), 0, 0);
                    types.add(MobFactory.check(one));
                }
            }
            for (; next < wanted.size(); next++) {
                if (budget.isSpent()) {
                    return false;
                }
                LifeMessages.NewMob one = wanted.get(next);
                Location at = location(one.at(), one.yaw(), 0);
                String ride = one.options().get("ride");
                Thing mount = ride == null ? null : things.get(MobFactory.rideOn(ride));
                results[next] = NOT_PLACED;
                if (isLoaded(at) && (ride == null || mount != null && mount.isHere())) {
                    Entity entity = spawnOrUndo(types.get(next), one, at);
                    if (mount != null) {
                        mount.root.addPassenger(entity);
                    }
                    remember(one.id(), new Thing(entity, List.of()));
                    results[next] = PLACED;
                }
            }
            request.ok(results);
            return true;
        }

        /** Variants are only checked while a mob is made; if one is wrong, the mobs before it go as well. */
        private Entity spawnOrUndo(Class<? extends LivingEntity> type, LifeMessages.NewMob one, Location at) {
            try {
                return MobFactory.spawn(type, one, at, TAG);
            } catch (Refusal refusal) {
                for (int i = 0; i < next; i++) {
                    if (results[i] == PLACED) {
                        discard(wanted.get(i).id());
                    }
                }
                throw refusal;
            }
        }
    }

    private final class Move implements Job {
        private final Request request;
        private final LifeMessages.Moves moves;
        private final byte[] results;
        private int next;

        Move(Request request, LifeMessages.Moves moves) {
            this.request = request;
            this.moves = moves;
            this.results = new byte[moves.steps().size()];
        }

        @Override
        public boolean run(TickBudget budget) {
            for (; next < results.length; next++) {
                if (budget.isSpent()) {
                    return false;
                }
                LifeMessages.Step step = moves.steps().get(next);
                Location to = location(step.to(), step.yaw(), step.pitch());
                Thing thing = things.get(step.id());
                // A thing must not wander into a chunk that is not loaded: it would be lost there.
                boolean possible = thing != null && thing.isHere() && isLoaded(to);
                if (possible) {
                    go(thing, to);
                }
                results[next] = (byte) (possible ? PLACED : NOT_PLACED);
            }
            request.ok(results);
            return true;
        }

        private void go(Thing thing, Location to) {
            if (thing.root instanceof Display) {
                smooth(thing.root);
                thing.others.forEach(this::smooth);
            }
            thing.root.teleport(to);
            if (thing.root instanceof LivingEntity living) {
                living.setBodyYaw(to.getYaw());
            }
            for (Entity other : thing.others) {
                if (other.getYaw() != thing.root.getYaw() || other.getPitch() != thing.root.getPitch()) {
                    other.setRotation(to.getYaw(), to.getPitch());
                }
            }
            for (Entity rider : thing.root.getPassengers()) {
                if (rider instanceof LivingEntity living) {
                    living.setRotation(to.getYaw(), 0);
                    living.setBodyYaw(to.getYaw());
                }
            }
        }

        private void smooth(Entity entity) {
            if (entity instanceof Display display && display.getTeleportDuration() != moves.ticks()) {
                display.setTeleportDuration(moves.ticks());
            }
        }
    }

    private final class WalkMobs implements Job {
        private final Request request;
        private final List<LifeMessages.Walk> walks;
        private final byte[] results;
        private int next;

        WalkMobs(Request request, List<LifeMessages.Walk> walks) {
            this.request = request;
            this.walks = walks;
            this.results = new byte[walks.size()];
        }

        @Override
        public boolean run(TickBudget budget) {
            for (; next < results.length; next++) {
                if (budget.isSpent()) {
                    return false;
                }
                LifeMessages.Walk walk = walks.get(next);
                Location to = location(walk.to(), 0, 0);
                Thing thing = things.get(walk.id());
                results[next] = NOT_PLACED;
                if (thing != null && thing.isHere() && thing.root instanceof Mob mob && isLoaded(to)) {
                    thing.walkingTo = to;
                    results[next] = (byte) (mob.getPathfinder().moveTo(to, walk.speed()) ? PLACED : NOT_PLACED);
                }
            }
            request.ok(results);
            return true;
        }
    }

    private final class FindGround implements Job {
        private static final int BYTES_BESIDES_NAME = 1 + Float.BYTES + 2 + Short.BYTES;
        private final Request request;
        private final LifeMessages.GroundQuestions questions;
        private final List<byte[]> answers = new ArrayList<>();

        FindGround(Request request, LifeMessages.GroundQuestions questions) {
            this.request = request;
            this.questions = questions;
        }

        @Override
        public boolean run(TickBudget budget) {
            while (answers.size() < questions.columns().size()) {
                if (budget.isSpent()) {
                    return false;
                }
                answers.add(answer(questions.columns().get(answers.size())));
            }
            ByteBuffer out = ByteBuffer.allocate(answers.stream().mapToInt(answer -> answer.length).sum());
            answers.forEach(out::put);
            request.ok(out.array());
            return true;
        }

        private byte[] answer(LifeMessages.Column column) {
            if (!world.isChunkLoaded(column.x() >> 4, column.z() >> 4)) {
                return encode(NOT_LOADED, 0, 0, false, "");
            }
            int highest = world.getHighestBlockYAt(column.x(), column.z(), HeightMap.MOTION_BLOCKING_NO_LEAVES);
            if (questions.reach() == 0) {
                return look(column.x(), highest, column.z(), true);
            }
            for (int away = 0; away <= questions.reach(); away++) {
                for (int y : away == 0 ? new int[] {column.y()} : new int[] {column.y() + away, column.y() - away}) {
                    byte[] found = look(column.x(), y - 1, column.z(), y > highest);
                    if (found[0] != NO_GROUND) {
                        return found;
                    }
                }
            }
            return encode(NO_GROUND, 0, 0, false, "");
        }

        /** Can one stand on, or float at the top of, the block at this height? */
        private byte[] look(int x, int y, int z, boolean openSky) {
            if (y < world.getMinHeight() || y >= world.getMaxHeight() - 2) {
                return encode(NO_GROUND, 0, 0, false, "");
            }
            Block block = world.getBlockAt(x, y, z);
            Block above = world.getBlockAt(x, y + 1, z);
            boolean room = above.isPassable() && !above.isLiquid() && world.getBlockAt(x, y + 2, z).isPassable();
            String name = block.getType().getKey().getKey();
            if (!room) {
                return encode(NO_GROUND, 0, 0, false, "");
            }
            if (block.isLiquid()) {
                int depth = 1;
                while (depth < MAX_DEPTH && y - depth >= world.getMinHeight() && world.getBlockAt(x, y - depth, z).isLiquid()) {
                    depth++;
                }
                return encode(WATER, y + 1, depth, openSky, name);
            }
            if (block.isPassable()) {
                return encode(NO_GROUND, 0, 0, false, "");
            }
            return encode(GROUND, block.getBoundingBox().getMaxY(), 0, openSky, name);
        }

        private static byte[] encode(int kind, double height, int depth, boolean openSky, String name) {
            byte[] text = name.getBytes(StandardCharsets.UTF_8);
            return ByteBuffer.allocate(BYTES_BESIDES_NAME + text.length).put((byte) kind).putFloat((float) height)
                    .put((byte) depth).put((byte) (openSky ? 1 : 0)).putShort((short) text.length).put(text).array();
        }
    }

    // ---- Keeping them from doing anything we did not ask for ----

    /** Villagers and some animals plan walks of their own even without goals; only ours are allowed. */
    @EventHandler
    public void onPathfind(EntityPathfindEvent event) {
        Thing thing = byEntity.get(event.getEntity().getUniqueId());
        if (thing == null || !(thing.root instanceof Mob)) {
            return;
        }
        Location wanted = thing.walkingTo;
        boolean ours = wanted != null && event.getLoc().distanceSquared(wanted) < 4;
        if (!ours && !thing.root.getScoreboardTags().contains(FREE_TAG)) {
            event.setCancelled(true);
        }
    }

    @EventHandler
    public void onChangeBlock(EntityChangeBlockEvent event) {
        if (isOurs(event.getEntity())) {
            event.setCancelled(true);
        }
    }

    @EventHandler
    public void onTrample(EntityInteractEvent event) {
        if (isOurs(event.getEntity())) {
            event.setCancelled(true);
        }
    }

    @EventHandler
    public void onBreed(EntityBreedEvent event) {
        if (isOurs(event.getMother()) || isOurs(event.getFather())) {
            event.setCancelled(true);
        }
    }

    /** Frightened villagers would call up iron golems that nobody removes. */
    @EventHandler
    public void onSpawn(CreatureSpawnEvent event) {
        if (!things.isEmpty() && event.getSpawnReason() == CreatureSpawnEvent.SpawnReason.VILLAGE_DEFENSE) {
            event.setCancelled(true);
        }
    }

    @EventHandler
    public void onEntitiesLoad(EntitiesLoadEvent event) {
        removeStrangers(event.getEntities());
    }

    private static void removeStrangers(List<Entity> entities) {
        for (Entity entity : entities) {
            if (isOurs(entity)) {
                entity.remove();
            }
        }
    }

    private static boolean isOurs(Entity entity) {
        return entity.getScoreboardTags().contains(TAG);
    }
}
