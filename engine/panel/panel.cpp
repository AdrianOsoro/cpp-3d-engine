#include "engine/panel/panel.hpp"

#include <SDL3/SDL.h>

#include <cfloat>
#include <stdexcept>

#include "engine/card/card.hpp"
#include "engine/card/card_painter.hpp"
#include "engine/card/card_panel.hpp"
#include "engine/card/painter_parts.hpp"
#include "engine/card/sdl_window.hpp"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlgpu3.h"

namespace engine {

namespace {

class ImGuiKnobs final : public Knobs {
    static constexpr float kNames = 120;  // pixels for the names of what is only to be read
public:
    void heading(const char* words) override { ImGui::SeparatorText(words); }
    bool slide(const char* name, float& value, float least, float most) override { return ImGui::SliderFloat(name, &value, least, most, "%.2f", ImGuiSliderFlags_AlwaysClamp); }
    bool drag(const char* name, double& value, double step) override { return ImGui::DragScalar(name, ImGuiDataType_Double, &value, static_cast<float>(step), nullptr, nullptr, "%.3f"); }
    bool choose(const char* name, std::size_t& which, std::span<const std::string> words) override {
        bool changed = false;
        if (ImGui::BeginCombo(name, which < words.size() ? words[which].c_str() : "?")) {
            for (std::size_t i = 0; i < words.size(); ++i) {
                if (ImGui::Selectable(words[i].c_str(), i == which)) {
                    changed = i != which;
                    which = i;
                }
            }
            ImGui::EndCombo();
        }
        return changed;
    }
    bool colour(const char* name, float& red, float& green, float& blue) override {
        // People choose what they see on the screen; what a surface throws back is darker in numbers.
        const auto to_screen = [](float light) { return light <= 0.0031308F ? light * 12.92F : 1.055F * SDL_powf(light, 1 / 2.4F) - 0.055F; };
        const auto to_light = [](float shown) { return shown <= 0.04045F ? shown / 12.92F : SDL_powf((shown + 0.055F) / 1.055F, 2.4F); };
        float seen[3]{to_screen(red), to_screen(green), to_screen(blue)};
        if (!ImGui::ColorEdit3(name, seen)) {
            return false;
        }
        red = to_light(seen[0]);
        green = to_light(seen[1]);
        blue = to_light(seen[2]);
        return true;
    }
    bool tick(const char* name, bool& value) override { return ImGui::Checkbox(name, &value); }
    bool press(const char* name) override { return ImGui::Button(name); }
    void say(const char* name, const char* words) override {
        ImGui::TextDisabled("%s", name);
        ImGui::SameLine(kNames);
        ImGui::TextUnformatted(words);
    }
    void graph(const char* name, std::span<const float> values, float most) override {
        ImGui::PushID(name);
        ImGui::PlotHistogram("##graph", values.data(), static_cast<int>(values.size()), 0, name, 0, most, {-FLT_MIN, 60});  // as wide as the panel
        ImGui::PopID();
    }
};

class ImGuiPanel final : public CardPanel {
public:
    ImGuiPanel(Card& card, CardPainter& painter, SdlWindow& window) : painter_(painter), window_(window) {
        if (ImGui::GetCurrentContext() != nullptr) {
            throw std::logic_error("there is a panel already");
        }
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;  // it writes no files
        io.LogFilename = nullptr;
        ImGui::StyleColorsDark();
        ImGui_ImplSDLGPU3_InitInfo with;
        with.Device = card.device();
        with.ColorTargetFormat = kPictureFormat;
        if (!ImGui_ImplSDL3_InitForSDLGPU(window.handle())) {
            ImGui::DestroyContext();
            throw std::runtime_error("the panel cannot use the window");
        }
        ImGui_ImplSDLGPU3_Init(&with);
        ImGui::GetPlatformIO().Platform_OpenInShellFn = nullptr;  // and opens nothing
        painter_.lay_over(this);
        window_.ask_first(this);
    }
    ~ImGuiPanel() override {
        window_.ask_first(nullptr);
        painter_.lay_over(nullptr);
        ImGui_ImplSDLGPU3_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
    }
    ImGuiPanel(const ImGuiPanel&) = delete;
    ImGuiPanel& operator=(const ImGuiPanel&) = delete;

    void show(const char* title, const std::function<void(Knobs&)>& fill) override {
        ImGui_ImplSDLGPU3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
        const float width = ImGui::GetIO().DisplaySize.x;
        ImGui::SetNextWindowPos({width - 10, 10}, ImGuiCond_FirstUseEver, {1, 0});
        ImGui::SetNextWindowSize({300, 0}, ImGuiCond_FirstUseEver);
        if (ImGui::Begin(title, nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
            ImGui::PushItemWidth(150);
            fill(knobs_);
            ImGui::PopItemWidth();
        }
        ImGui::End();
        ImGui::Render();
        wanted_ = shown_ = true;
    }

    bool takes(const SDL_Event& event) override {
        if (!shown_ || window_.holds_mouse()) {
            return false;
        }
        ImGui_ImplSDL3_ProcessEvent(&event);
        const ImGuiIO& io = ImGui::GetIO();
        switch (event.type) {  // what is let go always reaches the window as well, or a key would seem held for ever
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_WHEEL: return io.WantCaptureMouse;
            case SDL_EVENT_KEY_DOWN:
            case SDL_EVENT_TEXT_INPUT: return io.WantTextInput;
            default: return false;
        }
    }
    bool wanted() const override { return wanted_; }
    void send(SDL_GPUCommandBuffer* buffer) override { ImGui_ImplSDLGPU3_PrepareDrawData(ImGui::GetDrawData(), buffer); }
    void draw(SDL_GPUCommandBuffer* buffer, SDL_GPURenderPass* pass) override { ImGui_ImplSDLGPU3_RenderDrawData(ImGui::GetDrawData(), buffer, pass); }
    void handed_in() override {
        shown_ = wanted_;
        wanted_ = false;
    }

private:
    CardPainter& painter_;
    SdlWindow& window_;
    ImGuiKnobs knobs_;
    bool wanted_ = false, shown_ = false;  // in the picture that is being made, and in the last one
};

}  // namespace

std::unique_ptr<CardPanel> open_panel(Card& card, CardPainter& painter, SdlWindow& window) { return std::make_unique<ImGuiPanel>(card, painter, window); }

}  // namespace engine
