#include "gomo/c/gomo.h"
#include "gomo/core/position.hpp"
#include "gomo/engine/deadline_engine.hpp"
#include "gomo/engine/manual_scheduler.hpp"
#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/gtp/gtp_engine.hpp"
#include "gomo/json/json.hpp"
#include "gomo/katagomo/katagomo_engine.hpp"
#include "gomo/profile/profile.hpp"
#include "gomo/transport/pump_transport.hpp"

#ifdef GOMO_TEST_THREADS
#include <sstream>

#include "gomo/transport/stream_transport.hpp"
#endif

#ifdef GOMO_TEST_PROCESS
#include "gomo/process/process_transport.hpp"
#endif

namespace {

struct FirstMove final : gomo::EventSink {
    std::optional<gomo::Coord> coord;

    void onEvent(const gomo::SearchEvent& event) override {
        if (const auto* move = std::get_if<gomo::BestMoveEvent>(&event)) coord = move->coord;
    }
};

}  // namespace

int main() {
    const auto          position = gomo::Position::create(15, 15);
    FirstMove           first;
    gomo::PumpTransport pump{
        [&pump](std::string_view line) -> std::expected<void, gomo::TransportError> {
            if (line.starts_with("START")) pump.feed("OK");
            if (line == "BEGIN") pump.feed("7,7");
            return {};
        }};
    gomo::GomocupEngine          gomocup{pump};
    gomo::GtpEngine              gtp{pump};
    gomo::KataGomoEngine         katagomo{pump};
    gomo::ManualScheduler        scheduler;
    gomo::DeadlineEngine         deadline{gomocup, {}, scheduler};
    const gomo::profile::Profile profile{};
#ifdef GOMO_TEST_THREADS
    std::stringstream     input, output;
    gomo::StreamTransport transport{input, output};
    gomo::GomocupEngine   native{transport};
    gomo::DeadlineEngine  nativeDeadline{native};
#endif
#ifdef GOMO_TEST_PROCESS
    gomo::ProcessTransport process{gomo::ProcessOptions{}};
#endif
    gomo::Limits limits;
    limits.turnTime = std::chrono::milliseconds{100};
    if (!position || !gomocup.open() || !deadline.startSearch(*position, limits, first)) return 1;
    if (first.coord || scheduler.pending() != 1) return 1;
    pump.pump();
    pump.close();
    const auto   roundTrip = gomo::json::readLimits(gomo::json::toJson(limits));
    gomo_engine* cHandle   = gomo_create(nullptr);
    const bool   cOk       = cHandle != nullptr && gomo_schema_version() == 1 &&
                     gomo::json::readCapabilities(gomo_capabilities(cHandle)).has_value();
    gomo_destroy(cHandle);
    return first.coord == gomo::Coord{7, 7} && scheduler.pending() == 0 &&
                   profile.commandNames().empty() && roundTrip && *roundTrip == limits && cOk
               ? 0
               : 1;
}
