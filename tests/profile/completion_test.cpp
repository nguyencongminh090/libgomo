// EP-05: when a profile command is finished (include/gomo/profile/completion.hpp).
#include "gomo/profile/completion.hpp"

#include <doctest.h>

#include <string>

using namespace gomo;

namespace {

const SearchEvent kMove{BestMoveEvent{Coord{7, 7}}};
const SearchEvent kError{MessageEvent{"ERROR Unknown command: YXVCF"}};
const SearchEvent kMessage{MessageEvent{"MESSAGE hello"}};
const SearchEvent kCleared{MessageEvent{"Transposition table cleared"}};
const SearchEvent kUnparsedCleared{UnparsedEvent{"Transposition table cleared (12 MB)"}};
const SearchEvent kForbid{CustomEvent{"forbid", {}}};
const SearchEvent kAbout{CustomEvent{"about", {}}};
const SearchEvent kInfo{InfoEvent{}};

bool isError(const SearchEvent& e) {
    const auto* m = std::get_if<MessageEvent>(&e);
    return m && m->text.starts_with("ERROR");
}

}  // namespace

TEST_CASE("ep05_completion a terminal event ends every Until, whatever until.terminal says") {
    for (const profile::Until& until :
         {profile::Until{.tokens = {"X"}}, profile::Until{.customTags = {"forbid"}},
          profile::Until{.error = true}, profile::Until{.terminal = true}}) {
        const auto c = profile::completion(until, isError);
        CHECK(c.done(kMove));
        CHECK(c.done(SearchEvent{ErrorEvent{"connection closed"}}));
        CHECK_FALSE(c.done(kMessage));
        CHECK_FALSE(c.done(kInfo));
    }
}

TEST_CASE("ep05_completion an error reply ends it only with until.error and the callback") {
    CHECK(profile::completion({.error = true}, isError).done(kError));
    CHECK_FALSE(profile::completion({.tokens = {"Trans"}}, isError).done(kError));
    // No callback: no event is an error reply.
    CHECK_FALSE(profile::completion({.error = true}, {}).done(kError));
    CHECK(profile::completion({.error = true}, {}).done(kMove));
}

TEST_CASE("ep05_completion a custom tag ends it; other tags do not") {
    const auto c = profile::completion({.customTags = {"forbid", "hashusage"}}, isError);
    CHECK(c.done(kForbid));
    CHECK(c.done(SearchEvent{CustomEvent{"hashusage", {}}}));
    CHECK_FALSE(c.done(kAbout));
    CHECK_FALSE(c.done(kError));
}

TEST_CASE("ep05_completion a token matches a line start or a custom tag equal to it") {
    const auto c = profile::completion({.tokens = {"Transposition table cleared"}}, isError);
    CHECK(c.done(kCleared));
    CHECK(c.done(kUnparsedCleared));
    CHECK_FALSE(c.done(kMessage));
    CHECK_FALSE(c.done(SearchEvent{MessageEvent{"MESSAGE Transposition table cleared"}}));

    // gomo-cli's `--until about`: the parsed ABOUT reply is a CustomEvent tagged `about`.
    const auto about = profile::completion({.tokens = {"about"}}, isError);
    CHECK(about.done(kAbout));
    CHECK_FALSE(about.done(SearchEvent{CustomEvent{"aboutx", {}}}));
}

TEST_CASE("ep05_completion matchesToken reads messages, unparsed lines and custom tags only") {
    CHECK(profile::matchesToken(kCleared, "Transposition"));
    CHECK(profile::matchesToken(kUnparsedCleared, "Transposition"));
    CHECK(profile::matchesToken(kAbout, "about"));
    CHECK_FALSE(profile::matchesToken(kAbout, "ab"));
    CHECK_FALSE(profile::matchesToken(kInfo, ""));
    CHECK_FALSE(profile::matchesToken(kMove, "7"));
    CHECK(profile::matchesToken(kMessage, ""));
}

TEST_CASE("ep05_completion the predicate outlives the Until and callback it was built from") {
    Command::Until c;
    {
        profile::Until until{.error = true, .tokens = {std::string{"DONE"}}};
        auto           callback = [](const SearchEvent& e) { return isError(e); };
        c                       = profile::completion(until, callback);
    }
    CHECK(c.done(SearchEvent{MessageEvent{"DONE"}}));
    CHECK(c.done(kError));
    CHECK_FALSE(c.done(kMessage));
}
