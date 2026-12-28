package dev.mcworld.bridge;

import io.papermc.paper.command.brigadier.BasicCommand;
import io.papermc.paper.event.player.PrePlayerAttackEntityEvent;
import java.nio.ByteBuffer;
import java.nio.charset.StandardCharsets;
import java.time.Duration;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.UUID;
import net.kyori.adventure.text.Component;
import net.kyori.adventure.text.format.NamedTextColor;
import net.kyori.adventure.text.format.TextDecoration;
import net.kyori.adventure.title.Title;
import org.bukkit.Bukkit;
import org.bukkit.Chunk;
import org.bukkit.HeightMap;
import org.bukkit.Input;
import org.bukkit.Location;
import org.bukkit.Material;
import org.bukkit.NamespacedKey;
import org.bukkit.Registry;
import org.bukkit.SoundCategory;
import org.bukkit.World;
import org.bukkit.block.Block;
import org.bukkit.block.data.BlockData;
import org.bukkit.block.data.Openable;
import org.bukkit.block.data.type.Door;
import org.bukkit.entity.Entity;
import org.bukkit.entity.Interaction;
import org.bukkit.entity.Item;
import org.bukkit.entity.Player;
import org.bukkit.event.Event;
import org.bukkit.event.EventHandler;
import org.bukkit.event.EventPriority;
import org.bukkit.event.Listener;
import org.bukkit.event.block.Action;
import org.bukkit.event.entity.EntityDismountEvent;
import org.bukkit.event.inventory.InventoryClickEvent;
import org.bukkit.event.inventory.InventoryCloseEvent;
import org.bukkit.event.inventory.InventoryDragEvent;
import org.bukkit.event.player.PlayerFishEvent;
import org.bukkit.event.player.PlayerInteractEntityEvent;
import org.bukkit.event.player.PlayerInteractEvent;
import org.bukkit.event.player.PlayerJoinEvent;
import org.bukkit.event.player.PlayerQuitEvent;
import org.bukkit.inventory.EquipmentSlot;
import org.bukkit.inventory.Inventory;
import org.bukkit.inventory.InventoryHolder;
import org.bukkit.inventory.ItemStack;
import org.bukkit.inventory.meta.ItemMeta;
import org.bukkit.persistence.PersistentDataType;
import org.bukkit.plugin.java.JavaPlugin;

/**
 * Tells the client what players do, and seats them, speaks to them and hands them things as it says. It knows no rules of
 * its own. A player's own items change only in an EXCHANGE, and that is all or nothing.
 */
final class PlayKeeper implements Listener {
    private static final int MAX_EVENTS_WAITING = 512;
    private static final int MAX_EVENTS_AT_ONCE = 96; // so that an answer always fits in a frame
    private static final int MAX_EVENTS_A_SECOND = 20; // from one player
    private static final int TICKS_A_SECOND = 20;
    private static final int TICKS_BETWEEN_REQUESTS_TO_LEAVE = 8;
    /** How long the client may take to put down a player who wants to get out, before the game does it. */
    private static final int PATIENCE_TICKS = 60;
    private static final int LANDING_REACH = 8;
    private static final Map<String, String> COMMANDS = Map.of(
            "city", "Everything you can do here",
            "where", "Where you are, and what is near",
            "coins", "How much money you have",
            "taxi", "Calls a taxi",
            "work", "Small jobs that earn coins",
            "sights", "The sights, and which you have seen",
            "guide", "Gives you a city guide");

    /** A player in one of our seats. */
    private static final class Rider {
        final int thing;
        Location refuge;
        int askedToLeave = -1;

        Rider(int thing, Location refuge) {
            this.thing = thing;
            this.refuge = refuge;
        }
    }

    private static final class MenuHolder implements InventoryHolder {
        final int number;
        final int choices;
        Inventory inventory;
        boolean picked;

        MenuHolder(int number, int choices) {
            this.number = number;
            this.choices = choices;
        }

        @Override
        public Inventory getInventory() {
            return inventory;
        }
    }

    private final JavaPlugin plugin;
    private final World world;
    private final LifeKeeper life;
    private final NamespacedKey tagKey;
    private final ArrayDeque<PlayMessages.Event> events = new ArrayDeque<>();
    private final Map<UUID, Integer> eventsThisSecond = new HashMap<>();
    private final Map<UUID, Rider> riders = new HashMap<>();
    /** Doors that we opened or closed, with how they were. */
    private final Map<Block, Boolean> doors = new HashMap<>();
    /** Those we are taking out of a seat ourselves, which must not be reported as their wish. */
    private final Set<UUID> beingMoved = new HashSet<>();
    private boolean listening;
    /** Counts clients, so that what one started never reaches the next. */
    private int client;

    PlayKeeper(JavaPlugin plugin, World world, LifeKeeper life) {
        this.plugin = plugin;
        this.world = world;
        this.life = life;
        this.tagKey = new NamespacedKey(plugin, "tag");
    }

    void registerCommands() {
        COMMANDS.forEach((name, description) -> plugin.registerCommand(name, description, (BasicCommand) (source, words) -> {
            if (!(source.getSender() instanceof Player player)) {
                source.getSender().sendMessage(Component.text("Only players can use this."));
            } else if (!listening) {
                player.sendMessage(Component.text("The city is asleep at the moment.", NamedTextColor.GRAY));
            } else {
                report(player, PlayMessages.COMMAND, 0, 0, null, (name + " " + String.join(" ", words)).strip());
            }
        }));
    }

    /** Called on the socket thread. Null if the message is not one of ours. */
    LifeKeeper.Job read(Request request) {
        ByteBuffer in = request.payload();
        return switch (request.type()) {
            case Protocol.GET_EVENTS -> {
                Protocol.requireEnd(in);
                yield budget -> answer(request, tellEvents());
            }
            case Protocol.SEAT -> {
                List<PlayMessages.Seating> list = PlayMessages.readSeatings(in);
                yield budget -> each(request, list, this::seat);
            }
            case Protocol.SET_DOWN -> {
                List<PlayMessages.Standing> list = PlayMessages.readStandings(in);
                yield budget -> each(request, list, this::setDown);
            }
            case Protocol.TELL -> {
                List<PlayMessages.Words> list = PlayMessages.readWords(in);
                yield budget -> each(request, list, this::tell);
            }
            case Protocol.SHOW_MENU -> {
                PlayMessages.Menu menu = PlayMessages.readMenu(in);
                yield budget -> each(request, List.of(menu), this::show);
            }
            case Protocol.EXCHANGE -> {
                List<PlayMessages.Exchange> list = PlayMessages.readExchanges(in);
                yield budget -> {
                    list.forEach(one -> MobFactory.item(one.item())); // refused before anything changes hands
                    return each(request, list, this::exchange);
                };
            }
            case Protocol.SPAWN_HANDLES -> {
                List<PlayMessages.Handle> list = PlayMessages.readHandles(in);
                yield budget -> {
                    list.forEach(one -> life.location(one.at(), 0, 0));
                    life.requireNew(list.stream().mapToInt(PlayMessages.Handle::id), list.size());
                    return each(request, list, this::spawnHandle);
                };
            }
            case Protocol.SEND_FAR -> {
                PlayMessages.Standing journey = PlayMessages.readJourney(in);
                yield budget -> each(request, List.of(journey), this::sendFar);
            }
            case Protocol.FIND_BLOCKS -> new FindBlocks(request, PlayMessages.readBox(in));
            case Protocol.SET_DOORS -> {
                List<PlayMessages.Door> list = PlayMessages.readDoors(in);
                yield budget -> each(request, list, this::setDoor);
            }
            default -> null;
        };
    }

    /** The client has gone, or the plugin stops. Runs before its things are removed. */
    void stop() {
        listening = false;
        client++;
        events.clear();
        for (Player player : List.copyOf(world.getPlayers())) {
            free(player);
            if (player.getOpenInventory().getTopInventory().getHolder(false) instanceof MenuHolder) {
                player.closeInventory();
            }
        }
        riders.clear();
        doors.forEach((block, open) -> {
            if (world.isChunkLoaded(block.getX() >> 4, block.getZ() >> 4)) {
                turn(block, open);
            }
        });
        doors.clear();
    }

    void tick() {
        if (Bukkit.getCurrentTick() % TICKS_A_SECOND == 0) {
            eventsThisSecond.clear();
        }
        // A thing may vanish under its rider, when its chunk is unloaded for example.
        for (Map.Entry<UUID, Rider> entry : List.copyOf(riders.entrySet())) {
            Player player = Bukkit.getPlayer(entry.getKey());
            Rider rider = entry.getValue();
            if (player == null) {
                riders.remove(entry.getKey());
            } else if (!isOn(player, rider.thing)) {
                riders.remove(entry.getKey());
                if (life.root(rider.thing) == null && !player.isDead()) {
                    putAt(player, rider.refuge);
                }
                report(player, PlayMessages.WANTS_OUT, rider.thing, 0, null, "gone");
            }
        }
    }

    // ---- What the client asks for ----

    private interface Deed<T> {
        boolean done(T one);
    }

    private static boolean answer(Request request, byte[] body) {
        request.ok(body);
        return true;
    }

    private static <T> boolean each(Request request, List<T> list, Deed<T> deed) {
        byte[] results = new byte[list.size()];
        for (int i = 0; i < results.length; i++) {
            results[i] = (byte) (deed.done(list.get(i)) ? 1 : 0);
        }
        return answer(request, results);
    }

    private Player player(String name) {
        Player player = Bukkit.getPlayerExact(name);
        return player != null && player.getWorld().equals(world) ? player : null;
    }

    private byte[] tellEvents() {
        listening = true;
        List<byte[]> told = new ArrayList<>();
        int size = 2 * Short.BYTES + Integer.BYTES + 1;
        while (!events.isEmpty() && told.size() < MAX_EVENTS_AT_ONCE) {
            byte[] one = events.poll().encode();
            told.add(one);
            size += one.length;
        }
        List<byte[]> keys = new ArrayList<>();
        for (Map.Entry<UUID, Rider> entry : riders.entrySet()) {
            Player player = Bukkit.getPlayer(entry.getKey());
            if (player != null) {
                byte[] name = player.getName().getBytes(StandardCharsets.UTF_8);
                keys.add(ByteBuffer.allocate(2 + name.length + 4 + 1 + 8).putShort((short) name.length).put(name)
                        .putInt(entry.getValue().thing).put(keys(player.getCurrentInput())).putFloat(player.getYaw())
                        .putFloat(player.getPitch()).array());
                size += keys.getLast().length;
            }
        }
        ByteBuffer out = ByteBuffer.allocate(size).putShort((short) told.size());
        told.forEach(out::put);
        out.putShort((short) keys.size());
        keys.forEach(out::put);
        out.putInt((int) world.getTime()).put((byte) (world.hasStorm() ? 1 : 0));
        return out.array();
    }

    private static byte keys(Input input) {
        int bits = 0;
        boolean[] pressed = {input.isForward(), input.isBackward(), input.isLeft(), input.isRight(), input.isJump(),
            input.isSneak(), input.isSprint()};
        for (int i = 0; i < pressed.length; i++) {
            bits |= pressed[i] ? 1 << i : 0;
        }
        return (byte) bits;
    }

    private boolean isOn(Player player, int thing) {
        Entity root = life.root(thing);
        return root != null && root.equals(player.getVehicle());
    }

    /** Asked again for the same seat, it only takes note of the new refuge. */
    private boolean seat(PlayMessages.Seating one) {
        Player player = player(one.player());
        Entity root = life.root(one.thing());
        Location refuge = life.location(one.refuge(), 0, 0);
        if (player == null || root == null || player.isDead()) {
            return false;
        }
        Rider rider = riders.get(player.getUniqueId());
        if (rider != null && rider.thing == one.thing() && isOn(player, one.thing())) {
            rider.refuge = refuge;
            rider.askedToLeave = -1;
            return true;
        }
        if (player.getVehicle() != null && rider == null) {
            return false; // in a boat or cart of the player's own
        }
        beingMoved.add(player.getUniqueId());
        try {
            player.leaveVehicle();
            // From further away the game would refuse, or show a long slide.
            if (player.getLocation().distanceSquared(root.getLocation()) > 9) {
                Location at = root.getLocation();
                at.setRotation(player.getYaw(), player.getPitch());
                player.teleport(at);
            }
            if (!root.addPassenger(player)) {
                riders.remove(player.getUniqueId());
                putAt(player, refuge);
                return false;
            }
        } finally {
            beingMoved.remove(player.getUniqueId());
        }
        riders.put(player.getUniqueId(), new Rider(one.thing(), refuge));
        return true;
    }

    private boolean setDown(PlayMessages.Standing one) {
        Player player = player(one.player());
        Location to = life.location(one.to(), one.yaw(), 0);
        if (player == null || player.isDead() || !life.isLoaded(to)) {
            return false;
        }
        to.setPitch(player.getPitch());
        putAt(player, to);
        return true;
    }

    private void putAt(Player player, Location to) {
        beingMoved.add(player.getUniqueId());
        try {
            riders.remove(player.getUniqueId());
            player.leaveVehicle();
            if (to.getYaw() == 0 && to.getPitch() == 0) {
                to.setRotation(player.getYaw(), player.getPitch());
            }
            player.setFallDistance(0);
            player.teleport(to);
        } finally {
            beingMoved.remove(player.getUniqueId());
        }
    }

    /** Lets a player go to the refuge that was named when they sat down. */
    private void free(Player player) {
        Rider rider = riders.get(player.getUniqueId());
        if (rider != null) {
            putAt(player, rider.refuge);
        }
    }

    private boolean tell(PlayMessages.Words words) {
        Player player = player(words.player());
        if (player == null) {
            return false;
        }
        switch (words.where()) {
            case CHAT -> player.sendMessage(Component.text(words.text()));
            case ACTION_BAR -> player.sendActionBar(Component.text(words.text()));
            case TITLE -> {
                String[] lines = words.text().split("\n", 2);
                player.showTitle(Title.title(Component.text(lines[0]), Component.text(lines.length > 1 ? lines[1] : ""),
                        Title.Times.times(Duration.ofMillis(300), Duration.ofSeconds(2), Duration.ofMillis(700))));
            }
            case SOUND -> player.playSound(player.getLocation(), words.text(), SoundCategory.NEUTRAL, 0.7f, 1);
        }
        return true;
    }

    private boolean show(PlayMessages.Menu menu) {
        List<ItemStack> icons = new ArrayList<>();
        for (PlayMessages.Choice choice : menu.choices()) {
            ItemStack icon = MobFactory.item(choice.item());
            icon.editMeta(meta -> {
                meta.displayName(plain(choice.name(), NamedTextColor.WHITE));
                if (!choice.note().isEmpty()) {
                    meta.lore(choice.note().lines().map(line -> plain(line, NamedTextColor.GRAY)).toList());
                }
            });
            icons.add(icon);
        }
        Player player = player(menu.player());
        if (player == null || player.isDead() || player.isSleeping()) {
            return false;
        }
        MenuHolder holder = new MenuHolder(menu.number(), icons.size());
        holder.inventory = Bukkit.createInventory(holder, (icons.size() + 8) / 9 * 9, Component.text(menu.title()));
        for (int i = 0; i < icons.size(); i++) {
            holder.inventory.setItem(i, icons.get(i));
        }
        return player.openInventory(holder.inventory) != null;
    }

    private static Component plain(String text, NamedTextColor colour) {
        return Component.text(text, colour).decoration(TextDecoration.ITALIC, false);
    }

    private boolean exchange(PlayMessages.Exchange one) {
        Player player = player(one.player());
        if (player == null || player.isDead()) {
            return false;
        }
        ItemStack stack = MobFactory.item(one.item());
        stack.setAmount(one.count());
        if (!one.label().isEmpty() || !one.tag().isEmpty()) {
            stack.editMeta(meta -> {
                if (!one.label().isEmpty()) {
                    meta.displayName(plain(one.label(), NamedTextColor.WHITE));
                }
                if (!one.tag().isEmpty()) {
                    meta.getPersistentDataContainer().set(tagKey, PersistentDataType.STRING, one.tag());
                }
            });
        }
        Inventory inventory = player.getInventory();
        if (one.gives()) {
            if (!fits(inventory.getStorageContents(), stack)) {
                return false;
            }
            return inventory.addItem(stack).isEmpty();
        }
        if (!inventory.containsAtLeast(stack, one.count())) {
            return false;
        }
        return inventory.removeItem(stack).isEmpty();
    }

    private static boolean fits(ItemStack[] slots, ItemStack stack) {
        int room = 0;
        for (ItemStack slot : slots) {
            if (slot == null || slot.isEmpty()) {
                room += stack.getMaxStackSize();
            } else if (slot.isSimilar(stack)) {
                room += Math.max(0, slot.getMaxStackSize() - slot.getAmount());
            }
        }
        return room >= stack.getAmount();
    }

    /** Something invisible that can be clicked; what is drawn from blocks cannot be. */
    private boolean spawnHandle(PlayMessages.Handle one) {
        Location at = life.location(one.at(), 0, 0);
        if (!life.isLoaded(at)) {
            return false;
        }
        life.adopt(one.id(), world.spawn(at, Interaction.class, handle -> {
            handle.setInteractionWidth(one.width());
            handle.setInteractionHeight(one.height());
            handle.setResponsive(true);
        }));
        return true;
    }

    /** Loads the place first, so the answer comes later, as an event. */
    private boolean sendFar(PlayMessages.Standing one) {
        Player player = player(one.player());
        Location to = life.location(one.to(), one.yaw(), 0);
        if (player == null || player.isDead()) {
            return false;
        }
        UUID who = player.getUniqueId();
        int forClient = client;
        // Chunks that were never made are not made for this either: nothing would be there.
        world.getChunkAtAsync(to.getBlockX() >> 4, to.getBlockZ() >> 4, false).thenAccept(chunk -> land(who, to, chunk, forClient))
                .exceptionally(problem -> {
                    plugin.getLogger().warning("Could not load a place to send a player to: " + problem.getMessage());
                    return null;
                });
        return true;
    }

    private void land(UUID who, Location to, Chunk chunk, int forClient) {
        Player player = Bukkit.getPlayer(who);
        if (player == null || player.isDead() || forClient != client) {
            return;
        }
        Location found = chunk == null ? null : landing(to);
        if (found != null) {
            found.setRotation(to.getYaw() == 0 ? player.getYaw() : to.getYaw(), 0);
            putAt(player, found);
        }
        report(player, PlayMessages.SENT, 0, found == null ? 0 : 1, found, "");
    }

    /** Dry ground under the open sky or near the wanted height, as close as possible. */
    private Location landing(Location to) {
        for (int ring = 0; ring <= LANDING_REACH; ring++) {
            for (int dx = -ring; dx <= ring; dx++) {
                for (int dz = -ring; dz <= ring; dz++) {
                    if (Math.max(Math.abs(dx), Math.abs(dz)) != ring) {
                        continue;
                    }
                    int x = to.getBlockX() + dx, z = to.getBlockZ() + dz;
                    if (!world.isChunkLoaded(x >> 4, z >> 4) && ring > 0) {
                        continue;
                    }
                    int highest = world.getHighestBlockYAt(x, z, HeightMap.MOTION_BLOCKING_NO_LEAVES);
                    for (int y : new int[] {to.getBlockY() - 1, to.getBlockY(), to.getBlockY() - 2, highest}) {
                        if (y < world.getMinHeight() || y > world.getMaxHeight() - 3) {
                            continue;
                        }
                        Block ground = world.getBlockAt(x, y, z);
                        if (ground.isSolid() && ground.isCollidable() && isFree(ground.getRelative(0, 1, 0)) && isFree(ground.getRelative(0, 2, 0))) {
                            return new Location(world, x + 0.5, ground.getBoundingBox().getMaxY(), z + 0.5);
                        }
                    }
                }
            }
        }
        return null;
    }

    private static boolean isFree(Block block) {
        return block.isPassable() && !block.isLiquid();
    }

    private boolean setDoor(PlayMessages.Door one) {
        LifeMessages.Column at = one.at();
        if (at.y() < world.getMinHeight() || at.y() >= world.getMaxHeight() || !world.isChunkLoaded(at.x() >> 4, at.z() >> 4)) {
            return false;
        }
        Block block = world.getBlockAt(at.x(), at.y(), at.z());
        if (!(block.getBlockData() instanceof Openable openable)) {
            return false;
        }
        if (openable.isOpen() != one.open()) {
            Boolean before = doors.putIfAbsent(block, openable.isOpen());
            if (before != null && before == one.open()) {
                doors.remove(block);
            }
            turn(block, one.open());
        }
        return true;
    }

    private static void turn(Block block, boolean open) {
        if (!(block.getBlockData() instanceof Openable openable)) {
            return;
        }
        openable.setOpen(open);
        block.setBlockData(openable, false);
        if (openable instanceof Door door) {
            Block other = block.getRelative(0, door.getHalf() == Door.Half.BOTTOM ? 1 : -1, 0);
            if (other.getType() == block.getType() && other.getBlockData() instanceof Openable half) {
                half.setOpen(open);
                other.setBlockData(half, false);
            }
        }
    }

    private final class FindBlocks implements LifeKeeper.Job {
        private final Request request;
        private final PlayMessages.Box box;
        private final Set<Material> wanted = new HashSet<>();
        private final List<byte[]> found = new ArrayList<>();
        private int x;
        private int z;

        FindBlocks(Request request, PlayMessages.Box box) {
            this.request = request;
            this.box = box;
            this.x = box.lowest().x();
            this.z = box.lowest().z();
        }

        @Override
        public boolean run(TickBudget budget) {
            if (wanted.isEmpty()) {
                for (String name : box.names()) {
                    Material material = Material.matchMaterial(name);
                    if (material == null || !material.isBlock()) {
                        throw new Refusal(Protocol.UNKNOWN_BLOCK, "unknown block: " + name);
                    }
                    wanted.add(material);
                }
            }
            int low = Math.max(box.lowest().y(), world.getMinHeight()), high = Math.min(box.highest().y(), world.getMaxHeight() - 1);
            for (; x <= box.highest().x(); x++) {
                for (; z <= box.highest().z(); z++) {
                    if (budget.isSpent()) {
                        return false;
                    }
                    for (int y = low; y <= high && world.isChunkLoaded(x >> 4, z >> 4); y++) {
                        if (found.size() < PlayMessages.MAX_MATCHES && wanted.contains(world.getType(x, y, z))) {
                            byte[] state = name(world.getBlockData(x, y, z)).getBytes(StandardCharsets.UTF_8);
                            found.add(ByteBuffer.allocate(14 + state.length).putInt(x).putInt(y).putInt(z)
                                    .putShort((short) state.length).put(state).array());
                        }
                    }
                }
                z = box.lowest().z();
            }
            ByteBuffer out = ByteBuffer.allocate(2 + found.stream().mapToInt(one -> one.length).sum()).putShort((short) found.size());
            found.forEach(out::put);
            return answer(request, out.array());
        }
    }

    private static String name(BlockData data) {
        String text = data.getAsString();
        return text.startsWith("minecraft:") ? text.substring("minecraft:".length()) : text;
    }

    // ---- What players do ----

    private void report(Player player, int kind, int thing, int flags, Location at, String text) {
        if (!listening || !player.getWorld().equals(world)) {
            return;
        }
        // Clicks come as fast as a player likes; the rest is rare, and must not be lost.
        boolean isClick = kind == PlayMessages.CLICKED_THING || kind == PlayMessages.CLICKED_BLOCK || kind == PlayMessages.CLICKED_AIR
                || kind == PlayMessages.COMMAND || kind == PlayMessages.USED;
        if (isClick && eventsThisSecond.merge(player.getUniqueId(), 1, Integer::sum) > MAX_EVENTS_A_SECOND) {
            return;
        }
        if (events.size() >= MAX_EVENTS_WAITING) {
            events.poll();
        }
        events.add(new PlayMessages.Event(kind, player.getName(), thing, flags, at == null ? 0 : at.getBlockX(),
                at == null ? 0 : at.getBlockY(), at == null ? 0 : at.getBlockZ(), text));
    }

    private static int flags(Player player, boolean leftButton) {
        return (leftButton ? PlayMessages.LEFT_BUTTON : 0) | (player.isSneaking() ? PlayMessages.SNEAKING : 0);
    }

    @EventHandler
    public void onJoin(PlayerJoinEvent event) {
        report(event.getPlayer(), PlayMessages.JOINED, 0, 0, null, "");
    }

    /** Whoever leaves in a seat would be saved together with it, and bring it back at the next visit. */
    @EventHandler
    public void onQuit(PlayerQuitEvent event) {
        report(event.getPlayer(), PlayMessages.LEFT, 0, 0, null, "");
        free(event.getPlayer());
        eventsThisSecond.remove(event.getPlayer().getUniqueId());
    }

    @EventHandler(priority = EventPriority.LOW)
    public void onClickThing(PlayerInteractEntityEvent event) {
        Integer thing = life.idOf(event.getRightClicked());
        if (thing == null) {
            return;
        }
        event.setCancelled(true); // no trading, feeding or mounting of our own people and animals
        if (event.getHand() == EquipmentSlot.HAND) {
            report(event.getPlayer(), PlayMessages.CLICKED_THING, thing, flags(event.getPlayer(), false), null, "");
        }
    }

    @EventHandler(priority = EventPriority.LOW)
    public void onHitThing(PrePlayerAttackEntityEvent event) {
        Integer thing = life.idOf(event.getAttacked());
        if (thing != null) {
            event.setCancelled(true);
            report(event.getPlayer(), PlayMessages.CLICKED_THING, thing, flags(event.getPlayer(), true), null, "");
        }
    }

    @EventHandler(priority = EventPriority.MONITOR)
    public void onClick(PlayerInteractEvent event) {
        if (event.getHand() != EquipmentSlot.HAND) {
            return;
        }
        Player player = event.getPlayer();
        Block block = event.getClickedBlock();
        if (event.getAction() == Action.RIGHT_CLICK_BLOCK && block != null) {
            report(player, PlayMessages.CLICKED_BLOCK, 0, flags(player, false), block.getLocation(), name(block.getBlockData()));
        } else if (event.getAction() == Action.LEFT_CLICK_AIR) {
            report(player, PlayMessages.CLICKED_AIR, 0, flags(player, true), null, "");
        }
    }

    /** Only items that an EXCHANGE has marked are ours to answer for. */
    @EventHandler(priority = EventPriority.LOW)
    public void onUse(PlayerInteractEvent event) {
        ItemStack item = event.getItem();
        if (!event.getAction().isRightClick() || item == null || !item.hasItemMeta()) {
            return;
        }
        ItemMeta meta = item.getItemMeta();
        String tag = meta.getPersistentDataContainer().get(tagKey, PersistentDataType.STRING);
        if (tag != null && listening) {
            event.setUseItemInHand(Event.Result.DENY);
            report(event.getPlayer(), PlayMessages.USED, 0, flags(event.getPlayer(), false), null, tag);
        }
    }

    /** The client finds a safe place to stand first. If it does not answer, the game lets the player out. */
    @EventHandler
    public void onDismount(EntityDismountEvent event) {
        if (!(event.getEntity() instanceof Player player)) {
            return;
        }
        Rider rider = riders.get(player.getUniqueId());
        if (rider == null || beingMoved.contains(player.getUniqueId()) || !listening || !event.isCancellable()
                || player.isDead() || !player.isOnline() || !player.getCurrentInput().isSneak()) {
            return;
        }
        int now = Bukkit.getCurrentTick();
        if (rider.askedToLeave >= 0 && now - rider.askedToLeave > PATIENCE_TICKS && now - rider.askedToLeave < 2 * PATIENCE_TICKS) {
            return;
        }
        event.setCancelled(true);
        if (rider.askedToLeave < 0 || now - rider.askedToLeave >= 2 * PATIENCE_TICKS
                || (now - rider.askedToLeave) % TICKS_BETWEEN_REQUESTS_TO_LEAVE == 0) {
            if (rider.askedToLeave < 0 || now - rider.askedToLeave >= 2 * PATIENCE_TICKS) {
                rider.askedToLeave = now;
            }
            report(player, PlayMessages.WANTS_OUT, rider.thing, flags(player, false), null, "");
        }
    }

    @EventHandler(priority = EventPriority.HIGHEST)
    public void onMenuClick(InventoryClickEvent event) {
        if (!(event.getInventory().getHolder(false) instanceof MenuHolder menu)) {
            return;
        }
        event.setCancelled(true);
        event.setResult(Event.Result.DENY);
        int slot = event.getRawSlot();
        if (menu.picked || slot < 0 || slot >= menu.choices || !(event.getWhoClicked() instanceof Player player)) {
            return;
        }
        menu.picked = true;
        report(player, PlayMessages.PICKED, menu.number, 0, new Location(world, slot, 0, 0), "");
        // The game does not allow closing it within this event.
        Bukkit.getScheduler().runTask(plugin, () -> {
            if (player.getOpenInventory().getTopInventory().getHolder(false) == menu) {
                player.closeInventory();
            }
        });
    }

    @EventHandler
    public void onMenuDrag(InventoryDragEvent event) {
        if (event.getInventory().getHolder(false) instanceof MenuHolder) {
            event.setCancelled(true);
        }
    }

    @EventHandler
    public void onMenuClose(InventoryCloseEvent event) {
        if (event.getInventory().getHolder(false) instanceof MenuHolder menu && !menu.picked && event.getPlayer() instanceof Player player) {
            report(player, PlayMessages.CLOSED, menu.number, 0, null, "");
        }
    }

    @EventHandler(priority = EventPriority.MONITOR, ignoreCancelled = true)
    public void onFish(PlayerFishEvent event) {
        if (event.getState() == PlayerFishEvent.State.CAUGHT_FISH && event.getCaught() instanceof Item item) {
            report(event.getPlayer(), PlayMessages.CAUGHT, 0, 0, null, item.getItemStack().getType().getKey().getKey());
        }
    }
}
