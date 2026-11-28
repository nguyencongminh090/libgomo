// CLI-13: the shared escape rule for engine text (console and status bar) and its length cap.
#include <doctest.h>

#include <string>

#include "core/console.hpp"
#include "core/text_escape.hpp"

using gomo::cli::escapeControls;

TEST_CASE("cli13_escape: C0 controls and DEL become \\xNN as in the console") {
    CHECK(escapeControls("a\x1B[2Jb") == "a\\x1B[2Jb");
    CHECK(escapeControls("bell\x07 tab\t del\x7F") == "bell\\x07 tab\\x09 del\\x7F");
    CHECK(escapeControls(std::string{"nul\0x", 5}) == "nul\\x00x");
    CHECK(escapeControls("") == "");
    CHECK(escapeControls("plain ASCII, back\\slash ~") == "plain ASCII, back\\slash ~");
}

TEST_CASE("cli13_escape: a UTF-8 C1 control is escaped byte by byte, a raw C1 byte alone") {
    CHECK(escapeControls("x\xC2\x9B"
                         "31m") == "x\\xC2\\x9B31m");
    CHECK(escapeControls("\xC2\x80\xC2\x9F") == "\\xC2\\x80\\xC2\\x9F");
    CHECK(escapeControls("x\x9B"
                         "31m") == "x\\x9B31m");
    CHECK(escapeControls("\x85") == "\\x85");
}

TEST_CASE("cli13_escape: valid UTF-8 text passes through unchanged") {
    // U+00A0 (C2 A0) is the first code point after C1; Vietnamese and CJK hold continuation
    // bytes in 0x80-0x9F (e.g. `ệ` E1 BB 87, `中` E4 B8 AD).
    const std::string text =
        "\xC2\xA0 Vi\xE1\xBB\x87t Nam \xE4\xB8\xAD\xE6\x96\x87 \xF0\x9F\x8E\xB2";
    CHECK(escapeControls(text) == text);
}

TEST_CASE("cli13_escape: bytes outside a valid UTF-8 sequence are escaped") {
    CHECK(escapeControls("ab\xE4\xB8") == "ab\\xE4\\xB8");                // truncated at the end
    CHECK(escapeControls("\xE4\x1B[") == "\\xE4\\x1B[");                  // lead, then ESC
    CHECK(escapeControls("\xC0\x9B") == "\\xC0\\x9B");                    // overlong C1
    CHECK(escapeControls("\xE0\x82\x9B") == "\\xE0\\x82\\x9B");           // overlong C1, 3 bytes
    CHECK(escapeControls("\xED\xA0\x80") == "\\xED\\xA0\\x80");           // a surrogate
    CHECK(escapeControls("\xF5\x80\x80\x80") == "\\xF5\\x80\\x80\\x80");  // above U+10FFFF
}

TEST_CASE("cli13_escape: escaping twice changes nothing") {
    const std::string once = escapeControls("a\x1B\xC2\x9B\x9B\xE4\xB8\xAD\\x41");
    CHECK(escapeControls(once) == once);
}

TEST_CASE("cli13_escape: the console uses the same rule, C1 included") {
    gomo::cli::ConsoleLog log;
    log.add(gomo::cli::ConsoleKind::Unparsed, "<< ", "a\x1B\xC2\x9B\xE4\xB8\xAD");
    const auto view = log.makeView(10);
    REQUIRE_FALSE(view.rows.empty());
    CHECK(view.rows.back().text == "<< a\\x1B\\xC2\\x9B\xE4\xB8\xAD");
}

TEST_CASE("cli13_cap: text within the cap is kept whole") {
    CHECK(escapeControls("abcd", 4) == "abcd");
    CHECK(escapeControls("\x1B", 4) == "\\x1B");
    CHECK(escapeControls("\xE4\xB8\xAD\xE6\x96\x87", 2) == "\xE4\xB8\xAD\xE6\x96\x87");
}

TEST_CASE("cli13_cap: a longer text is cut at a character and ends with an ellipsis") {
    CHECK(escapeControls("abcdef", 4) == "abc…");
    // A multi-byte character is never split: three CJK characters cut to two plus the ellipsis.
    CHECK(escapeControls("\xE4\xB8\xAD\xE6\x96\x87\xE5\xAD\x97\xE5\xAD\x97", 3) ==
          "\xE4\xB8\xAD\xE6\x96\x87…");
}

TEST_CASE("cli13_cap: an escape is never split by the cut") {
    // `ab` + `\x1B` is six characters; with a cap of 5 the whole escape goes.
    CHECK(escapeControls("ab\x1B"
                         "c",
                         5) == "ab…");
    // A UTF-8 C1 escape is eight characters and goes whole too.
    CHECK(escapeControls("a\xC2\x9B", 8) == "a…");
    CHECK(escapeControls("a\xC2\x9B", 9) == "a\\xC2\\x9B");
}
