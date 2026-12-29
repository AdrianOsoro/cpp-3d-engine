// Names for threads, so that a log, a profile and the system's own tools speak of the same ones.
#pragma once

#include <string>
#include <string_view>

namespace engine {

// Up to 15 letters, because the system takes no more; the rest is cut off. A thread can get another name later.
void name_this_thread(std::string_view name);

// "thread 7" until it has a name. The text lives as long as the program, but after a new name the old text stays as it was:
// whoever keeps something for later keeps the number.
const char* this_thread_name();

// Counts from 1, in the order in which threads first asked for name or number. No number is used twice.
unsigned this_thread_number();
// Its latest name, also after that thread has ended. Empty for a number that nobody has.
std::string thread_name(unsigned number);

}  // namespace engine
