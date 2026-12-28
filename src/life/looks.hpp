// What people at work, and those who take their time, look like.
#pragma once

#include <string_view>

#include "core/posts.hpp"
#include "life/cast.hpp"

namespace jobs {

// `like_a_player` is for whoever sits, lies or swings an arm: only figures like players can do that, villagers cannot.
// `trade` is the kind or name of a shop, whose colours they wear.
Being look_of(Role role, std::string_view trade, Setting setting, Climate climate, bool like_a_player, Rng& rng);

}  // namespace jobs
