#include <wfc/mswinsck/engine.hpp>

#include <algorithm>
#include <map>
#include <mutex>
#include <utility>

namespace wfc::mswinsck {

namespace {

constexpr long kInvalidValue = 380;
constexpr long kOutOfRange = 40014;
constexpr int kNotASocket = 10038;
constexpr int kMessageSize = 10040;
constexpr int kNoFamily = 10047;
constexpr int kNoAddress = 10049;
constexpr long kLastPort = 65535;

[[nodiscard]] Failure socket_failure(const int code) {
    return Failure{code, net::error_text(code)};
}

// The connections that listeners offer and nobody has accepted yet, by request
// (the number of the socket). Any control of the program may accept one.
struct Offers {
    std::mutex lock;
    std::map<long, net::Handle> open;
};

Offers& offers() {
    static Offers all;
    return all;
}

void offer(const long request, const net::Handle handle) {
    const std::scoped_lock guard(offers().lock);
    offers().open[request] = handle;
}

[[nodiscard]] net::Handle take_offer(const long request) {
    const std::scoped_lock guard(offers().lock);
    const auto found = offers().open.find(request);
    if (found == offers().open.end()) {
        return net::kInvalid;
    }
    const net::Handle taken = found->second;
    offers().open.erase(found);
    return taken;
}

}  // namespace

Failure refusal(const Result result) {
    return Failure{error_number(result), error_message(result)};
}

Engine::~Engine() {
    net::close(socket_);
}

void Engine::watch(std::function<void()> call) {
    if (watcher_ == nullptr) {
        watcher_ = net::make_watcher(std::move(call));
    }
}

void Engine::watch_socket() {
    if (watcher_ != nullptr) {
        watcher_->watch(socket_);
    }
}

void Engine::wake() {
    if (watcher_ != nullptr) {
        watcher_->wake();
    }
}

void Engine::set_state(const SocketState state) {
    own_.state = state;
    if (watcher_ != nullptr) {
        // The system sends no message about the search for a name.
        watcher_->timer(state == SocketState::resolving);
    }
    host_.changed();
}

void Engine::set_received(const std::string& bytes) {
    received_ = bytes;
    own_.bytes_received = static_cast<long>(received_.size());
}

Failure Engine::closed_only() const {
    return refusal(check_closed(own_.state));
}

Failure Engine::set_protocol(const long value) {
    if (Failure refused = closed_only()) {
        return refused;
    }
    if (value < 0 || value > 1) {
        return Failure{kInvalidValue, "Invalid property value"};
    }
    own_.protocol = value;
    host_.changed();
    return {};
}

Failure Engine::set_local_port(const long value) {
    if (Failure refused = closed_only()) {
        return refused;
    }
    if (value < 0 || value > kLastPort) {
        return Failure{kInvalidValue, "Invalid property value"};
    }
    own_.local_port = value;
    port_given_ = false;
    host_.changed();
    return {};
}

Failure Engine::set_remote_port(const long value) {
    if (!udp()) {
        if (Failure refused = closed_only()) {
            return refused;
        }
    }
    if (value < 0 || value > kLastPort) {
        return Failure{kOutOfRange,
                       "The argument passed to a function was not in the "
                       "correct format or in the specified range"};
    }
    own_.remote_port = value;
    host_.changed();
    return {};
}

Failure Engine::set_remote_host(const std::string& value) {
    if (!udp()) {
        if (Failure refused = closed_only()) {
            return refused;
        }
    }
    own_.remote_host = value;
    host_.changed();
    return {};
}

void Engine::drop_socket() {
    net::close(socket_);
    socket_ = net::kInvalid;
    own_.handle = -1;
    bound_ = false;
}

Failure Engine::ensure_socket() {
    if (socket_ != net::kInvalid) {
        return {};
    }
    int error = 0;
    socket_ = net::open(udp(), error);
    if (socket_ == net::kInvalid) {
        return socket_failure(error);
    }
    own_.handle = static_cast<long>(socket_);
    watch_socket();
    return {};
}

// LocalPort tells the port of the socket while it is open.
void Engine::take_local_port() {
    if (own_.local_port == 0) {
        port_given_ = true;
    }
    own_.local_port = net::local_port(socket_);
}

// A socket that cannot be bound is closed again; LocalPort stays.
Failure Engine::bind_to(const std::string& address) {
    if (Failure failed = ensure_socket()) {
        return failed;
    }
    int error = 0;
    if (!net::bind(socket_, address, static_cast<int>(own_.local_port),
                   error)) {
        drop_socket();
        return socket_failure(net::is_lookup_error(error) ? int{kBadArgument}
                                                          : error);
    }
    bound_ = true;
    take_local_port();
    return {};
}

Failure Engine::bind(const std::string& address) {
    if (Failure refused = closed_only()) {
        return refused;
    }
    if (Failure failed = bind_to(address)) {
        host_.changed();
        return failed;
    }
    set_state(SocketState::open);
    return {};
}

Failure Engine::listen() {
    if (Failure refused = refusal(check_listen(own_.state, udp()))) {
        return refused;
    }
    if (socket_ == net::kInvalid) {
        if (Failure failed = bind_to("")) {
            host_.changed();
            return failed;
        }
    }
    int error = 0;
    if (!net::listen(socket_, error)) {
        return socket_failure(error);
    }
    set_state(SocketState::listening);
    return {};
}

// Connects to a dotted address. What fails at once is told as an event.
void Engine::start_connection(const std::string& address) {
    std::string found;
    int error = 0;
    if (net::connect(socket_, address, static_cast<int>(own_.remote_port),
                     found, error) == net::Progress::Failed) {
        connect_error_ = error;
        wake();
    }
    set_state(SocketState::connecting);
}

Failure Engine::connect() {
    if (Failure refused = closed_only()) {
        return refused;
    }
    if (Failure failed = bind_to("")) {
        host_.changed();
        return failed;
    }
    if (own_.remote_port == 0) {
        set_state(SocketState::open);
        return socket_failure(kNoAddress);
    }
    if (udp()) {
        // Only the peer is remembered; its name is not looked up yet.
        set_state(SocketState::open);
        return {};
    }
    const std::string host =
        own_.remote_host.empty() ? net::host_name() : own_.remote_host;
    if (net::is_name(host)) {
        int error = 0;
        lookup_ = net::look_up(host, error);
        if (lookup_ == nullptr) {
            connect_error_ = error;
            wake();
        }
        set_state(SocketState::resolving);
        return {};
    }
    start_connection(host);
    return {};
}

Failure Engine::accept(const long request) {
    if (Failure refused = closed_only()) {
        return refused;
    }
    const net::Handle taken = take_offer(request);
    if (taken == net::kInvalid) {
        return socket_failure(kNotASocket);
    }
    drop_socket();
    socket_ = taken;
    own_.handle = static_cast<long>(taken);
    watch_socket();
    wake();  // data may be there already
    std::string address;
    int port = 0;
    if (net::peer(taken, address, port)) {
        own_.remote_host_ip = address;
        own_.remote_port = port;
    }
    take_local_port();
    set_state(SocketState::connected);
    return {};
}

void Engine::close() {
    drop_socket();
    lookup_.reset();
    connect_error_ = 0;
    drop_outgoing();
    set_received({});
    if (std::exchange(port_given_, false)) {
        own_.local_port = 0;
    }
    set_state(SocketState::closed);
}

Failure Engine::check_send() const {
    return refusal(mswinsck::check_send(own_.state, udp()));
}

Failure Engine::send(const std::string& bytes) {
    if (Failure refused = check_send()) {
        return refused;
    }
    int error = 0;
    if (!udp()) {
        if (!bytes.empty()) {
            // SendProgress and SendComplete follow when events run, and so
            // does what the system does not take now.
            outgoing_ += bytes;
            sending_ = true;
            send_more();
            wake();
        }
        return {};
    }
    if (!bound_) {
        if (Failure failed = bind_to("")) {
            host_.changed();
            return failed;
        }
    }
    if (own_.state == SocketState::closed) {
        set_state(SocketState::open);
    }
    if (bytes.empty()) {
        return {};  // nothing goes out, so nobody asks for the host
    }
    if (own_.remote_host.empty() && !net::virtual_lan()) {
        return socket_failure(kNoFamily);
    }
    if (!net::send_to(socket_, bytes, own_.remote_host,
                      static_cast<int>(own_.remote_port), error)) {
        return socket_failure(net::is_lookup_error(error) ? int{kBadArgument}
                                                          : error);
    }
    return {};
}

void Engine::send_more() {
    if (gone_ == outgoing_.size() || connect_error_ != 0) {
        return;
    }
    int error = 0;
    const long count = net::send(socket_, outgoing_, gone_, error);
    if (count < 0) {
        // The poll tells it as the Error event.
        connect_error_ = error;
        return;
    }
    gone_ += static_cast<std::size_t>(count);
}

void Engine::drop_outgoing() {
    outgoing_.clear();
    gone_ = 0;
    told_ = 0;
    sending_ = false;
}

Failure Engine::check_receive(bool& nothing) const {
    nothing = udp() && received_.empty();
    return refusal(mswinsck::check_receive(own_.state, udp()));
}

Failure Engine::receive(const std::size_t width, const double* most,
                        const bool peek, std::string& bytes) {
    std::size_t limit = received_.size();
    if (most != nullptr) {
        if (*most < 0.0) {
            return socket_failure(kBadArgument);
        }
        if (*most < static_cast<double>(limit)) {
            limit = static_cast<std::size_t>(*most);
        }
    }
    if (width > 0U) {
        limit = limit < width ? 0U : width;  // all of the value or nothing
    }
    bytes = received_.substr(0, limit);
    const bool cut = udp() && limit < received_.size();
    if (!peek) {
        set_received(udp() ? std::string{} : received_.substr(limit));
        host_.changed();
    }
    // The rest of a datagram is lost.
    return cut ? socket_failure(kMessageSize) : Failure{};
}

// The socket stays open until Close, as its handle tells.
bool Engine::fail(const int code) {
    lookup_.reset();
    connect_error_ = 0;
    drop_outgoing();
    set_state(SocketState::error);
    return host_.on_error(code, net::error_text(code));
}

bool Engine::poll_sent() {
    if (!sending_) {
        return true;
    }
    send_more();
    // One SendProgress for everything the system took since the last look.
    const std::size_t sent = std::exchange(told_, gone_);
    const std::size_t count = gone_ - sent;
    const std::size_t left = outgoing_.size() - gone_;
    if (left == 0) {
        drop_outgoing();
    } else if (gone_ > left) {
        outgoing_.erase(0, gone_);
        gone_ = 0;
        told_ = 0;
    }
    if (count > 0 && !host_.on_send_progress(static_cast<long>(count),
                                             static_cast<long>(left))) {
        return false;
    }
    // The handler may have sent more, or closed the control.
    return left > 0 || sending_ || own_.state != SocketState::connected ||
           host_.on_send_complete();
}

bool Engine::poll_lookup() {
    if (lookup_ == nullptr) {
        return true;
    }
    std::string address;
    int error = 0;
    const auto progress = lookup_->status(address, error);
    if (progress == net::Progress::Pending) {
        return true;
    }
    lookup_.reset();
    if (progress == net::Progress::Failed) {
        return fail(error);
    }
    start_connection(address);
    return true;
}

bool Engine::poll_listener() {
    while (own_.state == SocketState::listening) {
        int error = 0;
        const net::Handle accepted = net::accept(socket_, error);
        if (accepted == net::kInvalid) {
            return error == 0 || fail(error);
        }
        std::string address;
        int port = 0;
        if (net::peer(accepted, address, port)) {
            own_.remote_host_ip = address;
            own_.remote_port = port;
        }
        const long request = static_cast<long>(accepted);
        offer(request, accepted);
        host_.changed();
        const bool going_on = host_.on_connection_request(request);
        // A request nobody accepted is refused.
        net::close(take_offer(request));
        if (!going_on) {
            return false;
        }
    }
    return true;
}

bool Engine::poll_connecting() {
    int error = 0;
    const auto progress = net::connect_status(socket_, error);
    if (progress == net::Progress::Pending) {
        return true;
    }
    if (progress == net::Progress::Failed) {
        return fail(error);
    }
    std::string address;
    int port = 0;
    if (net::peer(socket_, address, port)) {
        own_.remote_host_ip = address;
    }
    take_local_port();
    set_state(SocketState::connected);
    return host_.on_connect();
}

bool Engine::poll_stream() {
    int error = 0;
    const long count = net::receive(socket_, received_, error);
    if (count > 0) {
        own_.bytes_received = static_cast<long>(received_.size());
        host_.changed();
        wake();  // the end may follow, and may be told only once
        return host_.on_data_arrival(own_.bytes_received);
    }
    if (count == 0) {
        drop_outgoing();  // nobody takes the rest
        set_state(SocketState::closing);
        return host_.on_close();
    }
    return error == 0 || fail(error);
}

bool Engine::poll_datagrams() {
    while (own_.state == SocketState::open && bound_) {
        std::string datagram;
        std::string address;
        int port = 0;
        int error = 0;
        if (net::receive_from(socket_, datagram, address, port, error) < 0) {
            return error == 0 || fail(error);
        }
        set_received(datagram);
        own_.remote_host_ip = address;
        own_.remote_port = port;
        host_.changed();
        const bool going_on = host_.on_data_arrival(own_.bytes_received);
        if (!going_on) {
            return false;
        }
        // What the handler leaves of a datagram is lost.
        set_received({});
        host_.changed();
    }
    return true;
}

bool Engine::poll() {
    if (!poll_sent()) {
        return false;
    }
    if (connect_error_ != 0) {
        return fail(connect_error_);
    }
    switch (own_.state) {
        case SocketState::resolving:
            return poll_lookup();
        case SocketState::listening:
            return poll_listener();
        case SocketState::connecting:
            return poll_connecting();
        case SocketState::connected:
            return poll_stream();
        case SocketState::open:
            return !udp() || poll_datagrams();
        default:
            return true;
    }
}

}  // namespace wfc::mswinsck
