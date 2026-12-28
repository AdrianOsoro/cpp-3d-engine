package dev.mcworld.bridge;

import io.papermc.paper.registry.RegistryAccess;
import io.papermc.paper.registry.RegistryKey;
import java.util.List;
import net.kyori.adventure.text.Component;
import net.kyori.adventure.text.serializer.plain.PlainTextComponentSerializer;
import org.bukkit.DyeColor;
import org.bukkit.Material;
import org.bukkit.NamespacedKey;
import org.bukkit.Registry;
import org.bukkit.block.Banner;
import org.bukkit.block.Block;
import org.bukkit.block.BlockState;
import org.bukkit.block.Lectern;
import org.bukkit.block.Sign;
import org.bukkit.block.banner.Pattern;
import org.bukkit.block.banner.PatternType;
import org.bukkit.block.sign.Side;
import org.bukkit.block.sign.SignSide;
import org.bukkit.inventory.ItemStack;
import org.bukkit.inventory.meta.BookMeta;

/** Puts an {@link Extra} into a block that is already there, and reads it back. Main thread only. */
final class ExtraBlocks {
    private ExtraBlocks() {}

    static void put(Block block, Extra extra) {
        BlockState state = block.getState();
        switch (extra) {
            case Extra.SignText text when state instanceof Sign sign -> {
                put(sign.getSide(Side.FRONT), text.front());
                put(sign.getSide(Side.BACK), text.back());
                sign.setWaxed(true); // Players read it; a click does not open the editor.
            }
            case Extra.Cloth cloth when state instanceof Banner banner ->
                banner.setPatterns(cloth.layers().stream().map(ExtraBlocks::pattern).toList());
            case Extra.Book book when state instanceof Lectern lectern ->
                lectern.getSnapshotInventory().setItem(0, book.pages().isEmpty() ? null : item(book));
            default -> throw new Refusal(Protocol.WRONG_BLOCK, "this does not fit on the " + block.getType().getKey().getKey()
                    + " at " + block.getX() + " " + block.getY() + " " + block.getZ());
        }
        state.update(false, false); // Without block updates, like every other block of a build.
    }

    static Extra get(Block block) {
        return switch (block.getState()) {
            case Sign sign -> new Extra.SignText(get(sign.getSide(Side.FRONT)), get(sign.getSide(Side.BACK)));
            case Banner banner -> new Extra.Cloth(banner.getPatterns().stream()
                    .map(p -> new Extra.Layer(patterns().getKeyOrThrow(p.getPattern()).getKey(), p.getColor().ordinal())).toList());
            case Lectern lectern -> book(lectern.getSnapshotInventory().getItem(0));
            default -> new Extra.Nothing();
        };
    }

    private static Registry<PatternType> patterns() {
        return RegistryAccess.registryAccess().getRegistry(RegistryKey.BANNER_PATTERN);
    }

    private static void put(SignSide side, Extra.Side text) {
        for (int i = 0; i < Extra.LINES; i++) {
            side.line(i, Component.text(text.lines().get(i)));
        }
        side.setColor(DyeColor.values()[text.colour()]);
        side.setGlowingText(text.glowing());
    }

    private static Extra.Side get(SignSide side) {
        return new Extra.Side(side.getColor().ordinal(), side.isGlowingText(), side.lines().stream().map(ExtraBlocks::plain).toList());
    }

    private static Pattern pattern(Extra.Layer layer) {
        PatternType type = patterns().get(NamespacedKey.minecraft(layer.shape()));
        if (type == null) {
            throw new Refusal(Protocol.UNKNOWN_BLOCK, "unknown banner pattern: " + layer.shape());
        }
        return new Pattern(DyeColor.values()[layer.colour()], type);
    }

    private static ItemStack item(Extra.Book book) {
        ItemStack item = new ItemStack(Material.WRITTEN_BOOK);
        item.editMeta(BookMeta.class, meta -> {
            meta.setTitle(book.title());
            meta.setAuthor(book.author());
            meta.addPages(book.pages().stream().map(Component::text).toArray(Component[]::new));
        });
        return item;
    }

    private static Extra.Book book(ItemStack item) {
        if (item == null || !(item.getItemMeta() instanceof BookMeta meta)) {
            return new Extra.Book("", "", List.of());
        }
        return new Extra.Book(meta.hasTitle() ? meta.getTitle() : "", meta.hasAuthor() ? meta.getAuthor() : "",
                meta.pages().stream().map(ExtraBlocks::plain).toList());
    }

    private static String plain(Component text) {
        return PlainTextComponentSerializer.plainText().serialize(text);
    }
}
