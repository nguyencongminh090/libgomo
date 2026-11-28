// CLI-03: the game model (undo/redo by replay, jump, layout and rules changes, save/load).
#include <doctest.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/command_parser.hpp"
#include "core/game.hpp"

using gomo::BoardLayout;
using gomo::BoardRule;
using gomo::Coord;
using gomo::OpeningRule;
using gomo::Rules;
using gomo::cli::BoardSize;
using gomo::cli::Game;

namespace {

Game freshGame(BoardSize size = {}) {
    auto game = Game::create(size);
    REQUIRE(game.has_value());
    return *game;
}

// Runs one command line through the parser and the game, as the session will.
std::expected<void, gomo::cli::GameError> run(Game& game, std::string_view line) {
    auto action = gomo::cli::parseCommand(line);
    REQUIRE_MESSAGE(action.has_value(), line);
    return game.apply(*action);
}

void runAll(Game& game, std::initializer_list<std::string_view> lines) {
    for (std::string_view line : lines) {
        CAPTURE(line);
        REQUIRE(run(game, line).has_value());
    }
}

std::vector<Coord> recordOf(const Game& game) {
    return {game.record().begin(), game.record().end()};
}

}  // namespace

TEST_CASE("cli03_undo: undo rebuilds the position and keeps the move as redo tail") {
    Game game = freshGame();
    runAll(game, {"play h8", "play i9", "play j10"});
    REQUIRE(game.ply() == 3);

    CHECK(game.undo());
    CHECK(game.ply() == 2);
    CHECK(game.record().size() == 3);
    CHECK(game.position().moves().size() == 2);
    CHECK_FALSE(game.position().occupied(Coord{9, 5}));
    CHECK(game.position().sideToMove() == gomo::Side::Black);
    CHECK(game.canRedo());

    CHECK(game.undo());
    CHECK(game.undo());
    CHECK(game.ply() == 0);
    CHECK_FALSE(game.undo());
    CHECK_FALSE(run(game, "undo").has_value());
    CHECK(run(game, "undo").error().text == "nothing to undo");
}

TEST_CASE("cli03_undo: redo replays the next recorded move") {
    Game game = freshGame();
    runAll(game, {"play h8", "play i9", "undo", "undo"});
    CHECK(game.redo());
    CHECK(game.ply() == 1);
    CHECK(game.position().occupied(Coord{7, 7}));
    REQUIRE(run(game, "redo").has_value());
    CHECK(game.ply() == 2);
    CHECK(game.position().occupied(Coord{8, 6}));
    CHECK_FALSE(game.redo());
    CHECK(run(game, "redo").error().text == "nothing to redo");
}

TEST_CASE("cli03_undo: playing after an undo truncates the redo tail") {
    Game game = freshGame();
    runAll(game, {"play h8", "play i9", "play j10", "undo", "undo", "play a1"});
    CHECK(game.ply() == 2);
    CHECK(recordOf(game) == std::vector<Coord>{{7, 7}, {0, 14}});
    CHECK_FALSE(game.canRedo());
}

TEST_CASE("cli03_undo: a refused move after an undo keeps the redo tail") {
    Game game = freshGame();
    runAll(game, {"play h8", "play i9", "undo"});
    // h8 is occupied: the move is refused and i9 must still be redoable.
    CHECK_FALSE(run(game, "play h8").has_value());
    CHECK(recordOf(game) == std::vector<Coord>{{7, 7}, {8, 6}});
    CHECK(game.canRedo());
}

TEST_CASE("cli03_jump: jumping to a ply replays that prefix and keeps the record") {
    Game game = freshGame();
    runAll(game, {"play h8", "play i9", "play j10", "play k11"});
    REQUIRE(game.jumpTo(1).has_value());
    CHECK(game.ply() == 1);
    CHECK(game.position().moves().size() == 1);
    CHECK(game.position().sideToMove() == gomo::Side::White);
    CHECK(game.record().size() == 4);

    REQUIRE(game.jumpTo(4).has_value());
    CHECK(game.position().occupied(Coord{10, 4}));
    REQUIRE(game.jumpTo(0).has_value());
    CHECK(game.position().moves().empty());

    CHECK(game.jumpTo(5).error().text == "ply must be 0..4, got 5");
    CHECK_FALSE(game.jumpTo(-1).has_value());
    CHECK(game.ply() == 0);
}

TEST_CASE("cli03_layout: block, torus and portal rebuild the position and keep the moves") {
    Game game = freshGame();
    runAll(game, {"play h8", "play i9", "undo", "layout block a1", "layout torus on",
                  "layout portal b2 c3"});
    CHECK(game.layout().blocked == std::vector<Coord>{{0, 14}});
    CHECK(game.layout().torus);
    REQUIRE(game.layout().portals.size() == 1);
    CHECK(game.layout().portals[0] == std::pair{Coord{1, 13}, Coord{2, 12}});
    CHECK(game.position().blocked(Coord{0, 14}));
    CHECK(game.ply() == 1);
    CHECK(game.record().size() == 2);
    CHECK(game.position().occupied(Coord{7, 7}));

    // Second block on a cell and the same portal in either order remove them.
    runAll(game, {"layout block a1", "layout portal c3 b2", "layout torus off"});
    CHECK(game.layout() == BoardLayout{});
    CHECK(game.ply() == 1);
}

TEST_CASE("cli03_layout: blocking a cell under a stone is refused and the old game kept") {
    Game game = freshGame();
    runAll(game, {"layout torus on", "play h8", "play i9"});
    const Game before = game;

    auto blocked = run(game, "layout block h8");
    REQUIRE_FALSE(blocked.has_value());
    CHECK(blocked.error().text == "move 1 (h8): cell is blocked");
    CHECK(game == before);

    // The redo tail counts too: a later redo must not land on a wall.
    REQUIRE(game.undo());
    const Game undone = game;
    CHECK(run(game, "layout block i9").error().text == "move 2 (i9): cell is blocked");
    CHECK(game == undone);

    CHECK(game.setLayout(BoardLayout{.blocked = {{20, 0}}}).error().text ==
          "a layout cell is off the 15x15 board");
    CHECK(run(game, "layout block p1").error().text == "p1 is off the 15x15 board");
    CHECK(run(game, "layout portal a1 a1").error().text == "a portal needs two different cells");
    CHECK(game == undone);
}

TEST_CASE("cli03_layout: playing on a blocked cell is refused") {
    Game game = freshGame();
    runAll(game, {"layout block h8"});
    CHECK(run(game, "play h8").error().text == "h8: cell is blocked");
    CHECK(game.record().empty());
}

TEST_CASE("cli03_rules: rule replaces board, opening and maxmoves and keeps extensions") {
    Game game = freshGame();
    runAll(game, {"ext rule caro 8", "rule renju opening swap2 maxmoves 200"});
    CHECK(game.rules().board == BoardRule::Renju);
    CHECK(game.rules().opening == OpeningRule::Swap2);
    CHECK(game.rules().maxMoves == 200);
    CHECK(game.rules().extensions.at("caro") == gomo::Value{std::int64_t{8}});

    runAll(game, {"rule standard"});
    CHECK(game.rules().board == BoardRule::Standard);
    CHECK(game.rules().opening == OpeningRule::FreeOpen);
    CHECK_FALSE(game.rules().maxMoves.has_value());
    CHECK(game.rules().extensions.size() == 1);
}

TEST_CASE("cli03_rules: invalid rules report the RulesError and keep the old rules") {
    Game game = freshGame();
    runAll(game, {"rule renju"});
    const Rules before = game.rules();
    auto        result = game.setRules(Rules{.maxMoves = 0});
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().text == "maxmoves must be a positive integer");
    CHECK(game.rules() == before);

    auto created = Game::create({}, Rules{.maxMoves = -3});
    REQUIRE_FALSE(created.has_value());
    CHECK(created.error().text == "maxmoves must be a positive integer");
}

TEST_CASE("cli03_new: new clears the moves and keeps or changes the size") {
    Game game = freshGame();
    runAll(game, {"layout block a1", "rule renju", "play h8", "play i9", "undo"});
    runAll(game, {"new"});
    CHECK(game.record().empty());
    CHECK(game.ply() == 0);
    CHECK(game.size() == BoardSize{15, 15});
    CHECK(game.rules().board == BoardRule::Renju);
    CHECK(game.layout().blocked.size() == 1);

    runAll(game, {"new 20 15"});
    CHECK(game.size() == BoardSize{20, 15});
    CHECK(game.position().width() == 20);
    CHECK(game.position().blocked(Coord{0, 14}));
}

TEST_CASE("cli03_new: size bounds and layout fit are checked, the old game kept") {
    Game game = freshGame();
    runAll(game, {"play h8"});
    const Game before = game;

    CHECK(game.newGame(BoardSize{0, 15}).error().text == "board side must be 1..1024");
    CHECK(game.newGame(BoardSize{15, 1025}).error().text == "board side must be 1..1024");
    CHECK(game == before);

    runAll(game, {"layout block o1"});  // (14,14)
    const Game blocked = game;
    CHECK(run(game, "new 10 10").error().text == "a layout cell is off the 10x10 board");
    CHECK(game == blocked);

    CHECK(game.newGame(BoardSize{1024, 1}).error().text == "a layout cell is off the 1024x1 board");
    REQUIRE(run(game, "layout block o1").has_value());
    REQUIRE(game.newGame(BoardSize{1024, 1}).has_value());
    CHECK(game.size() == BoardSize{1024, 1});

    auto bad = Game::create(BoardSize{1025, 5});
    REQUIRE_FALSE(bad.has_value());
    CHECK(bad.error().text == "board side must be 1..1024");
}

TEST_CASE("cli03_bounds: coordinates off the board are refused with the typed text") {
    Game game = freshGame(BoardSize{9, 9});
    CHECK(run(game, "play j1").error().text == "j1 is off the 9x9 board");
    CHECK(run(game, "play a10").error().text == "a10 is off the 9x9 board");
    CHECK(run(game, "play 9,0").error().text == "9,0 is off the 9x9 board");
    CHECK(run(game, "play 0,9").error().text == "0,9 is off the 9x9 board");
    CHECK(game.play(Coord{-1, 0}).error().text == "-1,0 is off the 9x9 board");
    CHECK(game.record().empty());

    REQUIRE(run(game, "play i9").has_value());  // top-right corner
    REQUIRE(run(game, "play a1").has_value());  // bottom-left corner
    CHECK(recordOf(game) == std::vector<Coord>{{8, 0}, {0, 8}});
    CHECK(run(game, "play 8,0").error().text == "i9: cell is occupied");
}

TEST_CASE("cli03_bounds: commands that are not board commands are refused by apply") {
    Game game = freshGame();
    CHECK(run(game, "go").error().text == "not a board command");
    CHECK(run(game, "save x.txt").error().text == "not a board command");
    CHECK(run(game, "play best").error().text == "play best needs a best move from a search");
}

TEST_CASE("cli03_save: the script lists size, rules, layout, extensions, moves and cursor") {
    Game game = freshGame(BoardSize{9, 9});
    runAll(game, {"rule standard opening swap1 maxmoves 50", "layout torus on", "layout block a1",
                  "layout portal b2 c3", "ext rule caro 8", "ext layout note \"a b\"", "play e5",
                  "play f6", "undo"});
    auto script = game.save();
    REQUIRE(script.has_value());
    CHECK(*script == "# gomo-cli game script\n"
                     "new 9 9\n"
                     "rule standard opening swap1 maxmoves 50\n"
                     "layout torus on\n"
                     "layout block a1\n"
                     "layout portal b2 c3\n"
                     "ext rule caro 8\n"
                     "ext layout note \"a b\"\n"
                     "play e5\n"
                     "play f6\n"
                     "undo\n");
}

TEST_CASE("cli03_save: extension values the command line cannot type make save fail") {
    Game  game                = freshGame();
    Rules rules               = game.rules();
    rules.extensions["moves"] = gomo::Value{std::vector<Coord>{{1, 1}}};
    REQUIRE(game.setRules(rules).has_value());
    auto script = game.save();
    REQUIRE_FALSE(script.has_value());
    CHECK(script.error().text == "extension 'moves' has a type the script cannot hold");

    Game        empty     = freshGame();
    BoardLayout layout    = empty.layout();
    layout.extensions[""] = gomo::Value{true};
    REQUIRE(empty.setLayout(layout).has_value());
    CHECK(empty.save().error().text == "an extension key is empty");
}

TEST_CASE("cli03_load: a saved game loads back equal, extensions, layout and rules included") {
    Game game = freshGame(BoardSize{19, 17});
    runAll(game, {"rule renju opening swap2 maxmoves 300", "layout torus on", "layout block s1",
                  "layout block a17", "layout portal c3 d4", "layout portal 0,0 18,0", "play j9",
                  "play k10", "play l11", "undo", "undo"});
    Rules rules                        = game.rules();
    rules.extensions["int"]            = gomo::Value{std::int64_t{-12}};
    rules.extensions["bool"]           = gomo::Value{true};
    rules.extensions["real"]           = gomo::Value{2.0};
    rules.extensions["tiny"]           = gomo::Value{1e-30};
    rules.extensions["text"]           = gomo::Value{std::string{"12"}};
    rules.extensions["quoted"]         = gomo::Value{std::string{R"(say "hi" \w)"}};
    rules.extensions["key with space"] = gomo::Value{std::string{"true"}};
    REQUIRE(game.setRules(rules).has_value());
    BoardLayout layout         = game.layout();
    layout.extensions["cross"] = gomo::Value{Coord{3, 4}};
    layout.extensions["flag"]  = gomo::Value{false};
    REQUIRE(game.setLayout(layout).has_value());
    game.setLimits(gomo::Limits{.maxDepth = 7});

    auto script = game.save();
    REQUIRE(script.has_value());
    CAPTURE(*script);

    Game loaded = freshGame();
    loaded.setLimits(gomo::Limits{.maxDepth = 7});
    auto result = loaded.load(*script);
    REQUIRE_MESSAGE(result.has_value(), result.error().text);
    CHECK(loaded.size() == game.size());
    CHECK(loaded.rules() == game.rules());
    CHECK(loaded.layout() == game.layout());
    CHECK(recordOf(loaded) == recordOf(game));
    CHECK(loaded.ply() == 1);
    CHECK(loaded == game);
}

TEST_CASE("cli03_load: comments, blank lines and CRLF are accepted; limits are kept") {
    Game game = freshGame();
    game.setLimits(gomo::Limits{.maxNodes = 1000});
    REQUIRE(game.load("# hand written\r\n\r\n  new 9 9\r\n   # indented comment\nplay e5\n"
                      "play 0,0")
                .has_value());
    CHECK(game.size() == BoardSize{9, 9});
    CHECK(recordOf(game) == std::vector<Coord>{{4, 4}, {0, 0}});
    CHECK(game.limits().maxNodes == 1000);
}

TEST_CASE("cli03_load: a script starts from the default game, not the current one") {
    Game game = freshGame(BoardSize{9, 9});
    runAll(game, {"layout torus on", "rule renju", "ext rule caro 8", "play e5"});
    REQUIRE(game.load("play h8\n").has_value());
    CHECK(game.size() == BoardSize{15, 15});
    CHECK(game.rules() == Rules{});
    CHECK(game.layout() == BoardLayout{});
    CHECK(recordOf(game) == std::vector<Coord>{{7, 7}});
}

TEST_CASE("cli03_load: non-board commands are rejected with their line, old game kept") {
    Game game = freshGame();
    runAll(game, {"play h8"});
    const Game before = game;
    for (std::string_view bad :
         {"go time=100", "analyze", "cmd YXVCF", "raw ABOUT", "engine restart", "save a.txt",
          "load b.txt", "quit", "stop", "play best"}) {
        CAPTURE(bad);
        const std::string script = "new 9 9\nplay e5\n" + std::string(bad) + "\nplay f6\n";
        auto              result = game.load(script);
        REQUIRE_FALSE(result.has_value());
        CHECK(result.error().line == 3);
        const std::string head =
            bad == "play best" ? "play best" : std::string(bad.substr(0, bad.find(' ')));
        CHECK(result.error().text == "'" + head + "' is not allowed in a game script");
        CHECK(game == before);
    }
}

TEST_CASE("cli03_load: malformed or refused lines fail with their line, old game kept") {
    Game game = freshGame();
    runAll(game, {"play h8", "play i9", "undo"});
    const Game before = game;

    auto parse = game.load("new 9 9\n\nplay zz\n");
    REQUIRE_FALSE(parse.has_value());
    CHECK(parse.error().line == 3);
    CHECK(parse.error().text.starts_with("column 6: "));
    CHECK(game == before);

    auto unknown = game.load("frobnicate\n");
    REQUIRE_FALSE(unknown.has_value());
    CHECK(unknown.error() == gomo::cli::LoadError{1, "column 1: unknown command 'frobnicate'"});
    CHECK(game == before);

    auto refused = game.load("new 9 9\nplay e5\nplay e5\n");
    REQUIRE_FALSE(refused.has_value());
    CHECK(refused.error() == gomo::cli::LoadError{3, "e5: cell is occupied"});
    CHECK(game == before);

    auto blocked = game.load("play e5\nlayout block e5\n");
    REQUIRE_FALSE(blocked.has_value());
    CHECK(blocked.error() == gomo::cli::LoadError{2, "move 1 (e5): cell is blocked"});
    CHECK(game == before);
}
