// Loopback checks of the socket layer behind the Winsock control: a TCP
// connection (listen, connect, accept, send, receive, peer, close) and a UDP
// datagram, all on 127.0.0.1 with ports the system picks.

#include <wfc/mswinsck/winsock_io.hpp>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

namespace {

namespace net = wfc::net;

int failures = 0;

void expect(const bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

// Runs `step` until it returns true or about five seconds pass.
template <typename Step>
bool wait_for(Step step) {
    for (int attempt = 0; attempt < 500; ++attempt) {
        if (step()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

void tcp_round_trip() {
    int error = 0;
    const net::Handle server = net::open(false, error);
    expect(server != net::kInvalid, "open a TCP socket");
    expect(net::bind(server, "127.0.0.1", 0, error), "bind the server");
    expect(net::listen(server, error), "listen");
    const int port = net::local_port(server);
    expect(port > 0, "the server has a port");

    const net::Handle client = net::open(false, error);
    std::string address;
    net::Progress progress =
        net::connect(client, "127.0.0.1", port, address, error);
    expect(progress != net::Progress::Failed, "start the connection");
    expect(address == "127.0.0.1", "the resolved address");
    expect(wait_for([&] {
               progress = net::connect_status(client, error);
               return progress != net::Progress::Pending;
           }) &&
               progress == net::Progress::Done,
           "the connection completes");

    net::Handle accepted = net::kInvalid;
    expect(wait_for([&] {
               accepted = net::accept(server, error);
               return accepted != net::kInvalid;
           }),
           "the server accepts the connection");

    std::string peer_address;
    int peer_port = 0;
    expect(net::peer(accepted, peer_address, peer_port) &&
               peer_address == "127.0.0.1",
           "the peer of the accepted socket");

    const std::string payload{"hello\x00\x80\xff", 8};
    expect(net::send(client, payload, 0, error) >= 0,
           "send a binary TCP payload");
    std::string received;
    expect(wait_for([&] {
               return net::receive(accepted, received, error) > 0 &&
                      received.size() >= payload.size();
           }) &&
               received == payload,
           "the server receives what was sent");

    net::close(client);
    long closed = -1;
    expect(wait_for([&] {
               std::string rest;
               closed = net::receive(accepted, rest, error);
               return closed == 0;
           }),
           "the server sees the connection close");

    net::close(accepted);
    net::close(server);
}

void udp_round_trip() {
    int error = 0;
    const net::Handle left = net::open(true, error);
    const net::Handle right = net::open(true, error);
    expect(left != net::kInvalid && right != net::kInvalid, "open UDP sockets");
    expect(net::bind(left, "127.0.0.1", 0, error), "bind the first socket");
    expect(net::bind(right, "127.0.0.1", 0, error), "bind the second socket");
    expect(net::send_to(left, "datagram", "127.0.0.1", net::local_port(right),
                        error),
           "send a datagram");
    std::string data;
    std::string from;
    int from_port = 0;
    expect(wait_for([&] {
               return net::receive_from(right, data, from, from_port, error) >
                      0;
           }) &&
               data == "datagram",
           "the datagram arrives");
    expect(from == "127.0.0.1" && from_port == net::local_port(left),
           "the datagram names its sender");
    net::close(left);
    net::close(right);
}

void names() {
    expect(!net::host_name().empty(), "a host name");
    expect(!net::error_text(10061).empty(), "the text of a socket error");
}

void invalid_endpoints() {
    int error = 0;
    const auto client = net::open(false, error);
    expect(client != net::kInvalid, "open the endpoint test socket");
    if (client == net::kInvalid) {
        return;
    }
    expect(!net::bind(client, "127.0.0.1", 65536, error) && error == 10022 &&
               net::local_port(client) == 0,
           "a port above 65535 does not wrap to an ephemeral port");
    std::string address;
    expect(net::connect(client, "127.0.0.1", -1, address, error) ==
                   net::Progress::Failed &&
               error == 10022 && address.empty(),
           "connection to a negative port fails before resolution");
    expect(!net::send_to(client, "data", "127.0.0.1", 65536, error) &&
               error == 10022,
           "a datagram rejects an out-of-range port");
    net::close(client);
    expect(net::connect_status(net::kInvalid, error) == net::Progress::Failed &&
               error == 10038,
           "polling an invalid socket fails instead of remaining pending");
}

void lookups() {
    expect(net::is_name("localhost") && net::is_name("a.example") &&
               !net::is_name("127.0.0.1") && !net::is_name(""),
           "a dotted address needs no search");
    int error = 0;
    std::string address;
    auto lookup = net::look_up("localhost", error);
    auto progress = net::Progress::Failed;
    expect(lookup != nullptr && wait_for([&] {
               progress = lookup->status(address, error);
               return progress != net::Progress::Pending;
           }) &&
               progress == net::Progress::Done && address == "127.0.0.1",
           "the address of localhost is found");
    // The end of a search that still runs gives it up.
    lookup = net::look_up("no-such-host.invalid", error);
    expect(lookup != nullptr, "a search for an unknown name starts");
    lookup.reset();
}

}  // namespace

int main() {
    tcp_round_trip();
    udp_round_trip();
    names();
    lookups();
    // As on Windows 7 and Vista, which cannot search by themselves.
    _putenv_s("WFC_NET_THREAD_LOOKUP", "1");
    lookups();
    _putenv_s("WFC_NET_THREAD_LOOKUP", "");
    invalid_endpoints();
    if (failures == 0) {
        std::puts("winsock io: tcp, udp and names are right");
    }
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
