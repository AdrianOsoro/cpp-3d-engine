#include "words/stories.hpp"

#include <array>
#include <format>
#include <string>
#include <vector>

#include "core/block_state.hpp"
#include "words/names.hpp"

namespace {

struct Tale {
    std::string_view title;
    std::vector<std::string_view> pages;  // {0} is the town, {1} and {2} are people
};

const std::array<Tale, kStories>& tales() {
    static const std::array<Tale, kStories> all{{
        {"The Bell and the Goose",
         {"The bell of {0} had not rung for nine winters, for nobody dared to climb to it. The ladder was older than the tower.",
          "Then {1} lost a goose. It flew up, sat down on the bell, and would not leave.\n\nThe whole town came to watch.",
          "{1} climbed. The ladder held. The goose did not wish to be held, and fought, and the bell rang for the first time in nine years.",
          "They mended the ladder the next day. The goose has a brass plate by the door. It says:\n\nSHE WENT FIRST."}},
        {"A Map of Small Things",
         {"Everyone draws the big roads. I, {1}, have drawn the small things instead.",
          "The warm stone behind the bakery, where cats sit.\n\nThe step that sings when it rains.\n\nThe window with the blue cup.",
          "The bench where {2} waited each evening for the last coach, and one evening did not wait alone.",
          "If you find another small thing, tell somebody. That is the whole of the map."}},
        {"The Lamplighter's Rules",
         {"1. Begin at the river and walk uphill.\n\n2. Greet the dog at number nine. It is polite, and so must you be.",
          "3. The last lamp in the lane is always lit first by someone else. We do not know who. Do not ask.",
          "4. In fog, hum. People like to know that you are there.",
          "5. When all are burning, look back once. That is the wage. The coins are only extra.\n\n   {1}, {0}"}},
        {"The Bridge That Moved",
         {"Two villages each wanted the bridge. So {1}, who was a carpenter and tired of shouting, built it on rollers.",
          "On odd days it stood at the mill, on even days at the inn. All agreed that this was fair, and all complained.",
          "One spring the river moved instead. It has run under the bridge ever since, wherever we put it.",
          "Nobody complains about the river. It would not listen."}},
        {"Notes of a Night Baker",
         {"Two in the morning. The town of {0} belongs to me, the owls, and {2} from the watch, who is always hungry.",
          "Three. The first loaves. If you hold one to your ear it crackles. I call that singing.",
          "Four. A fox at the back door. We have an understanding: one crust, no chickens.",
          "Five. Someone opens a shutter and says: oh, bread.\n\nThat is why.\n\n   {1}"}},
        {"The Longest Fence",
         {"{1} and {2} were neighbours and did not speak. So they built a fence, each from their own end.",
          "They were both proud, so it had to be a good one. It went over the hill, round the pond, and through the wood.",
          "After eleven years the two ends met. There they stood, each with a hammer, and one nail missing.",
          "I have one, said {2}.\n\nThe gate they put there is still open."}},
        {"How to Speak With Cows",
         {"Do not begin with the weather. They know about the weather.",
          "Stand still. Let them come. A cow that has decided to visit you is worth ten that you have followed.",
          "Say what you had for breakfast. It interests them more than you would think.",
          "Thank them when you go.\n\nI have farmed near {0} for forty years and have never been interrupted.\n\n   {1}"}},
        {"The Clock Without Hands",
         {"A stranger sold {0} a clock without hands. It ticked beautifully. We were too embarrassed to say anything.",
          "So we asked each other the time instead. We met in the square and argued about it, and shared a pie, and argued more.",
          "Years later {1} found the hands, wrapped in paper, inside the case. We held a vote.",
          "They are in the drawer below this book. Please leave them there."}},
        {"A Sailor's Garden",
         {"{1} came home from the sea with one boot, a parrot that swore, and a pocket of seeds that nobody could name.",
          "The first year: nothing. The second: something blue. The third year ships began to steer by the smell of it.",
          "Ask at any house here and they will give you a cutting. Plant it where you mean to stay.",
          "The parrot is well and has learned to say please. It does not mean it."}},
        {"The Mountain's Hat",
         {"When cloud sits on the mountain, people say it has put on its hat, and they take in the washing.",
          "{1} went up to see the hat from inside. It was white and quiet, and there was someone else there, looking for a sheep.",
          "They talked until it lifted. Below them lay {0}, no bigger than a plate of crumbs.",
          "The sheep had been at home all day.\n\n{1} and {2} still go up, when the hat is on."}},
        {"Instructions for the Inn",
         {"The third stair creaks. Step on it. It is how we know that you are home.",
          "Soup is at six. If you are late, there is soup at seven. If you are very late, there is {2}, who will be cross, and soup.",
          "The bed by the window is the best one. It goes to whoever has walked the furthest. We take your word for it.",
          "Leave your boots by the fire and your troubles by the door. The dog guards both.\n\n   {1}, landlord"}},
        {"The Last Page First",
         {"This book was written backwards by {1}, who could not wait for endings.\n\nEverybody was happy.",
          "Before that there was a storm, a lost key, and a very long walk with a very heavy cheese.",
          "Before that, {1} and {2} said: how hard can it be?",
          "And before that it was an ordinary morning in {0}, just like this one."}},
    }};
    return all;
}

}  // namespace

Book story(std::uint64_t place, std::string_view town) {
    const Tale& tale = tales()[static_cast<std::size_t>(mix_bits(place ^ 0x510) % kStories)];
    const std::string where(town.empty() ? "our village" : town);
    const std::string one = names::given_name(place ^ 0x511), two = names::given_name(place ^ 0x512);
    Book book{std::string(tale.title), names::person(place ^ 0x513), {}};
    for (const std::string_view page : tale.pages) {
        book.pages.push_back(std::vformat(page, std::make_format_args(where, one, two)));
    }
    return book;
}

Book town_history(std::uint64_t place, std::string_view town) {
    Rng rng(mix_bits(place ^ 0x520));
    static constexpr std::array<std::string_view, 6> kFirst{"a ferryman's hut", "a well under an oak", "three tents and a goat", "an inn with one bed", "a mill that nobody owned", "a market for eels"};
    static constexpr std::array<std::string_view, 6> kTrouble{"the great flood", "the winter with two Februaries", "the fire in the hat factory", "the quarrel about the clock", "the year of the locusts", "the long fog"};
    static constexpr std::array<std::string_view, 6> kPride{"its lamps, which are never all out", "its bread", "a choir that sings only in rain", "the best kites in the land", "its patience with visitors", "bridges, of which it has one too many"};
    const int founded = rng.pick(412, 1180), later = founded + rng.pick(90, 400);
    Book book;
    book.title = std::format("{}: a Short History", town);
    if (book.title.size() > kMostTitleBytes) {
        book.title = "A Short History";
    }
    book.author = names::person(place ^ 0x521);
    book.pages.push_back(std::format("{} began in the year {} as {}.\n\nThe founder was {}, who had meant to go further, but stopped for lunch.", town, founded, rng.of(kFirst), names::person(rng.bits())));
    book.pages.push_back(std::format("In {} came {}. Half of the town was built again, and it was built better.\n\n{} is remembered for bringing soup to everyone.", later, rng.of(kTrouble), names::person(rng.bits())));
    book.pages.push_back(std::format("Today {} is known for {}.\n\nStay a while. Sit down in the square. Somebody will tell you the rest, and it will be different.", town, rng.of(kPride)));
    return book;
}

void fill_blanks(World& world, std::uint64_t seed, std::string_view town) {
    for (const PlacedExtra& extra : extras_of(world)) {
        if (extra.what == Extra(SignText{})) {
            static constexpr std::array<std::array<std::string_view, 2>, 6> kNotices{{{"Thank you", "for your visit"}, {"Please keep", "this place tidy"}, {"Mind the step", ""}, {"Please wait", "your turn"}, {"Back soon", ""}, {"Take care", "of each other"}}};
            const auto& notice = kNotices[static_cast<std::size_t>(names::at(seed, extra.at.x, extra.at.y, extra.at.z) % kNotices.size())];
            SignText text;
            text.front.lines[1] = notice[0];
            text.front.lines[2] = notice[1];
            world.write_on(extra.at.x, extra.at.y, extra.at.z, text);
            continue;
        }
        const auto* there = std::get_if<Book>(&extra.what);
        if (there == nullptr || !there->pages.empty()) {
            continue;
        }
        const Vec3& at = extra.at;
        BlockState state(world.state(world.get(at.x, at.y, at.z)));
        state.properties["has_book"] = "true";
        state.properties.try_emplace("powered", "false");
        state.properties.try_emplace("facing", "north");
        world.set(at.x, at.y, at.z, world.id(state.text()));
        world.write_on(at.x, at.y, at.z, story(names::at(seed, at.x, at.y, at.z), town));
    }
}
