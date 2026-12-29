// The Winsock control without its host: the sockets, the states, the order of
// the events and the errors, as measured with Visual Basic 6 (control-probe-7
// and control-probe-11 of WFC). The WFC evaluator and the COM object of the
// library (src/com_winsock.hpp) each give it a Host, which raises the events,
// and turn their own values into bytes and back. Internal to the WFC libraries.

#ifndef WFC_MSWINSCK_ENGINE_HPP
#define WFC_MSWINSCK_ENGINE_HPP

#include <wfc/mswinsck/states.hpp>
#include <wfc/mswinsck/winsock_io.hpp>

#include <cstddef>
#include <functional>
#include <memory>
#include <string>

namespace wfc::mswinsck {

// The error of an argument that is none (WSAEFAULT).
constexpr long kBadArgument = 10014;

// An error of a method or a property; number 0 is none.
struct Failure {
    long number{0};
    std::string text;
    [[nodiscard]] explicit operator bool() const { return number != 0; }
};

[[nodiscard]] Failure refusal(Result result);

// The events. Each answers false when the poll has to stop: a handler failed,
// or the control is gone.
class Host {
public:
    virtual ~Host() = default;
    // The state or a property changed; called before every event.
    virtual void changed() = 0;
    virtual bool on_error(int number, const std::string& text) = 0;
    virtual bool on_data_arrival(long total) = 0;
    virtual bool on_connect() = 0;
    virtual bool on_connection_request(long request) = 0;
    virtual bool on_close() = 0;
    virtual bool on_send_progress(long sent, long remaining) = 0;
    virtual bool on_send_complete() = 0;
};

// The properties a program reads.
struct Properties {
    long protocol{0};
    long local_port{0};
    long remote_port{0};
    long handle{-1};
    long bytes_received{0};
    SocketState state{SocketState::closed};
    std::string remote_host;
    std::string remote_host_ip;
};

class Engine {
public:
    explicit Engine(Host& host) : host_(host) {}
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    ~Engine();

    [[nodiscard]] const Properties& properties() const { return own_; }
    [[nodiscard]] bool udp() const { return own_.protocol == 1; }
    [[nodiscard]] bool awake() const { return keeps_host_awake(own_.state); }

    [[nodiscard]] Failure set_protocol(long value);
    [[nodiscard]] Failure set_local_port(long value);
    [[nodiscard]] Failure set_remote_port(long value);
    [[nodiscard]] Failure set_remote_host(const std::string& value);

    // Bind and Connect use the properties; a caller sets what the call names.
    [[nodiscard]] Failure bind(const std::string& address);
    [[nodiscard]] Failure listen();
    [[nodiscard]] Failure connect();
    [[nodiscard]] Failure accept(long request);
    void close();

    [[nodiscard]] Failure check_send() const;
    [[nodiscard]] Failure send(const std::string& bytes);

    // GetData and PeekData: check_receive, then receive. `nothing`: there is
    // no datagram and the variable stays as it is.
    [[nodiscard]] Failure check_receive(bool& nothing) const;
    // `width`: the bytes the type takes, 0 for all there are; `most`: maxLen,
    // null when the call does not name it. The bytes also come with the error
    // of a datagram that was cut.
    [[nodiscard]] Failure receive(std::size_t width, const double* most,
                                  bool peek, std::string& bytes);

    // Has `call` run in the message loop whenever poll() has something to do
    // (see net::Watcher). Without it the host polls when it likes.
    void watch(std::function<void()> call);

    // One look at the socket. False when the host said so.
    [[nodiscard]] bool poll();

private:
    [[nodiscard]] Failure closed_only() const;
    [[nodiscard]] Failure ensure_socket();
    [[nodiscard]] Failure bind_to(const std::string& address);
    void drop_socket();
    void take_local_port();
    void set_state(SocketState state);
    void set_received(const std::string& bytes);
    [[nodiscard]] bool fail(int code);
    [[nodiscard]] bool poll_sent();
    [[nodiscard]] bool poll_lookup();
    [[nodiscard]] bool poll_listener();
    [[nodiscard]] bool poll_connecting();
    [[nodiscard]] bool poll_stream();
    [[nodiscard]] bool poll_datagrams();
    void start_connection(const std::string& address);
    void send_more();
    void drop_outgoing();
    void wake();
    void watch_socket();

    Host& host_;
    Properties own_;
    net::Handle socket_{net::kInvalid};
    std::string received_;
    std::unique_ptr<net::Lookup> lookup_;
    std::unique_ptr<net::Watcher> watcher_;
    std::string outgoing_;  // taken by SendData
    std::size_t gone_{0};   // of these, given to the system
    std::size_t told_{0};   // of these, told by SendProgress
    bool sending_{false};   // SendComplete is still to come
    int connect_error_{0};  // a call failed at once, not told yet
    bool bound_{false};
    bool port_given_{false};  // the system chose LocalPort, until Close
};

}  // namespace wfc::mswinsck

#endif  // WFC_MSWINSCK_ENGINE_HPP
