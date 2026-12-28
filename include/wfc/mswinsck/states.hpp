// The rules of the Winsock control that depend only on its state, apart from
// any socket, control or evaluator: which methods the state allows, and the
// Visual Basic error numbers of a refusal. Header only, with no dependency on
// the WFC evaluator or on Windows; the evaluator and the tests use it.
// Internal to the WFC libraries.

#ifndef WFC_MSWINSCK_STATES_HPP
#define WFC_MSWINSCK_STATES_HPP

namespace wfc::mswinsck {

// Winsock.State (sckClosed ... sckError).
enum class SocketState : int {
    closed = 0,
    open = 1,
    listening = 2,
    connection_pending = 3,
    resolving = 4,
    connecting = 6,
    connected = 7,
    closing = 8,
    error = 9,
};

// How a request ended.
enum class Result {
    ok,
    invalid_operation,  // 40020: not allowed in the current state
    invalid_state,      // 40006: wrong protocol or state for the transaction
    unsupported_type,   // 40018: a type that does not travel
    wrong_protocol,     // 40026: Listen on a datagram socket
    already_open,       // 10037: Listen after Connect or Accept
};

[[nodiscard]] constexpr long error_number(const Result result) {
    switch (result) {
        case Result::ok:
            return 0;
        case Result::invalid_operation:
            return 40020;
        case Result::invalid_state:
            return 40006;
        case Result::unsupported_type:
            return 40018;
        case Result::wrong_protocol:
            return 40026;
        case Result::already_open:
            return 10037;
    }
    return 0;
}

[[nodiscard]] constexpr const char* error_message(const Result result) {
    switch (result) {
        case Result::ok:
            return "";
        case Result::invalid_operation:
            return "Invalid operation at current state";
        case Result::invalid_state:
        case Result::wrong_protocol:
            return "Wrong protocol or connection state for the requested "
                   "transaction or request";
        case Result::unsupported_type:
            return "Unsupported variant types";
        case Result::already_open:
            return "The operation is completed. No blocking operation is in "
                   "progress.";
    }
    return "";
}

// Listen: from Closed, Open or (again) Listening, and only for TCP.
[[nodiscard]] constexpr Result check_listen(const SocketState state,
                                            const bool udp) {
    if (udp) {
        return Result::wrong_protocol;
    }
    return state == SocketState::closed || state == SocketState::open ||
                   state == SocketState::listening
               ? Result::ok
               : Result::already_open;
}

// Bind, Connect and Accept need a closed control; so does changing Protocol,
// LocalPort and, on a stream, RemoteHost and RemotePort.
[[nodiscard]] constexpr Result check_closed(const SocketState state) {
    return state == SocketState::closed ? Result::ok
                                        : Result::invalid_operation;
}

// SendData on a stream needs a connection (a datagram needs none).
[[nodiscard]] constexpr Result check_send(const SocketState state,
                                          const bool udp) {
    return udp || state == SocketState::connected ? Result::ok
                                                  : Result::invalid_state;
}

// GetData and PeekData: a stream only while it is connected (what came before
// the peer closed cannot be read any more), a datagram socket while open.
[[nodiscard]] constexpr Result check_receive(const SocketState state,
                                             const bool udp) {
    return state == (udp ? SocketState::open : SocketState::connected)
               ? Result::ok
               : Result::invalid_state;
}

// The types of SendData and GetData, as VarType numbers.
inline constexpr long kByteArray = 8209;

[[nodiscard]] constexpr bool type_travels(const long type) {
    return (type >= 2 && type <= 8) || type == 10 || type == 11 || type == 17 ||
           type == kByteArray;
}

// The bytes a value of `type` takes; 0 for a text or an array of bytes,
// which take what there is.
[[nodiscard]] constexpr long type_width(const long type) {
    switch (type) {
        case 2:
        case 11:
            return 2;
        case 3:
        case 4:
        case 10:
            return 4;
        case 5:
        case 6:
        case 7:
            return 8;
        case 17:
            return 1;
        default:
            return 0;
    }
}

// A socket that is not closed or in error keeps the host awake to poll it.
[[nodiscard]] constexpr bool keeps_host_awake(const SocketState state) {
    return state != SocketState::closed && state != SocketState::error;
}

}  // namespace wfc::mswinsck

#endif  // WFC_MSWINSCK_STATES_HPP
