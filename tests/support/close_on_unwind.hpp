// Test support (LIVE-02): closes a transport when its scope is left by an exception, such as a
// failed REQUIRE, so the reader thread stops before the engine stack and the sinks are destroyed.
#pragma once

#include <exception>

#include "gomo/transport/transport.hpp"

namespace gomo::test {

// Declare it after the engine stack and the sinks it feeds: it must be destroyed before them,
// and before any lock a sink callback takes (close() joins the reader thread). A normal exit
// leaves the transport open; the test closes it as before.
class CloseOnUnwind {
  public:
    explicit CloseOnUnwind(Transport& transport)
        : transport_(transport), exceptions_(std::uncaught_exceptions()) {}
    CloseOnUnwind(const CloseOnUnwind&)            = delete;
    CloseOnUnwind& operator=(const CloseOnUnwind&) = delete;
    ~CloseOnUnwind() {
        if (std::uncaught_exceptions() > exceptions_) transport_.close();
    }

  private:
    Transport& transport_;
    int        exceptions_;
};

}  // namespace gomo::test
