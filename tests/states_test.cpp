// Checks the state rules of the Winsock control (wfc/mswinsck/states.hpp).

#include <wfc/mswinsck/states.hpp>

#include <cstdio>
#include <string>

namespace {

int failures = 0;

void expect(const bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

}  // namespace

int main() {
    using namespace wfc::mswinsck;
    using S = SocketState;

    expect(error_number(Result::invalid_operation) == 40020 &&
               error_number(Result::invalid_state) == 40006 &&
               error_number(Result::ok) == 0,
           "the error numbers");
    expect(std::string(error_message(Result::invalid_operation)) ==
                   "Invalid operation at current state" &&
               std::string(error_message(Result::invalid_state))
                       .rfind("Wrong protocol or connection state", 0) == 0,
           "the messages");

    expect(check_listen(S::closed, false) == Result::ok &&
               check_listen(S::open, false) == Result::ok &&
               check_listen(S::listening, false) == Result::ok &&
               check_listen(S::connected, false) == Result::already_open &&
               error_number(Result::already_open) == 10037,
           "Listen from Closed, Open or Listening");
    expect(check_listen(S::closed, true) == Result::wrong_protocol &&
               check_listen(S::open, true) == Result::wrong_protocol &&
               error_number(Result::wrong_protocol) == 40026,
           "Listen is for TCP");

    expect(check_closed(S::closed) == Result::ok &&
               check_closed(S::open) == Result::invalid_operation &&
               check_closed(S::connecting) == Result::invalid_operation,
           "Bind, Connect, Accept and Protocol need Closed");

    expect(check_send(S::connected, false) == Result::ok &&
               check_send(S::closed, false) == Result::invalid_state &&
               check_send(S::closed, true) == Result::ok &&
               check_send(S::open, true) == Result::ok,
           "SendData needs a connection, a datagram does not");

    expect(check_receive(S::connected, false) == Result::ok &&
               check_receive(S::closing, false) == Result::invalid_state &&
               check_receive(S::closed, false) == Result::invalid_state &&
               check_receive(S::open, true) == Result::ok &&
               check_receive(S::closed, true) == Result::invalid_state,
           "GetData needs a connection or an open datagram socket");
    expect(type_travels(2) && type_travels(8) && type_travels(10) &&
               type_travels(11) && type_travels(17) &&
               type_travels(kByteArray) && !type_travels(0) &&
               !type_travels(1) && !type_travels(9) && !type_travels(12) &&
               !type_travels(14) && !type_travels(8194) &&
               error_number(Result::unsupported_type) == 40018,
           "the types that travel");
    expect(type_width(2) == 2 && type_width(3) == 4 && type_width(5) == 8 &&
               type_width(6) == 8 && type_width(11) == 2 &&
               type_width(17) == 1 && type_width(8) == 0 &&
               type_width(kByteArray) == 0,
           "the width of each type");

    expect(!keeps_host_awake(S::closed) && !keeps_host_awake(S::error) &&
               keeps_host_awake(S::open) && keeps_host_awake(S::connecting) &&
               keeps_host_awake(S::listening),
           "an open socket keeps the host awake");

    if (failures == 0) {
        std::puts("states: ok");
    }
    return failures == 0 ? 0 : 1;
}
