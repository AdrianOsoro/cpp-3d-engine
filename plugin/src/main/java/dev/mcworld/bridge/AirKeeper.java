package dev.mcworld.bridge;

import io.papermc.paper.math.Position;
import io.papermc.paper.world.WorldClock;
import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.UUID;
import java.util.function.IntFunction;
import org.bukkit.ChunkSnapshot;
import org.bukkit.Color;
import org.bukkit.FireworkEffect;
import org.bukkit.GameRules;
import org.bukkit.HeightMap;
import org.bukkit.Location;
import org.bukkit.Material;
import org.bukkit.NamespacedKey;
import org.bukkit.Particle;
import org.bukkit.Registry;
import org.bukkit.Sound;
import org.bukkit.SoundCategory;
import org.bukkit.World;
import org.bukkit.WeatherType;
import org.bukkit.block.data.BlockData;
import org.bukkit.entity.Display;
import org.bukkit.entity.Entity;
import org.bukkit.entity.Firework;
import org.bukkit.entity.Player;
import org.bukkit.event.EventHandler;
import org.bukkit.event.Listener;
import org.bukkit.event.entity.EntityDamageByEntityEvent;
import org.bukkit.event.player.PlayerQuitEvent;
import org.bukkit.inventory.meta.FireworkMeta;
import org.bukkit.plugin.Plugin;

/**
 * Plays sounds, shows particles and sets the sky as a client says. It decides nothing itself, changes no block of the
 * world, and puts everything back when the client disconnects.
 */
final class AirKeeper implements Listener {
    private static final int MAX_SHOWN_BLOCKS = 16384; // for one player
    private static final int MAX_WALL_DISTANCE = 16;
    private static final int BYTES_PER_FOUND = 1 + Short.BYTES;
    private static final Display.Brightness SHINING = new Display.Brightness(15, 15);

    private static final int AS_THE_WORLD = 0;
    private static final int CLEAR = 1;

    private final Plugin plugin;
    private final World world;
    private final String tag;
    /** All entities of a moving thing, its root first; empty if there is no such thing. */
    private final IntFunction<List<Entity>> thing;

    private final Map<UUID, Set<Position>> shown = new HashMap<>();
    private Float usualRate;
    private Boolean usuallyAdvances;
    private Boolean weatherAdvances;

    AirKeeper(Plugin plugin, World world, String tag, IntFunction<List<Entity>> thing) {
        this.plugin = plugin;
        this.world = world;
        this.tag = tag;
        this.thing = thing;
    }

    /** What to do on the main thread for this message, or null if it is not one of ours. */
    Runnable read(Request request) {
        ByteBuffer in = request.payload();
        return switch (request.type()) {
            case Protocol.PLAY_SOUNDS -> later(request, AirMessages.readSounds(in), this::play);
            case Protocol.SHOW_PARTICLES -> later(request, AirMessages.readParticles(in), this::show);
            case Protocol.SET_SKY -> later(request, AirMessages.readSky(in), this::setSky);
            case Protocol.SET_WEATHER -> later(request, AirMessages.readWeather(in), this::setWeather);
            case Protocol.BURST_FIREWORKS -> later(request, AirMessages.readBursts(in), this::burst);
            case Protocol.STRIKE_LIGHTNING -> later(request, AirMessages.readPlaces(in), this::strike);
            case Protocol.SHOW_BLOCKS -> later(request, AirMessages.readShownBlocks(in), this::showBlocks);
            case Protocol.SHINE -> later(request, AirMessages.readShine(in), this::shine);
            case Protocol.FIND_BLOCKS -> {
                AirMessages.Search search = AirMessages.readSearch(in);
                yield () -> find(request, search);
            }
            default -> null;
        };
    }

    private interface Action<T> {
        byte[] run(T message);
    }

    private static <T> Runnable later(Request request, T message, Action<T> action) {
        return () -> request.ok(action.run(message));
    }

    /** Puts back what was changed. Main thread only. */
    void reset() {
        WorldClock clock = world.getDefaultClock();
        if (usualRate != null && clock != null) {
            world.setClockRate(clock, usualRate);
            world.setGameRule(GameRules.ADVANCE_TIME, usuallyAdvances);
            world.setGameRule(GameRules.ADVANCE_WEATHER, weatherAdvances);
            usualRate = null;
        }
        for (Player player : world.getPlayers()) {
            player.resetPlayerWeather();
            Set<Position> cells = shown.get(player.getUniqueId());
            if (cells != null) {
                sendReal(player, cells);
            }
        }
        shown.clear();
    }

    private Player here(String name) {
        Player player = plugin.getServer().getPlayerExact(name);
        return player != null && player.getWorld().equals(world) ? player : null;
    }

    private static byte[] done(boolean yes) {
        return new byte[] {(byte) (yes ? 1 : 0)};
    }

    private Location location(AirMessages.Place at) {
        return new Location(world, at.x(), at.y(), at.z());
    }

    private byte[] play(AirMessages.Sounds message) {
        List<Sound> sounds = new ArrayList<>();
        for (AirMessages.Sound one : message.sounds()) {
            NamespacedKey key = NamespacedKey.fromString(one.name());
            Sound sound = key == null ? null : Registry.SOUND_EVENT.get(key);
            if (sound == null) {
                throw new Refusal(Protocol.BAD_THING, "no such sound: " + one.name());
            }
            sounds.add(sound);
        }
        Player player = here(message.player());
        for (int i = 0; player != null && i < sounds.size(); i++) {
            AirMessages.Sound one = message.sounds().get(i);
            SoundCategory category = SoundCategory.values()[one.category()];
            List<Entity> followed = one.follows() == 0 ? List.of() : thing.apply(one.follows());
            if (followed.isEmpty()) {
                player.playSound(location(one.at()), sounds.get(i), category, one.volume(), one.pitch());
            } else {
                player.playSound(followed.getFirst(), sounds.get(i), category, one.volume(), one.pitch());
            }
        }
        return done(player != null);
    }

    private byte[] show(AirMessages.ParticleShow message) {
        List<Particle> types = new ArrayList<>();
        for (AirMessages.Particles one : message.particles()) {
            NamespacedKey key = NamespacedKey.fromString(one.type());
            Particle type = key == null ? null : Registry.PARTICLE_TYPE.get(key);
            if (type == null || dataFor(type, one) == null && type.getDataType() != Void.class) {
                throw new Refusal(Protocol.BAD_THING, "no such particle, or one that needs more than a colour: " + one.type());
            }
            types.add(type);
        }
        Player player = here(message.player());
        for (int i = 0; player != null && i < types.size(); i++) {
            AirMessages.Particles one = message.particles().get(i);
            player.spawnParticle(types.get(i), location(one.at()), one.count(), one.spread()[0], one.spread()[1],
                    one.spread()[2], one.speed(), dataFor(types.get(i), one), true);
        }
        return done(player != null);
    }

    private static Object dataFor(Particle type, AirMessages.Particles one) {
        if (type.getDataType() == Color.class) {
            return Color.fromARGB(one.colour());
        }
        if (type.getDataType() == Particle.DustOptions.class) {
            return new Particle.DustOptions(Color.fromRGB(one.colour() & 0xffffff), one.size());
        }
        return null;
    }

    private byte[] setSky(AirMessages.Sky sky) {
        WorldClock clock = world.getDefaultClock();
        if (clock == null) {
            throw new Refusal(Protocol.INTERNAL, "this world has no clock");
        }
        if (usualRate == null) {
            usualRate = world.getClockRate(clock);
            usuallyAdvances = world.getGameRuleValue(GameRules.ADVANCE_TIME);
            weatherAdvances = world.getGameRuleValue(GameRules.ADVANCE_WEATHER);
            world.setGameRule(GameRules.ADVANCE_TIME, true);
            // A real storm would freeze water, lay snow and burn; each player is shown weather instead.
            world.setGameRule(GameRules.ADVANCE_WEATHER, false);
            world.setStorm(false);
            world.setThundering(false);
        }
        if (sky.time() >= 0) {
            world.setFullTime(clock, sky.time());
        }
        world.setClockRate(clock, sky.rate());
        return ByteBuffer.allocate(Long.BYTES).putLong(world.getFullTime(clock)).array();
    }

    private byte[] setWeather(List<AirMessages.Weather> all) {
        ByteBuffer results = ByteBuffer.allocate(all.size());
        for (AirMessages.Weather one : all) {
            Player player = here(one.player());
            if (player != null && one.kind() == AS_THE_WORLD) {
                player.resetPlayerWeather();
            } else if (player != null) {
                player.setPlayerWeather(one.kind() == CLEAR ? WeatherType.CLEAR : WeatherType.DOWNFALL);
            }
            results.put((byte) (player != null ? 1 : 0));
        }
        return results.array();
    }

    private byte[] burst(List<AirMessages.Burst> bursts) {
        ByteBuffer results = ByteBuffer.allocate(bursts.size());
        for (AirMessages.Burst one : bursts) {
            Location at = location(one.at());
            boolean possible = isLoaded(at.getBlockX() >> 4, at.getBlockZ() >> 4);
            if (possible) {
                Firework rocket = world.spawn(at, Firework.class, made -> {
                    made.addScoreboardTag(tag);
                    made.setPersistent(false);
                    FireworkMeta meta = made.getFireworkMeta();
                    meta.addEffect(FireworkEffect.builder().with(FireworkEffect.Type.values()[one.shape()])
                            .withColor(Color.fromRGB(one.colour())).withFade(Color.fromRGB(one.fade()))
                            .flicker(one.flicker()).trail(one.trail()).build());
                    made.setFireworkMeta(meta);
                });
                rocket.detonate();
            }
            results.put((byte) (possible ? 1 : 0));
        }
        return results.array();
    }

    /** Only for the eyes and ears: it burns and hurts nothing. */
    private byte[] strike(List<AirMessages.Place> places) {
        ByteBuffer results = ByteBuffer.allocate(places.size());
        for (AirMessages.Place place : places) {
            Location at = location(place);
            boolean possible = isLoaded(at.getBlockX() >> 4, at.getBlockZ() >> 4);
            if (possible) {
                // Two blocks up, so that it touches neither copper nor a lightning rod.
                at.setY(world.getHighestBlockYAt(at.getBlockX(), at.getBlockZ(), HeightMap.WORLD_SURFACE) + 2.0);
                world.strikeLightningEffect(at);
            }
            results.put((byte) (possible ? 1 : 0));
        }
        return results.array();
    }

    private byte[] showBlocks(AirMessages.ShownBlocks message) {
        BlockData block = null;
        if (!message.block().isEmpty()) {
            try {
                block = plugin.getServer().createBlockData(message.block());
            } catch (IllegalArgumentException unknown) {
                throw new Refusal(Protocol.UNKNOWN_BLOCK, "unknown block: " + message.block());
            }
        }
        Player player = here(message.player());
        if (player == null) {
            return done(false);
        }
        Set<Position> cells = new HashSet<>();
        for (AirMessages.Cell cell : message.cells()) {
            if (cell.y() < world.getMinHeight() || cell.y() >= world.getMaxHeight()) {
                throw new Refusal(Protocol.OUTSIDE_HEIGHT, "height " + cell.y() + " is outside the world");
            }
            cells.add(Position.block(cell.x(), cell.y(), cell.z()));
        }
        Set<Position> known = shown.computeIfAbsent(player.getUniqueId(), id -> new HashSet<>());
        if (block == null) {
            known.removeAll(cells);
            sendReal(player, cells);
            return done(true);
        }
        if (known.size() + cells.size() > MAX_SHOWN_BLOCKS) {
            throw new Refusal(Protocol.TOO_MANY, "at most " + MAX_SHOWN_BLOCKS + " blocks can look different to a player");
        }
        known.addAll(cells);
        Map<Position, BlockData> changes = new HashMap<>();
        for (Position cell : cells) {
            changes.put(cell, block);
        }
        player.sendMultiBlockChange(changes);
        return done(true);
    }

    private void sendReal(Player player, Set<Position> cells) {
        Map<Position, BlockData> real = new HashMap<>();
        for (Position cell : cells) {
            if (isLoaded(cell.blockX() >> 4, cell.blockZ() >> 4)) {
                real.put(cell, world.getBlockData(cell.blockX(), cell.blockY(), cell.blockZ()));
            }
        }
        if (!real.isEmpty()) {
            player.sendMultiBlockChange(real);
        }
    }

    /** Lets the parts of a model that are made of a block that gives light be as bright at night as by day. */
    private byte[] shine(AirMessages.Shine message) {
        ByteBuffer results = ByteBuffer.allocate(message.ids().size());
        for (int id : message.ids()) {
            List<Entity> parts = thing.apply(id);
            for (Entity part : parts) {
                if (part instanceof org.bukkit.entity.BlockDisplay display && display.getBlock().getLightEmission() > 0) {
                    display.setBrightness(message.on() ? SHINING : null);
                }
            }
            results.put((byte) (parts.isEmpty() ? 0 : 1));
        }
        return results.array();
    }

    // ---- Looking for blocks ----

    private boolean isLoaded(int chunkX, int chunkZ) {
        return world.isChunkLoaded(chunkX, chunkZ);
    }

    private ChunkSnapshot snapshot(int chunkX, int chunkZ) {
        return isLoaded(chunkX, chunkZ) ? world.getChunkAt(chunkX, chunkZ).getChunkSnapshot(true, false, false) : null;
    }

    /** Copies the chunk here, and reads the copy on another thread, because that is too much for a server tick. */
    private void find(Request request, AirMessages.Search search) {
        ChunkSnapshot[] near = new ChunkSnapshot[5];
        near[0] = snapshot(search.chunkX(), search.chunkZ());
        if (near[0] == null) {
            request.ok(done(false));
            return;
        }
        if (search.wanted().stream().anyMatch(one -> one.where() == AirMessages.Where.IN_ROOM)) {
            near[1] = snapshot(search.chunkX() + 1, search.chunkZ());
            near[2] = snapshot(search.chunkX() - 1, search.chunkZ());
            near[3] = snapshot(search.chunkX(), search.chunkZ() + 1);
            near[4] = snapshot(search.chunkX(), search.chunkZ() - 1);
        }
        int low = world.getMinHeight();
        int high = world.getMaxHeight();
        plugin.getServer().getScheduler().runTaskAsynchronously(plugin, () -> {
            try {
                request.ok(new Scan(near, low, high).run(search.wanted()));
            } catch (RuntimeException bug) {
                plugin.getLogger().log(java.util.logging.Level.SEVERE, "Looking for blocks failed", bug);
                request.error(Protocol.INTERNAL, "internal error; see the server log");
            }
        });
    }

    /** Reads copies of a chunk and its four neighbours. */
    private static final class Scan {
        private final ChunkSnapshot[] near;
        private final int low;
        private final int high;

        Scan(ChunkSnapshot[] near, int low, int high) {
            this.near = near;
            this.low = low;
            this.high = high;
        }

        byte[] run(List<AirMessages.Wanted> wanted) {
            // Which of the questions each material answers, as bits.
            Map<Material, Integer> answers = new HashMap<>();
            List<List<int[]>> found = new ArrayList<>();
            wanted.forEach(one -> found.add(new ArrayList<>()));
            for (int y = low; y < high; y++) {
                if ((y & 15) == 0 && near[0].isSectionEmpty((y - low) >> 4)) {
                    y += 15;
                    continue;
                }
                for (int cell = 0; cell < 256; cell++) {
                    int x = cell & 15;
                    int z = cell >> 4;
                    Material block = near[0].getBlockType(x, y, z);
                    int bits = answers.computeIfAbsent(block, one -> bitsFor(one, wanted));
                    for (int left = bits; left != 0; left &= left - 1) {
                        int question = Integer.numberOfTrailingZeros(left);
                        if (isThere(wanted.get(question).where(), block, x, y, z)) {
                            found.get(question).add(new int[] {cell, y});
                        }
                    }
                }
            }
            int size = 1;
            for (int i = 0; i < found.size(); i++) {
                size += Integer.BYTES + Short.BYTES + BYTES_PER_FOUND * Math.min(found.get(i).size(), wanted.get(i).most());
            }
            ByteBuffer out = ByteBuffer.allocate(size).put((byte) 1);
            for (int i = 0; i < found.size(); i++) {
                List<int[]> all = found.get(i);
                int given = Math.min(all.size(), wanted.get(i).most());
                out.putInt(all.size()).putShort((short) given);
                for (int k = 0; k < given; k++) {
                    int[] one = all.get((int) ((long) k * all.size() / given)); // evenly spread over all of them
                    out.put((byte) one[0]).putShort((short) one[1]);
                }
            }
            return out.array();
        }

        private static int bitsFor(Material block, List<AirMessages.Wanted> wanted) {
            String name = block.name().toLowerCase(Locale.ROOT);
            int bits = 0;
            for (int i = 0; i < wanted.size(); i++) {
                if (wanted.get(i).names().stream().anyMatch(pattern -> AirMessages.matches(pattern, name))) {
                    bits |= 1 << i;
                }
            }
            return bits;
        }

        /** Null where nothing is known. x and z may lie in the next chunk. */
        private Material at(int x, int y, int z) {
            ChunkSnapshot chunk = near[x > 15 ? 1 : x < 0 ? 2 : z > 15 ? 3 : z < 0 ? 4 : 0];
            return chunk == null || y < low || y >= high ? null : chunk.getBlockType(x & 15, y, z & 15);
        }

        private boolean isAir(int x, int y, int z) {
            Material block = at(x, y, z);
            return block != null && isEmpty(block);
        }

        /** The invisible light block is no wall and no roof. */
        private static boolean isEmpty(Material block) {
            return block.isAir() || block == Material.LIGHT;
        }

        private boolean isThere(AirMessages.Where where, Material block, int x, int y, int z) {
            return switch (where) {
                case ANYWHERE -> true;
                case OPEN_ABOVE -> isAir(x, y + 1, z);
                case OPEN_BELOW -> isAir(x, y - 1, z);
                case SHEET -> at(x, y + 1, z) == block && at(x, y - 1, z) == block
                        && (isAir(x + 1, y, z) || isAir(x - 1, y, z) || isAir(x, y, z + 1) || isAir(x, y, z - 1));
                case IN_ROOM -> isInRoom(x, y, z);
            };
        }

        private boolean isInRoom(int x, int y, int z) {
            int highest = Math.min(high - 1, near[0].getHighestBlockYAt(x, z));
            int roof = y + 1;
            while (roof <= highest && isNoRoof(near[0].getBlockType(x, roof, z))) {
                roof++;
            }
            if (roof > highest) {
                return false;
            }
            // Under a lamp that hangs or lies in the ceiling, or beside one that stands.
            int level = isAir(x, y - 1, z) ? y - 1 : y;
            return isWalled(x, level, z, 1, 0) && isWalled(x, level, z, -1, 0) && isWalled(x, level, z, 0, 1)
                    && isWalled(x, level, z, 0, -1);
        }

        private static boolean isNoRoof(Material block) {
            return isEmpty(block) || block.name().endsWith("_LEAVES");
        }

        private boolean isWalled(int x, int y, int z, int dx, int dz) {
            for (int away = 1; away <= MAX_WALL_DISTANCE; away++) {
                Material block = at(x + dx * away, y, z + dz * away);
                if (block == null) {
                    return false;
                }
                if (!isEmpty(block)) {
                    return true;
                }
            }
            return false;
        }
    }

    // ---- Events ----

    @EventHandler
    public void onQuit(PlayerQuitEvent event) {
        shown.remove(event.getPlayer().getUniqueId());
    }

    /** Fireworks hurt whoever is near; ours are only to look at. */
    @EventHandler
    public void onDamage(EntityDamageByEntityEvent event) {
        if (event.getDamager() instanceof Firework && event.getDamager().getScoreboardTags().contains(tag)) {
            event.setCancelled(true);
        }
    }
}
