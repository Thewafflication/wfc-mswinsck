// The behaviour of the Winsock control over the loopback address: states,
// ports, errors and the order of the events, as Visual Basic 6 showed them
// (control-probe-7 and control-probe-11 of WFC). No WFC evaluator is needed.

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <wfc/mswinsck/engine.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <thread>

namespace {

using wfc::mswinsck::Engine;
using wfc::mswinsck::Failure;
using S = wfc::mswinsck::SocketState;

int failures = 0;

void expect(const bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

// Writes down the events of a control.
class Recorder final : public wfc::mswinsck::Host {
public:
    Engine engine{*this};
    std::string events;
    std::string read;
    int error{0};
    long told{0};     // by SendProgress
    long left{0};     // as the last SendProgress says
    long largest{0};  // DataArrival
    std::function<void(long)> requested;

    [[nodiscard]] S state() const { return engine.properties().state; }

    void changed() override {}
    bool on_error(const int number, const std::string&) override {
        error = number;
        return note("error");
    }
    bool on_data_arrival(const long total) override {
        std::string bytes;
        const Failure failure = engine.receive(0, nullptr, false, bytes);
        largest = std::max(largest, total);
        expect(!failure && static_cast<long>(bytes.size()) == total,
               "the event tells the bytes that wait");
        read += bytes;
        return note("data");
    }
    bool on_connect() override { return note("connect"); }
    bool on_connection_request(const long request) override {
        if (requested) {
            requested(request);
        }
        return note("request");
    }
    bool on_close() override { return note("close"); }
    bool on_send_progress(const long sent, const long remaining) override {
        told += sent;
        left = remaining;
        return note("progress");
    }
    bool on_send_complete() override { return note("complete"); }

private:
    bool note(const char* event) {
        events += event;
        events += ' ';
        return true;
    }
};

// Polls the controls until `done` or about five seconds pass.
template <typename Done, typename... Controls>
bool pump(Done done, Controls&... controls) {
    for (int attempt = 0; attempt < 500; ++attempt) {
        static_cast<void>((controls.engine.poll() && ...));
        if (done()) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

void connection() {
    Recorder listener;
    Recorder server;
    Recorder client;
    expect(listener.engine.properties().handle == -1,
           "a closed control has no handle");
    expect(!listener.engine.bind("127.0.0.1") && !listener.engine.listen() &&
               listener.state() == S::listening,
           "a bound control listens");
    const long port = listener.engine.properties().local_port;
    expect(port > 0 && listener.engine.properties().handle != -1,
           "the listener tells its port and its handle");
    listener.requested = [&](const long request) {
        expect(listener.engine.properties().remote_host_ip == "127.0.0.1" &&
                   listener.engine.properties().remote_port > 0,
               "the listener tells who calls");
        expect(!server.engine.accept(request), "another control accepts");
        expect(server.engine.properties().handle == request,
               "the request is the handle of the connection");
        expect(server.engine.accept(request).number == 40020,
               "Accept while connected");
    };
    expect(!client.engine.set_remote_host("127.0.0.1") &&
               !client.engine.set_remote_port(port) &&
               !client.engine.connect() && client.state() == S::connecting,
           "a dotted address is connected at once");
    expect(client.engine.set_local_port(1).number == 40020 &&
               client.engine.listen().number == 10037,
           "ports stay while the control connects");
    expect(pump([&] { return client.state() == S::connected; }, listener,
                client) &&
               client.engine.properties().remote_host_ip == "127.0.0.1",
           "the client connects");
    expect(!client.engine.send("abc") && !client.engine.send("de") &&
               client.events == "connect ",
           "SendData raises nothing by itself");
    expect(pump([&] { return server.read == "abcde"; }, client, server) &&
               client.events == "connect progress complete ",
           "the data arrive and one pair of events tells it");
    client.engine.close();
    expect(client.state() == S::closed &&
               client.engine.properties().local_port == 0 &&
               client.engine.properties().handle == -1,
           "Close gives back the port the system chose");
    expect(pump([&] { return server.state() == S::closing; }, server) &&
               server.engine.connect().number == 40020 &&
               server.engine.send("x").number == 40006,
           "the server learns of the end");
}

void refusals() {
    Recorder control;
    Engine& engine = control.engine;
    expect(engine.set_protocol(2).number == 380 &&
               engine.set_local_port(65536).number == 380 &&
               engine.set_remote_port(-1).number == 40014,
           "values out of range");
    expect(engine.accept(0).number == 10038, "a request that is none");
    expect(engine.bind("no-such-host.invalid").number == 10014 &&
               engine.properties().handle == -1 && control.state() == S::closed,
           "Bind to a name without an address");
    expect(!engine.set_remote_host("127.0.0.1") &&
               engine.connect().number == 10049 && control.state() == S::open,
           "Connect to port 0");
    engine.close();

    Recorder other;
    expect(!engine.bind("127.0.0.1") &&
               !other.engine.set_local_port(engine.properties().local_port) &&
               other.engine.bind("127.0.0.1").number == 10048 &&
               other.engine.properties().handle == -1,
           "a port in use");
    expect(engine.bind("").number == 40020, "Bind twice");
    engine.close();

    // Nobody listens there: the error comes as an event, and the handle stays.
    expect(!engine.set_local_port(0) && !engine.bind("127.0.0.1"),
           "the system finds a free port");
    const long unused = engine.properties().local_port;
    engine.close();
    expect(!engine.set_remote_port(unused) && !engine.connect() &&
               pump([&] { return control.error != 0; }, control) &&
               control.error == 10061 && control.state() == S::error &&
               engine.properties().handle != -1,
           "a refused connection");
    engine.close();
    expect(engine.properties().handle == -1, "Close after an error");
}

void datagrams() {
    Recorder receiver;
    Recorder sender;
    expect(!receiver.engine.set_protocol(1) && !sender.engine.set_protocol(1) &&
               receiver.engine.listen().number == 40026,
           "a datagram socket does not listen");
    expect(!receiver.engine.bind("127.0.0.1"), "a datagram socket is bound");
    expect(!sender.engine.set_remote_host("127.0.0.1") &&
               !sender.engine.set_remote_port(
                   receiver.engine.properties().local_port) &&
               !sender.engine.connect() && sender.state() == S::open,
           "Connect only remembers the peer");
    expect(!sender.engine.send("") && !sender.engine.send("one") &&
               sender.engine.properties().local_port > 0,
           "a datagram is sent from a port of its own");
    expect(pump([&] { return !receiver.read.empty(); }, receiver, sender) &&
               receiver.read == "one" && receiver.events == "data " &&
               sender.events.empty(),
           "it arrives; an empty one and the sender raise nothing");
    expect(sender.engine.send(std::string(65508, 'x')).number == 10040,
           "a datagram that is too long");

    // Without the virtual LAN there is no host to send to. The socket has its
    // address already, so it stays on the loopback address.
    SetEnvironmentVariableA("WFC_LAN_ADDRESS", nullptr);
    expect(!sender.engine.set_remote_host("") && !sender.engine.send("") &&
               sender.engine.send("x").number == 10047,
           "a datagram to no host; an empty one goes nowhere");
    SetEnvironmentVariableA("WFC_LAN_ADDRESS", "127.0.0.1");
}

// More bytes than the system takes at once. Nobody polls here: the messages
// of the system alone move them.
void much_data() {
    Recorder listener;
    Recorder server;
    Recorder client;
    for (Recorder* const control : {&listener, &server, &client}) {
        control->engine.watch(
            [control] { static_cast<void>(control->engine.poll()); });
    }
    listener.requested = [&](const long request) {
        expect(!server.engine.accept(request), "the request is accepted");
    };
    const auto messages = [](const std::function<bool()>& done) {
        const ULONGLONG end = GetTickCount64() + 5000;
        while (!done() && GetTickCount64() < end) {
            MSG message;
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE) != 0) {
                DispatchMessageW(&message);
            }
            MsgWaitForMultipleObjects(0, nullptr, FALSE, 50, QS_ALLINPUT);
        }
        return done();
    };
    expect(!listener.engine.bind("127.0.0.1") && !listener.engine.listen() &&
               !client.engine.set_remote_host("127.0.0.1") &&
               !client.engine.set_remote_port(
                   listener.engine.properties().local_port) &&
               !client.engine.connect() && messages([&] {
                   return client.state() == S::connected &&
                          server.state() == S::connected;
               }),
           "a connection by messages alone");
    std::string bytes(3000000, ' ');
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        bytes[i] = static_cast<char>(i % 251);
    }
    client.events.clear();
    expect(!client.engine.send(bytes) && client.events.empty(),
           "SendData returns before its events");
    expect(messages([&] {
               return server.read.size() >= bytes.size() &&
                      client.events.ends_with("complete ");
           }) &&
               server.read == bytes,
           "all bytes arrive in their order");
    expect(client.told == 3000000 && client.left == 0 &&
               client.events.find("complete") == client.events.size() - 9,
           "SendProgress adds up, then SendComplete comes once");
    expect(server.largest > 0 && server.largest <= 65536,
           "one DataArrival tells 65536 at most");
    client.engine.close();
    expect(messages([&] { return server.state() == S::closing; }),
           "the end is told");

    // The end comes while the reader is still behind: nobody looks at the
    // server until all is on its way.
    for (const std::size_t size : {std::size_t{65536}, std::size_t{200000}}) {
        server.engine.close();
        server.read.clear();
        server.events.clear();
        client.events.clear();
        expect(!client.engine.connect() && messages([&] {
            return client.state() == S::connected &&
                   server.state() == S::connected;
        }),
               "another connection");
        expect(!client.engine.send(bytes.substr(0, size)), "SendData again");
        for (int i = 0; i < 500 && !client.events.ends_with("complete "); ++i) {
            static_cast<void>(client.engine.poll());
            Sleep(1);
        }
        client.engine.close();
        Sleep(50);
        expect(messages([&] { return server.state() == S::closing; }) &&
                   server.read == bytes.substr(0, size) &&
                   server.events.ends_with("data close "),
               "the end after data that waited");
    }
}

}  // namespace

int main() {
    // Only the loopback address: a socket on every address makes Windows ask
    // about its firewall for each new path of this program.
    if (SetEnvironmentVariableA("WFC_LAN_ADDRESS", "127.0.0.1") == 0) {
        std::fputs("cannot keep the sockets on the loopback address\n", stderr);
        return EXIT_FAILURE;
    }
    connection();
    refusals();
    datagrams();
    much_data();
    if (failures == 0) {
        std::puts("engine: ok");
    }
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
