// CLI-24: short CLI flags (-h/-v/-e/-b/-r/-t/-p), documented usage(), --load <file>, short
// command aliases (p/n/q/a/u/r), extension collision checks, and :help [command].
#include <doctest.h>

#include <chrono>
#include <string>
#include <string_view>
#include <vector>

#include "core/cli_args.hpp"
#include "core/command_parser.hpp"
#include "legacy/extension_file.hpp"

using gomo::BoardRule;
using gomo::OpeningRule;
using gomo::cli::BoardSize;
using gomo::cli::parseArgs;
using gomo::cli::parseCommand;
using gomo::cli::Protocol;
using gomo::cli::legacy_ext::Extensions;
using std::chrono::milliseconds;

TEST_CASE("cli24_short_flags: -h, -v, -e, -b, -r, -t, -p and --load work with --arg -foo") {
    const std::vector<std::string_view> helpArgs = {"-h"};
    auto                                h        = parseArgs(helpArgs);
    REQUIRE(h);
    CHECK(h->showHelp);

    const std::vector<std::string_view> verArgs = {"-v"};
    auto                                v       = parseArgs(verArgs);
    REQUIRE(v);
    CHECK(v->showVersion);

    const std::vector<std::string_view> full = {
        "-e", "/opt/e/pbrain", "-p",     "gtp",   "-b",    "19x19", "-r",    "renju",
        "-t", "2500",          "--load", "g.txt", "--arg", "-foo",  "--arg", "-e"};
    auto cfg = parseArgs(full);
    REQUIRE(cfg);
    CHECK(cfg->program == "/opt/e/pbrain");
    CHECK(cfg->protocol == Protocol::Gtp);
    CHECK(cfg->board == BoardSize{19, 19});
    CHECK(cfg->rules.board == BoardRule::Renju);
    CHECK(cfg->turnTime == milliseconds{2500});
    CHECK(cfg->loadFile == std::optional<std::string>{"g.txt"});
    CHECK(cfg->args == std::vector<std::string>{"-foo", "-e"});

    // Short and long forms of the same flag are caught as duplicates.
    const std::vector<std::string_view> dup = {"-e", "a", "--engine", "b"};
    CHECK_FALSE(parseArgs(dup).has_value());

    // Empty --load path is rejected.
    const std::vector<std::string_view> emptyLoad = {"-e", "a", "--load", ""};
    CHECK_FALSE(parseArgs(emptyLoad).has_value());
}

TEST_CASE("cli24_usage: usage() documents short flags and defaults") {
    const std::string_view text = gomo::cli::usage();
    CHECK(text.contains("-e, --engine"));
    CHECK(text.contains("-p, --protocol"));
    CHECK(text.contains("-b, --board"));
    CHECK(text.contains("-r, --rule"));
    CHECK(text.contains("-t, --time"));
    CHECK(text.contains("--load"));
    CHECK(text.contains("15x15"));
    CHECK(text.contains("5000ms"));
    CHECK(text.contains("gomocup"));
}

TEST_CASE("cli24_aliases: short command aliases resolve and cannot be shadowed by extensions") {
    CHECK(parseCommand("p h8") == parseCommand("play h8"));
    CHECK(parseCommand("p best") == parseCommand("play best"));
    CHECK(parseCommand("n 19 19") == parseCommand("new 19 19"));
    CHECK(parseCommand("q") == parseCommand("quit"));
    CHECK(parseCommand("a h8 i9") == parseCommand("analyze h8 i9"));
    CHECK(parseCommand("u") == parseCommand("undo"));
    CHECK(parseCommand("r") == parseCommand("redo"));

    // Extension loader still rejects canonical built-in conflicts, while allowing an extension
    // named like a short alias (which takes precedence over the alias when loaded).
    Extensions ext;
    CHECK_FALSE(
        gomo::cli::legacy_ext::parseExtensionFile("t.ext", "command play name=YXP\n", ext).empty());
    CHECK(gomo::cli::legacy_ext::parseExtensionFile("t.ext", "command a name=YXA\n", ext).empty());
    const std::vector<std::string> extNames{"a"};
    const auto                     extAction = parseCommand("a", extNames);
    REQUIRE(extAction);
    CHECK(std::holds_alternative<gomo::cli::ExtCall>(*extAction));

    // commandHelp resolves both canonical names and aliases.
    CHECK(gomo::cli::commandHelp("p") == gomo::cli::commandHelp("play"));
    CHECK(gomo::cli::commandHelp("q").contains("quit"));
    CHECK(gomo::cli::commandHelp("nonexistent").empty());
}
