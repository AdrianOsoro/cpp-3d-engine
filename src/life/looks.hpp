// What people at work, and those who take their time, look like.
#pragma once

#include "core/posts.hpp"
#include "life/cast.hpp"

// `like_a_player` is for whoever sits, lies or swings an arm: only figures like players can do that, villagers cannot.
Being look_of(Role role, Setting setting, Climate climate, bool like_a_player, Rng& rng);
