#include <sstream>

#include "gomo/core/position.hpp"
#include "gomo/engine/deadline_engine.hpp"
#include "gomo/gomocup/gomocup_engine.hpp"
#include "gomo/gtp/gtp_engine.hpp"
#include "gomo/katagomo/katagomo_engine.hpp"
#include "gomo/profile/profile.hpp"
#include "gomo/transport/stream_transport.hpp"

#ifdef GOMO_TEST_PROCESS
#include "gomo/process/process_transport.hpp"
#endif

int main() {
    const auto                   position = gomo::Position::create(15, 15);
    std::stringstream            input, output;
    gomo::StreamTransport        transport{input, output};
    gomo::GomocupEngine          gomocup{transport};
    gomo::GtpEngine              gtp{transport};
    gomo::KataGomoEngine         katagomo{transport};
    gomo::DeadlineEngine         deadline{gomocup};
    const gomo::profile::Profile profile{};
#ifdef GOMO_TEST_PROCESS
    gomo::ProcessTransport process{gomo::ProcessOptions{}};
#endif
    return position && profile.commandNames().empty() ? 0 : 1;
}
