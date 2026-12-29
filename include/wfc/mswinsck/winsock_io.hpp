#pragma once

// Non-blocking sockets for the Winsock control (REQ-0001). Kept apart from
// forms.cpp because winsock2.h must not meet windows.h's winsock.h. Internal
// to the WFC runtime.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace wfc::net {

using Handle = std::intptr_t;
constexpr Handle kInvalid = -1;

// Opens a TCP or UDP socket in non-blocking mode; kInvalid on failure.
[[nodiscard]] Handle open(bool udp, int& error);
void close(Handle handle);

// Binds to `address` (empty: any) and `port` (0: any).
[[nodiscard]] bool bind(Handle handle, const std::string& address, int port,
                        int& error);
[[nodiscard]] int local_port(Handle handle);
[[nodiscard]] bool listen(Handle handle, int& error);

// The next pending connection, or kInvalid (error is 0 when none is waiting).
[[nodiscard]] Handle accept(Handle handle, int& error);

enum class Progress { Pending, Done, Failed };

// The search for the address of a name, done by the system while the program
// goes on. Its end gives up the search.
class Lookup {
public:
    virtual ~Lookup() = default;
    // `address` receives the IPv4 address when the search is done.
    [[nodiscard]] virtual Progress status(std::string& address, int& error) = 0;
};
// Whether `host` needs a search: it is not empty and not a dotted address.
[[nodiscard]] bool is_name(const std::string& host);
// Whether `error` says that a name has no address.
[[nodiscard]] bool is_lookup_error(int error);
// Null when the search cannot start.
[[nodiscard]] std::unique_ptr<Lookup> look_up(const std::string& host,
                                              int& error);

// Starts a connection to `host`:`port`. `address` receives the resolved
// IPv4 address.
[[nodiscard]] Progress connect(Handle handle, const std::string& host, int port,
                               std::string& address, int& error);
// Whether a pending connection has finished.
[[nodiscard]] Progress connect_status(Handle handle, int& error);

// The most bytes one look takes from a socket or gives to it, as the original.
constexpr std::size_t kPiece = 65536;

// Appends what is available to `data`, one piece at most. Returns the bytes
// added; 0 when the
// peer closed the connection; -1 when nothing is available (error 0) or the
// call failed (error set).
[[nodiscard]] long receive(Handle handle, std::string& data, int& error);
// Gives the bytes of `data` from `from` on to the system without waiting.
// Returns how many it took; -1 when the call failed (error set).
[[nodiscard]] long send(Handle handle, const std::string& data,
                        std::size_t from, int& error);
[[nodiscard]] long receive_from(Handle handle, std::string& data,
                                std::string& address, int& port, int& error);
[[nodiscard]] bool send_to(Handle handle, const std::string& data,
                           const std::string& host, int port, int& error);

// Tells when there is something to look at: `call` runs in the message loop of
// the thread that made the watcher, soon after the system has news of a
// watched socket, after wake() and, while the timer runs, every few
// milliseconds. `call` may end the watcher.
class Watcher {
public:
    virtual ~Watcher() = default;
    virtual void watch(Handle handle) = 0;
    virtual void wake() = 0;
    virtual void timer(bool on) = 0;
};
// Null when the system has no messages for sockets.
[[nodiscard]] std::unique_ptr<Watcher> make_watcher(std::function<void()> call);

// The peer of a connected socket.
[[nodiscard]] bool peer(Handle handle, std::string& address, int& port);

[[nodiscard]] std::string local_address();
// Whether this program is a host of a virtual LAN (WFC_LAN_ADDRESS is set).
[[nodiscard]] bool virtual_lan();
[[nodiscard]] std::string host_name();
[[nodiscard]] std::string error_text(int error);

}  // namespace wfc::net
