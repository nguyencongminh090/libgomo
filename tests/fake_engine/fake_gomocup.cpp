// A scripted Gomocup engine for the gomo-cli integration tests (CLI-05). Single-threaded: it reads
// stdin line by line, answers on stdout (line-buffered) and exits on END or end of input in every
// mode, so closing the transport never needs a signal.
//
// Flags (any order):
//   --replay <file>     a search prints the fixture's lines after its first `OK` (comments
//                       skipped); a move line in it ends the search, else the fake picks a move
//   --think             a search prints one info line, then waits for YXSTOP before its move
//   --silent            a search never answers, YXSTOP included (DeadlineEngine timeout)
//   --search-error      a search prints `ERROR fake warning` before its move (non-fatal)
//   --analyze-error     YXANALZ answers only `ERROR No valid analyze move`
//   --analyze-check     YXANALZ checks each entry like Rapfi V2: a taken or off-board cell prints
//                       `ERROR Coord is not valid or empty.`; none left gives `ERROR No valid
//                       analyze move`; else one `(k)` line per cell at two depths, a summary with
//                       nodes and time, then the first cell (after YXSTOP with --think)
//   --v3                no YXANALZ, like Rapfi V3: `ERROR Unknown command: YXANALZ`, and the
//                       coordinate lines and DONE that follow are unknown commands too
//   --die-on-search N   the first search exits with status N at once
//   --about-name <text> the ABOUT reply's name is <text> instead of `fake` (CLI-13: control bytes)
//   --error-text <text> --search-error prints `ERROR <text>` instead of `ERROR fake warning`
// Commands: START n, RECTSTART w,h, INFO ..., BEGIN, BOARD/YXBOARD ... DONE (x,y,c; c=3 is a
// wall), TURN x,y, YXSTOP, YXANALZ x,y ... DONE, ABOUT, ECHO <text> (prints <text>), END. Like
// Rapfi, lines other than YXSTOP that arrive while thinking are dropped.
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {

struct Options {
    std::string replay;
    bool        think{false};
    bool        silent{false};
    bool        searchError{false};
    bool        analyzeError{false};
    bool        analyzeCheck{false};
    bool        v3{false};
    int         dieOnSearch{-1};
    std::string aboutName{"fake"};
    std::string errorText{"fake warning"};
};

struct Board {
    int                           width{15};
    int                           height{15};
    std::set<std::pair<int, int>> taken;  // stones and walls
};

void say(const std::string& line) {
    std::fputs(line.c_str(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

// Reads one line from stdin; false at end of input.
bool readLine(std::string& line) {
    if (!std::getline(std::cin, line)) return false;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    return true;
}

std::optional<std::pair<int, int>> parseXy(const std::string& text) {
    int                x = 0;
    int                y = 0;
    char               comma{};
    std::istringstream in(text);
    if (!(in >> x >> comma >> y) || comma != ',') return std::nullopt;
    return std::pair{x, y};
}

bool isMoveLine(const std::string& line) {
    const auto xy = parseXy(line);
    return xy && line.find(' ') == std::string::npos &&
           line == std::to_string(xy->first) + "," + std::to_string(xy->second);
}

// The first free cell, scanning row-major from the centre row.
std::pair<int, int> pickMove(const Board& board) {
    for (int dy = 0; dy < board.height; ++dy) {
        const int y = (board.height / 2 + dy) % board.height;
        for (int dx = 0; dx < board.width; ++dx) {
            const int x = (board.width / 2 + dx) % board.width;
            if (!board.taken.contains({x, y})) return {x, y};
        }
    }
    return {0, 0};
}

// Reads `x,y[,c]` lines until DONE into the board; false at end of input.
bool readBlock(Board& board, std::vector<std::pair<int, int>>* list) {
    std::string line;
    while (readLine(line)) {
        if (line == "DONE") return true;
        if (auto xy = parseXy(line)) {
            if (list) {
                list->push_back(*xy);
            } else {
                board.taken.insert(*xy);
            }
        }
    }
    return false;
}

// Waits for YXSTOP, dropping other lines; false at end of input.
bool waitForStop() {
    std::string line;
    for (;;) {
        if (!readLine(line)) return false;
        if (line == "YXSTOP") return true;
    }
}

// Runs one search; false when the input ended meanwhile.
bool search(const Options& options, Board& board) {
    if (options.dieOnSearch >= 0) std::exit(options.dieOnSearch);
    if (options.silent) {
        std::string line;
        while (readLine(line)) {
            if (line == "END") std::exit(0);
        }
        return false;
    }
    if (options.searchError) say("ERROR " + options.errorText);
    if (!options.replay.empty()) {
        std::ifstream in(options.replay);
        std::string   line;
        bool          afterOk = false;
        while (std::getline(in, line)) {
            if (line.empty() || line.front() == '#') continue;
            if (!afterOk) {
                afterOk = line == "OK";
                continue;
            }
            say(line);
            if (isMoveLine(line)) return true;
        }
    }
    say("MESSAGE Depth 1-1 | Eval 0 | Time 0ms | H8");
    if (options.think && !waitForStop()) return false;
    const auto [x, y] = pickMove(board);
    board.taken.insert({x, y});
    say(std::to_string(x) + "," + std::to_string(y));
    return true;
}

// Rapfi's move text: column letter from `A`, then the 1-based row from the top.
std::string rapfiText(std::pair<int, int> xy) {
    return std::string(1, static_cast<char>('A' + xy.first)) + std::to_string(xy.second + 1);
}

// YXANALZ in --analyze-check mode; false when the input ended meanwhile.
bool analyzeChecked(const Options& options, Board& board,
                    const std::vector<std::pair<int, int>>& list) {
    std::vector<std::pair<int, int>> valid;
    for (const auto& xy : list) {
        const bool on =
            xy.first >= 0 && xy.second >= 0 && xy.first < board.width && xy.second < board.height;
        if (!on || board.taken.contains(xy)) {
            say("ERROR Coord is not valid or empty.");
        } else if (std::find(valid.begin(), valid.end(), xy) == valid.end()) {
            valid.push_back(xy);
        }
    }
    if (valid.empty()) {
        say("ERROR No valid analyze move");
        return true;
    }
    for (int depth = 2; depth <= 3; ++depth) {
        for (std::size_t k = 0; k < valid.size(); ++k) {
            say("MESSAGE (" + std::to_string(k + 1) + ") " +
                std::to_string(40 - 10 * static_cast<int>(k)) + " | " + std::to_string(depth) +
                "-" + std::to_string(depth + 1) + " | " + rapfiText(valid[k]) + " " +
                rapfiText(pickMove(board)));
        }
        say("MESSAGE Depth " + std::to_string(depth) + "-" + std::to_string(depth + 1) +
            " | Eval 30 | Time 5ms | " + rapfiText(valid.front()));
    }
    say("MESSAGE Speed 400K | Depth 3-4 | Eval 30 | Node 2000 | Time 5ms");
    if (options.think && !waitForStop()) return false;
    say(std::to_string(valid.front().first) + "," + std::to_string(valid.front().second));
    return true;
}

Options parseOptions(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--replay" && i + 1 < argc) options.replay = argv[++i];
        if (arg == "--think") options.think = true;
        if (arg == "--silent") options.silent = true;
        if (arg == "--search-error") options.searchError = true;
        if (arg == "--analyze-error") options.analyzeError = true;
        if (arg == "--analyze-check") options.analyzeCheck = true;
        if (arg == "--v3") options.v3 = true;
        if (arg == "--die-on-search" && i + 1 < argc) options.dieOnSearch = std::atoi(argv[++i]);
        if (arg == "--about-name" && i + 1 < argc) options.aboutName = argv[++i];
        if (arg == "--error-text" && i + 1 < argc) options.errorText = argv[++i];
    }
    return options;
}

}  // namespace

int main(int argc, char** argv) {
    const Options options = parseOptions(argc, argv);
    Board         board;
    std::string   line;
    while (readLine(line)) {
        std::istringstream words(line);
        std::string        head;
        words >> head;
        if (head == "START") {
            words >> board.width;
            board.height = board.width;
            board.taken.clear();
            say("OK");
        } else if (head == "RECTSTART") {
            std::string size;
            words >> size;
            if (auto wh = parseXy(size)) std::tie(board.width, board.height) = *wh;
            board.taken.clear();
            say("OK");
        } else if (head == "INFO" || head == "YXSTOP") {
            // Settings need no reply; YXSTOP while idle is ignored, as by Rapfi.
        } else if (head == "BEGIN") {
            if (!search(options, board)) return 0;
        } else if (head == "BOARD") {
            if (!readBlock(board, nullptr) || !search(options, board)) return 0;
        } else if (head == "YXBOARD") {
            if (!readBlock(board, nullptr)) return 0;
        } else if (head == "TURN") {
            std::string at;
            words >> at;
            if (auto xy = parseXy(at)) board.taken.insert(*xy);
            if (!search(options, board)) return 0;
        } else if (head == "YXANALZ") {
            if (options.v3) {
                // Rapfi V3 runProtocol: the list lines are then read as commands (AUD-08).
                say("ERROR Unknown command: YXANALZ");
                continue;
            }
            std::vector<std::pair<int, int>> list;
            if (!readBlock(board, &list)) return 0;
            if (options.analyzeCheck) {
                if (!analyzeChecked(options, board, list)) return 0;
                continue;
            }
            if (options.analyzeError || list.empty()) {
                say("ERROR No valid analyze move");
                continue;
            }
            say("MESSAGE (1) 30 | 2-3 | H8");
            if (options.think && !waitForStop()) return 0;
            say(std::to_string(list.front().first) + "," + std::to_string(list.front().second));
        } else if (head == "ABOUT") {
            say("name=\"" + options.aboutName +
                "\", version=\"1.0\", author=\"libgomo tests\", country=\"none\"");
        } else if (head == "ECHO") {
            // CLI-09: prints the rest of the line, so a test can script any reply.
            say(line.size() > 5 ? line.substr(5) : std::string{});
        } else if (head == "END") {
            return 0;
        } else {
            say("ERROR Unknown command: " + head);
        }
    }
    return 0;
}
