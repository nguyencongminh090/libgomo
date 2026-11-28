// CLI-04: the raw-log Transport decorator over a StreamTransport (planning thread model rule 4).
#include <doctest.h>

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <expected>
#include <mutex>
#include <optional>
#include <sstream>
#include <streambuf>
#include <string>
#include <string_view>
#include <thread>
#include <variant>
#include <vector>

#include "core/event_queue.hpp"
#include "gomo/parse/gomocup_parser.hpp"
#include "gomo/transport/stream_transport.hpp"
#include "wiring/raw_log_transport.hpp"

using gomo::CloseReason;
using gomo::StreamTransport;
using gomo::TransportError;
using gomo::TransportListener;
using gomo::cli::Closed;
using gomo::cli::EngineEvent;
using gomo::cli::EventQueue;
using gomo::cli::LineDirection;
using gomo::cli::LineKind;
using gomo::cli::QueueItem;
using gomo::cli::RawLine;
using gomo::cli::RawLogTransport;

namespace {

// An input stream that blocks like a pipe until data is fed or the peer finishes, so the
// transport stays open while the test writes.
class PipeBuf : public std::streambuf {
  public:
    void feed(std::string data) {
        {
            std::scoped_lock lock(mutex_);
            pending_ += data;
        }
        cv_.notify_all();
    }

    void finish() {
        {
            std::scoped_lock lock(mutex_);
            done_ = true;
        }
        cv_.notify_all();
    }

  protected:
    int_type underflow() override {
        std::unique_lock lock(mutex_);
        cv_.wait(lock, [this] { return !pending_.empty() || done_; });
        if (pending_.empty()) return traits_type::eof();
        current_ = std::move(pending_);
        pending_.clear();
        setg(current_.data(), current_.data(), current_.data() + current_.size());
        return traits_type::to_int_type(current_[0]);
    }

  private:
    std::mutex              mutex_;
    std::condition_variable cv_;
    std::string             pending_;
    std::string             current_;
    bool                    done_{false};
};

// Stands in for the protocol adapter: turns each line into an EngineEvent on the queue (like a
// request sink would), optionally answers a line with a write from the reader thread, and turns
// the close into an ErrorEvent (like GomocupEngine ending a running request).
class FakeAdapter final : public TransportListener {
  public:
    explicit FakeAdapter(EventQueue& queue) : queue_(queue) {}

    void onLine(std::string_view line) override {
        queue_.push(EngineEvent{0, 1, gomo::parse::parseGomocupLine(line)});
        if (writer != nullptr && line == "OK") {
            (void)writer->writeLine("BEGIN");
            answered.store(true);
            answered.notify_all();
        }
        if (writer != nullptr && line.starts_with("R")) {
            (void)writer->writeLine("W" + std::string{line});
        }
    }

    void onClosed(CloseReason reason) override {
        lastReason = reason;
        queue_.push(EngineEvent{0, 1, gomo::ErrorEvent{"connection closed"}});
        closes.fetch_add(1);  // last, so a waiter sees everything above
        closes.notify_all();
    }

    // Blocks until onClosed ran: after it the transport calls no listener again. The adapter
    // is declared before the transports in each test, so it outlives the reader thread.
    void waitClosed() const {
        for (int seen = closes.load(); seen == 0; seen = closes.load()) closes.wait(seen);
    }

    gomo::Transport*  writer{nullptr};  // set to answer lines from the reader thread
    std::atomic<bool> answered{false};
    std::atomic<int>  closes{0};
    CloseReason       lastReason{};  // read after the transport is gone

  private:
    EventQueue& queue_;
};

std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream       in(text);
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    return lines;
}

std::vector<RawLine> rawLines(const std::vector<QueueItem>& items, LineDirection direction) {
    std::vector<RawLine> lines;
    for (const QueueItem& item : items) {
        const auto* line = std::get_if<RawLine>(&item);
        if (line != nullptr && line->direction == direction) lines.push_back(*line);
    }
    return lines;
}

// One queue item as a short string, to compare whole sequences.
std::string describe(const QueueItem& item) {
    if (const auto* line = std::get_if<RawLine>(&item)) {
        return (line->direction == LineDirection::Sent ? ">> " : "<< ") + line->text;
    }
    if (const auto* event = std::get_if<EngineEvent>(&item)) {
        return "event " + std::to_string(event->event.index());
    }
    return "closed";
}

}  // namespace

TEST_CASE("cli04_order: raw lines are recorded in wire order, before the events they cause") {
    PipeBuf                pipe;
    std::istream           in(&pipe);
    std::ostringstream     out;
    EventQueue             queue;
    FakeAdapter            adapter(queue);
    std::vector<QueueItem> items;
    {
        StreamTransport inner(in, out);
        RawLogTransport raw(inner, queue, 0, gomo::parse::parseGomocupLine);
        adapter.writer = &raw;
        REQUIRE(raw.start(adapter).has_value());

        REQUIRE(raw.writeLine("START 15").has_value());  // UI thread
        pipe.feed("OK\n");
        adapter.answered.wait(false);  // the adapter wrote BEGIN from the reader thread
        pipe.feed("7,7\n");
        pipe.finish();
        adapter.waitClosed();  // the decorator must outlive the reader's last call
    }  // joins the reader after end of input
    items = queue.drain();

    std::vector<std::string> seen;
    for (const QueueItem& item : items) seen.push_back(describe(item));
    const auto eventName = [](const gomo::SearchEvent& event) {
        return "event " + std::to_string(event.index());
    };
    const std::string bestMove = eventName(gomo::BestMoveEvent{});
    const std::string unparsed = eventName(gomo::UnparsedEvent{});
    const std::string error    = eventName(gomo::ErrorEvent{});
    CHECK(seen == std::vector<std::string>{">> START 15", "<< OK", unparsed, ">> BEGIN", "<< 7,7",
                                           bestMove, "closed", error});
    CHECK(out.str() == "START 15\nBEGIN\n");
}

TEST_CASE("cli04_order: a refused write is still recorded and its error returned") {
    PipeBuf            pipe;
    std::istream       in(&pipe);
    std::ostringstream out;
    EventQueue         queue;
    FakeAdapter        adapter(queue);
    {
        StreamTransport inner(in, out);
        RawLogTransport raw(inner, queue, 0, gomo::parse::parseGomocupLine);
        CHECK(raw.writeLine("early").error() == TransportError::NotStarted);
        REQUIRE(raw.start(adapter).has_value());
        CHECK(raw.start(adapter).error() == TransportError::AlreadyStarted);
        CHECK(raw.writeLine("a\nb").error() == TransportError::InvalidLine);
        pipe.finish();
        adapter.waitClosed();  // the decorator must outlive the reader's last call
    }
    const auto sent = rawLines(queue.drain(), LineDirection::Sent);
    REQUIRE(sent.size() == 2);
    CHECK(sent[0].text == "early");
    CHECK(sent[1].text == "a\nb");
    CHECK(out.str().empty());
}

TEST_CASE("cli04_classify: each received line gets the kind of its parsed event") {
    // A stub parser returning each event type, so every kind is reached through the decorator.
    std::atomic<int>        parsed{0};
    gomo::parse::LineParser stub = [&parsed](std::string_view line) -> gomo::SearchEvent {
        parsed.fetch_add(1);
        if (line == "info") return gomo::InfoEvent{};
        if (line == "best") return gomo::BestMoveEvent{};
        if (line == "swap") return gomo::SwapEvent{};
        if (line == "message") return gomo::MessageEvent{"m"};
        if (line == "error") return gomo::ErrorEvent{"e"};
        if (line == "custom") return gomo::CustomEvent{"about", {}};
        return gomo::UnparsedEvent{std::string{line}};
    };

    PipeBuf            pipe;
    std::istream       in(&pipe);
    std::ostringstream out;
    EventQueue         queue;
    FakeAdapter        adapter(queue);
    {
        StreamTransport inner(in, out);
        RawLogTransport raw(inner, queue, 0, stub);
        REQUIRE(raw.start(adapter).has_value());
        REQUIRE(raw.writeLine("info").has_value());  // sent lines are not parsed
        pipe.feed("info\nbest\nswap\nmessage\nerror\ncustom\nwhat\n");
        pipe.finish();
        adapter.waitClosed();  // the decorator must outlive the reader's last call
    }
    const auto sent = rawLines(queue.drain(), LineDirection::Sent);
    REQUIRE(sent.size() == 1);
    CHECK(sent[0].kind == LineKind::Sent);
    CHECK(parsed.load() == 7);

    // Re-run the received side and compare kinds in order.
    PipeBuf      pipe2;
    std::istream in2(&pipe2);
    EventQueue   queue2;
    FakeAdapter  adapter2(queue2);
    {
        StreamTransport inner(in2, out);
        RawLogTransport raw(inner, queue2, 0, stub);
        REQUIRE(raw.start(adapter2).has_value());
        pipe2.feed("info\nbest\nswap\nmessage\nerror\ncustom\nwhat\n");
        pipe2.finish();
        adapter2.waitClosed();
    }
    std::vector<LineKind> kinds;
    for (const RawLine& line : rawLines(queue2.drain(), LineDirection::Received)) {
        kinds.push_back(line.kind);
    }
    CHECK(kinds == std::vector<LineKind>{LineKind::Info, LineKind::BestMove, LineKind::BestMove,
                                         LineKind::Message, LineKind::Error, LineKind::Custom,
                                         LineKind::Unparsed});
}

TEST_CASE("cli04_classify: the Gomocup parser colours real engine lines; no parser is Unparsed") {
    auto kindsFor = [](gomo::parse::LineParser parser) {
        PipeBuf            pipe;
        std::istream       in(&pipe);
        std::ostringstream out;
        EventQueue         queue;
        FakeAdapter        adapter(queue);
        {
            StreamTransport inner(in, out);
            RawLogTransport raw(inner, queue, 0, std::move(parser));
            REQUIRE(raw.start(adapter).has_value());
            pipe.feed("7,7\nSWAP\nMESSAGE hello\nERROR bad\nOK\n");
            pipe.finish();
            adapter.waitClosed();  // the decorator must outlive the reader's last call
        }
        std::vector<LineKind> kinds;
        for (const RawLine& line : rawLines(queue.drain(), LineDirection::Received)) {
            kinds.push_back(line.kind);
        }
        return kinds;
    };
    CHECK(kindsFor(gomo::parse::parseGomocupLine) ==
          std::vector<LineKind>{LineKind::BestMove, LineKind::BestMove, LineKind::Message,
                                LineKind::Error, LineKind::Unparsed});
    CHECK(kindsFor({}) == std::vector<LineKind>(5, LineKind::Unparsed));
}

TEST_CASE("cli04_close: close is forwarded once, recorded first, with the exit status") {
    PipeBuf            pipe;
    std::istream       in(&pipe);
    std::ostringstream out;
    EventQueue         queue;
    const auto         generation  = queue.nextGeneration();  // the fake adapter stays at 0
    int                statusCalls = 0;  // onClosed runs on this thread here (close() below)
    FakeAdapter        adapter(queue);
    {
        StreamTransport inner(in, out);
        RawLogTransport raw(inner, queue, generation, gomo::parse::parseGomocupLine, [&] {
            ++statusCalls;
            return std::optional<int>{42};
        });
        REQUIRE(raw.start(adapter).has_value());
        raw.close();
        raw.close();  // idempotent, no second notice
        CHECK(raw.writeLine("late").error() == TransportError::Closed);
        pipe.feed("ignored\n");
        pipe.finish();
    }
    CHECK(adapter.closes.load() == 1);
    CHECK(adapter.lastReason == CloseReason::Requested);
    CHECK(statusCalls == 1);

    auto                     items = queue.drain();
    std::vector<std::string> seen;
    for (const QueueItem& item : items) seen.push_back(describe(item));
    // The decorator's items carry generation 1; the fake adapter's carry 0 and are dropped.
    REQUIRE(seen == std::vector<std::string>{"closed", ">> late"});
    const auto& closed = std::get<Closed>(items[0]);
    CHECK(closed.generation == generation);
    CHECK(closed.reason == CloseReason::Requested);
    CHECK(closed.exitStatus == 42);
}

TEST_CASE("cli04_close: a second onClosed from a misbehaving inner transport is dropped") {
    // An inner transport that hands the test its listener, so the test can call it twice.
    class ManualTransport final : public gomo::Transport {
      public:
        std::expected<void, TransportError> start(TransportListener& listener) override {
            listener_ = &listener;
            return {};
        }
        std::expected<void, TransportError> writeLine(std::string_view) override { return {}; }
        void                                close() override {}
        TransportListener*                  listener_{nullptr};
    };

    ManualTransport inner;
    EventQueue      queue;
    FakeAdapter     adapter(queue);
    RawLogTransport raw(inner, queue, 0, {});  // no exit status supplier: status unknown
    REQUIRE(raw.start(adapter).has_value());
    REQUIRE(inner.listener_ != nullptr);
    inner.listener_->onClosed(CloseReason::Eof);
    inner.listener_->onClosed(CloseReason::IoError);
    CHECK(adapter.closes.load() == 1);
    CHECK(adapter.lastReason == CloseReason::Eof);

    int closedItems = 0;
    for (const QueueItem& item : queue.drain()) {
        if (const auto* closed = std::get_if<Closed>(&item)) {
            ++closedItems;
            CHECK_FALSE(closed->exitStatus.has_value());
        }
    }
    CHECK(closedItems == 1);
}

TEST_CASE("cli04_threads: UI, reader and watchdog writers keep the queue in wire order") {
    constexpr int kPerWriter = 300;
    constexpr int kReplies   = 300;

    PipeBuf                pipe;
    std::istream           in(&pipe);
    std::ostringstream     out;
    std::atomic<int>       wakes{0};
    EventQueue             queue([&] { wakes.fetch_add(1); });
    FakeAdapter            adapter(queue);
    std::vector<QueueItem> items;
    {
        StreamTransport inner(in, out);
        RawLogTransport raw(inner, queue, 0, gomo::parse::parseGomocupLine);
        adapter.writer = &raw;  // answers each "R<k>" with "WR<k>" from the reader thread
        REQUIRE(raw.start(adapter).has_value());

        std::atomic<bool> stopDraining{false};
        std::atomic<bool> uiWritten{false};
        std::thread       ui([&] {  // writes and drains like the UI thread
            for (int k = 0; k < kPerWriter; ++k) {
                CHECK(raw.writeLine("U" + std::to_string(k)).has_value());
                if (k % 16 == 0) {
                    auto part = queue.drain();
                    items.insert(items.end(), part.begin(), part.end());
                }
            }
            uiWritten.store(true);
            uiWritten.notify_all();
            while (!stopDraining.load()) {
                auto part = queue.drain();
                items.insert(items.end(), part.begin(), part.end());
                std::this_thread::yield();
            }
        });
        std::thread       watchdog([&] {
            for (int k = 0; k < kPerWriter; ++k) {
                CHECK(raw.writeLine("YXSTOP " + std::to_string(k)).has_value());
            }
        });
        std::thread       engine([&] {  // the peer: lines the reader thread delivers
            for (int k = 0; k < kReplies; ++k) pipe.feed("R" + std::to_string(k) + "\n");
        });
        engine.join();
        watchdog.join();
        uiWritten.wait(false);
        // End of input closes the transport, so only after every writer is done.
        pipe.finish();
        adapter.waitClosed();
        stopDraining.store(true);
        ui.join();
    }
    auto rest = queue.drain();
    items.insert(items.end(), rest.begin(), rest.end());

    // Every >> record matches the wire, line for line and in the same order.
    std::vector<std::string> sentTexts;
    for (const RawLine& line : rawLines(items, LineDirection::Sent)) sentTexts.push_back(line.text);
    const auto wire = splitLines(out.str());
    CHECK(sentTexts.size() == static_cast<std::size_t>(2 * kPerWriter + kReplies));
    CHECK(sentTexts == wire);

    // Each received line precedes its own event and the reply it caused.
    std::size_t received = 0;
    for (std::size_t i = 0; i < items.size(); ++i) {
        const auto* line = std::get_if<RawLine>(&items[i]);
        if (line == nullptr || line->direction != LineDirection::Received) continue;
        ++received;
        bool eventAfter = false;
        bool replyAfter = false;
        for (std::size_t j = i + 1; j < items.size() && !(eventAfter && replyAfter); ++j) {
            if (const auto* event = std::get_if<EngineEvent>(&items[j])) {
                const auto* unparsed = std::get_if<gomo::UnparsedEvent>(&event->event);
                if (unparsed != nullptr && unparsed->line == line->text) eventAfter = true;
            }
            const auto* reply = std::get_if<RawLine>(&items[j]);
            if (reply != nullptr && reply->text == "W" + line->text) replyAfter = true;
        }
        CHECK(eventAfter);
        CHECK(replyAfter);
    }
    CHECK(received == static_cast<std::size_t>(kReplies));
    CHECK(wakes.load() >= 1);
}
