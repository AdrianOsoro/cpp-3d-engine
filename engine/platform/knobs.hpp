// Knobs for whoever builds something with the engine: a scene or a tool says what can be turned, and a panel shows it. Neither knows how the
// panel is made. A finished game has none, see Host::panel().
#pragma once

#include <cstddef>
#include <functional>
#include <span>
#include <string>

namespace engine {

class Knobs {
public:
    virtual ~Knobs() = default;
    virtual void heading(const char* words) = 0;
    // All of these are true if someone has just changed the value. A name may stand only once under each heading.
    virtual bool slide(const char* name, float& value, float least, float most) = 0;
    // For a value without limits: pulled aside it grows by `step` for each pixel, and a double click lets one type it.
    virtual bool drag(const char* name, double& value, double step) = 0;
    virtual bool choose(const char* name, std::size_t& which, std::span<const std::string> words) = 0;
    virtual bool colour(const char* name, float& red, float& green, float& blue) = 0;  // of light, not of the screen: 0.5 throws back half
    virtual bool tick(const char* name, bool& value) = 0;
    virtual bool press(const char* name) = 0;
    // Only to look at. A graph goes from 0 to `most`, the oldest value on the left; what is higher touches its upper edge.
    virtual void say(const char* name, const char* words) = 0;
    virtual void graph(const char* name, std::span<const float> values, float most) = 0;
};

class Panel {
public:
    virtual ~Panel() = default;
    // For the picture that comes next: whoever wants it to stay calls this for each. `fill` is called once, before this returns.
    virtual void show(const char* title, const std::function<void(Knobs&)>& fill) = 0;
};

}  // namespace engine
