#include "play/talk.hpp"

#include <algorithm>
#include <cctype>
#include <format>
#include <map>
#include <string_view>

namespace play {

namespace {

using Lines = std::vector<std::string_view>;

const std::map<std::string_view, Lines>& by_role() {
    static const std::map<std::string_view, Lines> kLines{
        {"baker", {"I start at three in the morning. You get used to it.", "The secret is patience. And butter.", "The rolls sell out before nine, so be early."}},
        {"butcher", {"Tell me what you are cooking and I will tell you the cut.", "My father had this shop, and his mother before him."}},
        {"farmer", {"A bit of rain would do the fields good.", "The cows know the time better than I do.", "If you see a gate open, please close it."}},
        {"fisherman", {"Cast near the reeds, that is where they hide.", "You should have seen the one that got away.", "The sea gives when it wants to."}},
        {"fisher", {"Cast near the reeds, that is where they hide.", "You should have seen the one that got away."}},
        {"shepherd", {"I count them every night. I have never made it to the end.", "Grey wool is in fashion again, they tell me."}},
        {"smith", {"Stand back, that is hot.", "A blunt tool is a dangerous tool."}},
        {"armorer", {"Try it on. If it pinches, it fits.", "Stand back, that is hot."}},
        {"toolsmith", {"Look after a tool and it looks after you."}},
        {"weaponsmith", {"Mostly I sharpen kitchen knives these days."}},
        {"mason", {"This wall will outlive us both.", "Granite is honest. Sandstone, well, sandstone tries."}},
        {"librarian", {"Shh. Somebody is asleep in the history section.", "We have a book about that. We have a book about everything."}},
        {"cleric", {"Peace be with you.", "The bells are rung by hand, you know."}},
        {"priest", {"Come in and sit down if you need some quiet.", "The windows are at their best in the morning light."}},
        {"cartographer", {"The world goes on further than any map of mine.", "I have drawn that coast three times. It never looks right."}},
        {"police", {"All quiet here. Let us keep it that way.", "Please use the crossing.", "Lost something? The station keeps a whole room of umbrellas."}},
        {"guard", {"Move along, please.", "Nothing gets past this gate. Except you, it seems.", "Eight hours standing. My feet have opinions."}},
        {"firefighter", {"Check your smoke alarm.", "We polish the engine more often than we drive it, and that is good news."}},
        {"doctor", {"Drink water, sleep well. That will be all.", "I have been here since yesterday morning."}},
        {"nurse", {"Visiting hours end at eight.", "You look healthy to me."}},
        {"teacher", {"They have a test tomorrow. They do not know it yet.", "No running in the corridor."}},
        {"pupil", {"We have maths next. Help.", "I know the names of all the planets."}},
        {"builder", {"Another month, two if it rains.", "Mind your head around here.", "I built that. Well, the left half."}},
        {"sweeper", {"Leaves again. It is always leaves.", "You would not believe what people drop."}},
        {"postman", {"Forty letters and one very heavy parcel.", "Every dog on this round knows me."}},
        {"courier", {"Sorry, no time, three more stops.", "If you want work, ask for it: we are short of people."}},
        {"driver", {"Traffic is fine today, touch wood.", "I know every hole in this road by name."}},
        {"mechanic", {"It is always the battery.", "That noise? That is not a good noise."}},
        {"gardener", {"The roses are late this year.", "Please keep off the beds. The grass is fine."}},
        {"waiter", {"The table by the window is free.", "The kitchen is a little slow today."}},
        {"cook", {"Everything tastes better with onions.", "Out of my kitchen, please. Kindly."}},
        {"barkeeper", {"I hear everything and repeat nothing.", "Quiet now. Wait until nine."}},
        {"receptionist", {"The lifts are round the corner.", "Do you have an appointment?"}},
        {"office_worker", {"This meeting could have been a letter.", "I am only here for the coffee.", "Which floor was it again?"}},
        {"miner", {"Down there it is the same weather all year."}},
        {"docker", {"That crane is older than I am.", "Ships in, ships out. It never stops."}},
        {"sailor", {"Red sky last night. Fair wind today.", "I still feel the deck move under me."}},
        {"zookeeper", {"The otters have been fed. Do not believe them.", "Never lend the parrot your keys."}},
        {"lifeguard", {"Swim between the flags, please.", "The water is warmer than it looks."}},
        {"scientist", {"It works in theory.", "If it turns blue, leave the room."}},
        {"factory_worker", {"One more shift and then it is the weekend."}},
        {"busker", {"Any requests? I know four songs.", "Thank you, thank you. You are too kind."}},
        {"reader", {"One more chapter.", "Do not tell me how it ends."}},
        {"tourist", {"Excuse me, is this the way to the old town?", "I have taken nine hundred pictures.", "It looked bigger in the brochure. No, wait. It is bigger."}},
        {"noble", {"How quaint.", "One does so enjoy a walk among the people."}},
        {"bird_feeder", {"That one with the white feather is my favourite."}},
        {"wandering_trader", {"I have walked here from beyond the mountains.", "Rare goods, friend, and fair prices."}},
    };
    return kLines;
}

const Lines kChildren{"My brother says there is a dragon under the bridge.", "I am this many years old.", "Watch how fast I can run!", "Do you have a dog?", "We are playing pirates. You can be the parrot."};
const Lines kCity{"I came for a week and stayed eleven years.", "You can see the sea from the top floor, on a clear day.", "The lights never go out here. I like that.", "They have dug up my street again.", "I walk to work. It is quicker than the bus.", "There is a good noodle stand near the station.", "Somebody is always moving in upstairs.", "New here? Look up now and then."};
const Lines kOldTown{"My family has lived behind these walls for two hundred years.", "The market is best before noon.", "Mind the carts, they do not brake.", "They say the castle has a door nobody has opened.", "I know a short cut through the tannery. Hold your nose.", "The bells woke me. The bells always wake me."};
const Lines kCountry{"We do not see many new faces out here.", "Follow the wall and you cannot get lost.", "That was all forest when I was young.", "You can hear the river at night.", "City folk always walk so fast.", "The mill still turns, now and then."};
const Lines kMorning{"Good morning! Lovely light, is it not?", "Morning. I need a coffee first.", "You are up early."};
const Lines kEvening{"Good evening. The day went by like nothing.", "I am on my way home.", "The sky was all pink a moment ago."};
const Lines kNight{"It is late. Get home safely.", "I cannot sleep, so I walk.", "Everything sounds louder at night."};
const Lines kRain{"Wet enough for you?", "I left my umbrella at home, of course.", "At least the gardens will be happy.", "Come under here, you will be soaked."};

bool at_night(double hour) { return hour >= 21 || hour < 5; }

}  // namespace

std::string line_for(const Somebody& who, const Moment& m, Rng& rng) {
    const auto pick = [&](const Lines& lines) { return std::string(lines[static_cast<std::size_t>(rng.pick(0, static_cast<int>(lines.size()) - 1))]); };
    if (who.child) {
        return pick(kChildren);
    }
    const double roll = rng.unit();
    if (m.places != nullptr && roll < 0.25) {
        // Only what is worth a walk, and never the spot where they stand.
        std::vector<const KnownPlace*> worth;
        for (const KnownPlace& place : *m.places) {
            const double away = std::hypot(place.at.x - m.at.x, place.at.z - m.at.z);
            if (away > 30 && away < 900 && worth.size() < 4) {
                worth.push_back(&place);
            }
        }
        if (!worth.empty()) {
            const KnownPlace& place = *worth[static_cast<std::size_t>(rng.pick(0, static_cast<int>(worth.size()) - 1))];
            const std::string way = way_to(m.at, place.at);
            switch (rng.pick(0, 3)) {
                case 0: return std::format("Have you been to {}? It is {}.", place.name, way);
                case 1: return std::format("If you have time: {}, {}. You will not regret it.", place.name, way);
                case 2: return std::format("My cousin lives near {}. That is {}.", place.name, way);
                default: return std::format("Looking for {}? That way, {}.", place.name, way);
            }
        }
    }
    if (const auto own = by_role().find(who.role); own != by_role().end() && roll < 0.72) {
        return pick(own->second);
    }
    if (m.raining && rng.chance(0.55)) {
        return pick(kRain);
    }
    if (rng.chance(0.3)) {
        if (at_night(m.hour)) {
            return pick(kNight);
        }
        if (m.hour < 10) {
            return pick(kMorning);
        }
        if (m.hour > 17.5) {
            return pick(kEvening);
        }
    }
    return pick(m.setting == Setting::city ? kCity : m.setting == Setting::old_town ? kOldTown : kCountry);
}

}  // namespace play
