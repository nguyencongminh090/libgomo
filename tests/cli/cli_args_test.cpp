// CLI-02: startup flags -> Config (planning gomo-cli, F7; owner answers 2026-11-28).
#include <doctest.h>

#include <chrono>
#include <string>
#include <string_view>
#include <vector>

#include "core/cli_args.hpp"

using gomo::BoardRule;
using gomo::OpeningRule;
using gomo::cli::BoardSize;
using gomo::cli::Config;
using gomo::cli::parseArgs;
using std::chrono::milliseconds;

namespace {

std::expected<Config, gomo::cli::ArgsError> parse(std::vector<std::string_view> args) {
    return parseArgs(args);
}

}  // namespace

TEST_CASE("cli02_args: defaults follow the owner answers") {
    const auto config = parse({"--engine", "../Lab/rapfi/pbrain-rapfi"});
    REQUIRE(config.has_value());
    CHECK(config->program == "../Lab/rapfi/pbrain-rapfi");
    CHECK(config->workingDirectory == "../Lab/rapfi");
    CHECK(config->args.empty());
    CHECK_FALSE(config->mergeStderr);
    CHECK(config->board == BoardSize{15, 15});
    CHECK(config->rules == gomo::Rules{});
    CHECK(config->turnTime == milliseconds{5000});
    CHECK_FALSE(config->grace.has_value());
    CHECK(config->extFiles.empty());
    CHECK_FALSE(config->showHelp);
    CHECK_FALSE(config->showVersion);
}

TEST_CASE("cli02_args: every flag fills its field") {
    const auto config =
        parse({"--engine=/opt/e/pbrain", "--arg", "-v", "--arg", "--threads=2", "--cwd", "/tmp/run",
               "--stderr", "--board", "20x19", "--rule", "renju opening swap2 maxmoves 100",
               "--time", "1500", "--grace", "500", "--ext", "a.ext", "--ext=b.ext"});
    REQUIRE_MESSAGE(config.has_value(), (config ? std::string{} : config.error().text));
    CHECK(config->program == "/opt/e/pbrain");
    CHECK(config->args == std::vector<std::string>{"-v", "--threads=2"});
    CHECK(config->workingDirectory == "/tmp/run");
    CHECK(config->mergeStderr);
    CHECK(config->board == BoardSize{20, 19});
    CHECK(config->rules.board == BoardRule::Renju);
    CHECK(config->rules.opening == OpeningRule::Swap2);
    CHECK(config->rules.maxMoves == 100);
    CHECK(config->turnTime == milliseconds{1500});
    CHECK(config->grace == milliseconds{500});
    CHECK(config->extFiles == std::vector<std::string>{"a.ext", "b.ext"});
}

TEST_CASE("cli02_args: time 0 means no limit and the working directory has fallbacks") {
    const auto noLimit = parse({"--engine", "e/pbrain", "--time", "0"});
    REQUIRE(noLimit.has_value());
    CHECK_FALSE(noLimit->turnTime.has_value());

    struct Row {
        std::vector<std::string_view> args;
        std::string                   cwd;
    };
    const std::vector<Row> rows{
        {{"--engine", "pbrain-rapfi"}, ""},  // looked up in PATH: inherit
        {{"--engine", "/pbrain"}, "/"},
        {{"--engine", "./pbrain"}, "."},
        {{"--engine", "a/b/pbrain"}, "a/b"},
        {{"--engine", "a/b/pbrain", "--cwd", ""}, ""},  // an explicit empty --cwd inherits
        {{"--cwd", "x", "--engine", "a/b/pbrain"}, "x"},
    };
    for (const Row& row : rows) {
        CAPTURE(row.args.back());
        const auto config = parseArgs(row.args);
        REQUIRE(config.has_value());
        CHECK(config->workingDirectory == row.cwd);
    }
}

TEST_CASE("cli02_args: help and version need no engine") {
    const auto help = parse({"--help"});
    REQUIRE(help.has_value());
    CHECK(help->showHelp);
    const auto version = parse({"--version"});
    REQUIRE(version.has_value());
    CHECK(version->showVersion);
    CHECK(gomo::cli::usage().find("--engine") != std::string_view::npos);
}

TEST_CASE("cli02_args: malformed flags are rejected with a message naming the flag") {
    struct Row {
        std::vector<std::string_view> args;
        std::string                   message;  // substring of ArgsError::text
    };
    const std::vector<Row> rows{
        {{}, "--engine is required"},
        {{"--stderr"}, "--engine is required"},
        {{"--engine"}, "--engine: missing value"},
        {{"--engine="}, "--engine: empty path"},
        {{"--engine", "x", "--engine", "y"}, "--engine: given twice"},
        {{"--engine", "x", "--time", "1", "--time", "2"}, "--time: given twice"},
        {{"--foo"}, "unknown flag '--foo'"},
        {{"-e", "x"}, "unexpected argument '-e'"},
        {{"pbrain"}, "unexpected argument 'pbrain'"},
        {{"--engine", "x", "--arg"}, "--arg: missing value"},
        {{"--engine", "x", "--board", "15"}, "--board: expected WxH"},
        {{"--engine", "x", "--board", "0x15"}, "--board"},
        {{"--engine", "x", "--board", "15x1025"}, "--board"},
        {{"--engine", "x", "--board", "axb"}, "--board"},
        {{"--engine", "x", "--board", "15x"}, "--board"},
        {{"--engine", "x", "--time", "-1"}, "--time: expected milliseconds"},
        {{"--engine", "x", "--time", "5s"}, "--time"},
        {{"--engine", "x", "--grace", "x"}, "--grace: expected milliseconds"},
        {{"--engine", "x", "--rule", "xyz"}, "--rule: unknown board rule 'xyz'"},
        {{"--engine", "x", "--rule", "renju maxmoves 0"}, "--rule: maxmoves"},
        {{"--engine", "x", "--rule", "renju opening"}, "--rule: missing value"},
        {{"--engine", "x", "--stderr=1"}, "--stderr: takes no value"},
    };
    for (const Row& row : rows) {
        const auto config = parseArgs(row.args);
        REQUIRE_FALSE(config.has_value());
        CAPTURE(config.error().text);
        CHECK(config.error().text.find(row.message) != std::string::npos);
    }
}
