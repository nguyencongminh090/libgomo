// CLI-01: FTXUI's PostEvent may be called from an engine thread (ADR-03, planning thread model).
#include <doctest.h>

#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/component/screen_interactive.hpp>
#include <ftxui/dom/elements.hpp>

#include <thread>

TEST_CASE("cli01_wake: events posted from another thread reach the UI loop") {
    constexpr int kPosts  = 200;
    auto          screen  = ftxui::ScreenInteractive::FixedSize(20, 2);
    int           wakes   = 0;  // touched by the UI loop only
    auto          counter = ftxui::Renderer([&] { return ftxui::text(std::to_string(wakes)); });
    auto          root    = ftxui::CatchEvent(counter, [&](const ftxui::Event& event) {
        if (event != ftxui::Event::Custom) return false;
        if (++wakes == kPosts) screen.Exit();
        return true;
    });
    std::thread   poster([&] {
        for (int i = 0; i < kPosts; ++i) screen.PostEvent(ftxui::Event::Custom);
    });
    screen.Loop(root);
    poster.join();
    CHECK(wakes == kPosts);
}
