#ifndef __TRW_UPNP_H__
#define __TRW_UPNP_H__

#include <cstdint>
#include <string>

// UPnP port mapping (src/main/upnp.cpp): the netplay host asks the router
// to forward its UDP port, so the other player can reach it without the
// player setting up port forwarding. Not every router answers, or allows it.
namespace trw::upnp {
    // Starts asking on a thread of its own; `port` both outside and on this
    // PC, to `local_ip`.
    void open(uint16_t port, const std::string& local_ip);
    // Takes the mapping away again (if there is one), also off the UI's thread.
    void close();
    // The same, waiting for the router's answer (a few seconds at most): as
    // PaxDino closes, so the forward doesn't stay behind on the router and
    // keep another PC or phone from hosting on the same port.
    void close_now();
    // How it went, for the host's screen: "" while asking or if not tried.
    std::string status();
}

#endif
