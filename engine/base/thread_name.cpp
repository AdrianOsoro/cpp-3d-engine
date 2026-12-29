#include "engine/base/thread_name.hpp"

#include <pthread.h>

#include <deque>
#include <memory>
#include <mutex>
#include <vector>

namespace engine {

namespace {

constexpr std::size_t kLongest = 15;

struct AllNames {
    std::mutex mutex;
    std::deque<std::string> texts;      // never moved, never taken out
    std::vector<const std::string*> latest;  // by number, less one
};
// Never destroyed: threads may still ask while the program ends.
AllNames& all_names() {
    static AllNames& all = *std::make_unique<AllNames>().release();
    return all;
}

struct Own {
    unsigned number = 0;
    const char* name = nullptr;
};

Own& own() {
    thread_local Own mine;
    if (mine.number == 0) {
        AllNames& all = all_names();
        const std::scoped_lock lock(all.mutex);
        mine.number = static_cast<unsigned>(all.latest.size()) + 1;
        const std::string& text = all.texts.emplace_back("thread " + std::to_string(mine.number));
        all.latest.push_back(&text);
        mine.name = text.c_str();
    }
    return mine;
}

}  // namespace

void name_this_thread(std::string_view name) {
    Own& mine = own();
    AllNames& all = all_names();
    const std::scoped_lock lock(all.mutex);
    const std::string& text = all.texts.emplace_back(name.substr(0, kLongest));
    all.latest[mine.number - 1] = &text;
    mine.name = text.c_str();
    pthread_setname_np(pthread_self(), mine.name);  // only for the system's own tools: if it fails, nothing is missing here
}

const char* this_thread_name() { return own().name; }

unsigned this_thread_number() { return own().number; }

std::string thread_name(unsigned number) {
    AllNames& all = all_names();
    const std::scoped_lock lock(all.mutex);
    return number >= 1 && number <= all.latest.size() ? *all.latest[number - 1] : std::string();
}

}  // namespace engine
