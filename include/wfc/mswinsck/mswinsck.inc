// Native replacement for the Winsock control (`mswinsck.ocx`, library
// MSWinsockLib; MP-0008, REQ-0001). Included once by forms.cpp after ocx_support.inc,
// inside namespace wfc::detail. Internal to the WFC evaluator; not part of the
// public API.

// ----- Winsock -------------------------------------------------------------------

namespace {

enum SocketState : Integer {
    kClosed = 0,
    kOpen = 1,
    kListening = 2,
    kConnectionPending = 3,
    kResolving = 4,
    kConnecting = 6,
    kConnected = 7,
    kClosing = 8,
    kSocketError = 9
};

struct WinsockState final : OcxState {
    net::Handle socket{net::kInvalid};
    std::string received;  // data waiting for GetData
    std::map<long, net::Handle> pending;  // connections offered, by request
    std::unique_ptr<net::Lookup> lookup;  // the address of RemoteHost
    long sent{0};  // bytes SendData took and no event has told yet
    bool peer_closed{false};
    bool bound{false};
    bool port_given{false};  // the system chose LocalPort, until Close
    ~WinsockState() override {
        net::close(socket);
        for (const auto& [id, handle] : pending) {
            net::close(handle);
        }
    }
};

std::vector<std::weak_ptr<InstanceData>>& live_sockets() {
    static std::vector<std::weak_ptr<InstanceData>> sockets;
    return sockets;
}

[[nodiscard]] WinsockState& socket_state(ControlObject& control) {
    if (control.comctl->ocx == nullptr) {
        control.comctl->ocx = std::make_shared<WinsockState>();
        live_sockets().push_back(control.self);
    }
    return static_cast<WinsockState&>(*control.comctl->ocx);
}

void set_state(Interpreter& in, ControlObject& control, const Integer state) {
    control.values["state"] = Value{static_cast<Int16>(state)};  // an Integer
    // A real host sleeps in its message loop: a wake-up timer polls sockets
    // for as long as one is open.
    auto& runtime = FormSupport::runtime(in);
    if (runtime.headless == nullptr) {
        const bool awake = wfc::mswinsck::keeps_host_awake(
            static_cast<wfc::mswinsck::SocketState>(state));
        if (awake && !runtime.sockets_awake) {
            runtime.host->wake_timer(0, 25);
            runtime.sockets_awake = true;
        }
    }
}

void reset_socket(Interpreter& in, ControlObject& control, const Integer state) {
    auto& socket = socket_state(control);
    net::close(socket.socket);
    socket.socket = net::kInvalid;
    for (const auto& [id, handle] : socket.pending) {
        net::close(handle);
    }
    socket.pending.clear();
    socket.received.clear();
    socket.lookup.reset();
    socket.sent = 0;
    socket.bound = false;
    if (std::exchange(socket.port_given, false)) {
        control.values["localport"] = Value{Integer{0}};
    }
    socket.peer_closed = false;
    control.values["bytesreceived"] = Value{Integer{0}};
    set_state(in, control, state);
}

// Raises an event for the form and for the variables that hold the control.
// `event`: its name and those of its parameters, as they are declared.
[[nodiscard]] bool raise_socket_event(Interpreter& in, ControlObject& control,
                                      const std::vector<std::string>& event,
                                      const std::vector<Value>& values) {
    std::vector<CallArgument> arguments;
    arguments.reserve(values.size());
    for (const Value& value : values) {
        arguments.push_back(CallArgument{value, nullptr, false, {}});
    }
    return FormSupport::raise_from_host(in, control, lower_text(event.front()),
                                        event, arguments,
                                        FormSupport::offset_of(in));
}

// LocalPort tells the port of the socket while it is open.
void take_local_port(ControlObject& control) {
    auto& socket = socket_state(control);
    if (property_whole(control, "localport") == 0) {
        socket.port_given = true;
    }
    control.values["localport"] =
        Value{static_cast<Integer>(net::local_port(socket.socket))};
}

// Reports a socket failure as the Error event.
[[nodiscard]] bool socket_error(Interpreter& in, ControlObject& control,
                                const int code) {
    reset_socket(in, control, kSocketError);
    std::vector<Value> arguments{Value{static_cast<Int16>(code)},
                                 Value{net::error_text(code)},
                                 Value{static_cast<Integer>(
                                     0x800A0000U |
                                     (static_cast<unsigned>(code) & 0xFFFFU))},
                                 Value{std::string{"Winsock"}},
                                 Value{std::string{}},
                                 Value{Integer{0}},
                                 Value{true}};
    return raise_socket_event(
        in, control,
        {"Error", "Number", "Description", "Scode", "Source", "HelpFile",
         "HelpContext", "CancelDisplay"},
        arguments);
}

[[nodiscard]] bool is_udp(ControlObject& control) {
    return property_whole(control, "protocol") == 1;
}

[[nodiscard]] long socket_status(ControlObject& control) {
    return property_whole(control, "state");
}

[[nodiscard]] wfc::mswinsck::SocketState current_state(ControlObject& control) {
    return static_cast<wfc::mswinsck::SocketState>(socket_status(control));
}

// A refusal of the state rules (states.hpp) as the control reports it.
[[nodiscard]] NativeFailure refusal(const wfc::mswinsck::Result result) {
    return NativeFailure{static_cast<Integer>(wfc::mswinsck::error_number(result)),
                         wfc::mswinsck::error_message(result)};
}

// The bytes of a value as Winsock sends them (measured, control-probe-7);
// nothing when its type does not travel.
[[nodiscard]] std::optional<std::string> wire_bytes(const Value& value) {
    const auto little = [](auto number) {
        std::string bytes(sizeof(number), '\0');
        std::memcpy(bytes.data(), &number, sizeof(number));
        return bytes;
    };
    if (const auto* text = std::get_if<std::string>(&value)) {
        return text_to_ansi_bytes(*text);
    }
    if (const auto* array = std::get_if<ArrayValue>(&value)) {
        if (array->is_variant_element || array->is_object_element ||
            array->element_type_index != Value{Byte{}}.index()) {
            return std::nullopt;
        }
        // Only the first dimension travels.
        std::size_t count = array->elements.size();
        std::size_t stride = 1;
        if (!array->dimensions.empty()) {
            const auto& [low, high] = array->dimensions.front();
            const auto first = static_cast<std::size_t>(
                std::max<long long>(static_cast<long long>(high) - low + 1, 1));
            stride = count / first;
            count = first;
        }
        std::string bytes;
        bytes.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            const auto* element =
                std::get_if<Byte>(&array->elements[i * stride]);
            bytes.push_back(element != nullptr ? static_cast<char>(*element)
                                               : '\0');
        }
        return bytes;
    }
    if (const auto* number = std::get_if<Integer>(&value)) {
        return little(*number);
    }
    if (const auto* number = std::get_if<Int16>(&value)) {
        return little(*number);
    }
    if (const auto* number = std::get_if<Byte>(&value)) {
        return little(*number);
    }
    if (const auto* number = std::get_if<double>(&value)) {
        return little(*number);
    }
    if (const auto* number = std::get_if<float>(&value)) {
        return little(*number);
    }
    if (const auto* number = std::get_if<Currency>(&value)) {
        return little(number->scaled);
    }
    if (const auto* date = std::get_if<DateValue>(&value)) {
        return little(date->serial);
    }
    if (const auto* error = std::get_if<ErrorValue>(&value)) {
        return little(static_cast<std::uint32_t>(error->code) | 0x800A0000U);
    }
    if (const auto* flag = std::get_if<bool>(&value)) {
        return little(static_cast<Int16>(*flag ? -1 : 0));
    }
    if (std::holds_alternative<Null>(value)) {
        return std::string{};
    }
    if (std::holds_alternative<ObjectInstance>(value)) {
        // Its default property.
        return text_to_ansi_bytes(FormSupport::text_of(value));
    }
    return std::nullopt;
}

// What GetData and PeekData give for `type`, a VarType that travels. Too few
// bytes for the type give its zero value.
[[nodiscard]] Value wire_value(const std::string& bytes, const long type) {
    const auto read = [&](auto zero) {
        decltype(zero) number{};
        if (bytes.size() >= sizeof(number)) {
            std::memcpy(&number, bytes.data(), sizeof(number));
        }
        return number;
    };
    switch (type) {
        case 2:
            return Value{read(Int16{})};
        case 3:
            return Value{read(Integer{})};
        case 4:
            return Value{read(0.0F)};
        case 5:
            return Value{read(0.0)};
        case 6:
            return Value{Currency{read(std::int64_t{})}};
        case 7:
            return Value{DateValue{read(0.0)}};
        case 10:
            return Value{ErrorValue{read(std::int32_t{})}};
        case 11:
            return Value{read(Int16{}) != 0};
        case 17:
            return Value{read(Byte{})};
        case wfc::mswinsck::kByteArray: {
            ArrayValue array;
            array.is_dynamic = true;
            array.element_type_index = Value{Byte{}}.index();
            array.elements.reserve(bytes.size());
            for (const char byte : bytes) {
                array.elements.emplace_back(static_cast<Byte>(byte));
            }
            return Value{std::move(array)};
        }
        default:
            return Value{ansi_bytes_to_text(bytes)};
    }
}

// The type GetData reads: that of a declared variable, else the one the call
// names, else that of what the Variant holds (an empty one takes bytes).
[[nodiscard]] long wire_type(const CallArgument& target, const Value* named) {
    const Value& held =
        target.byref_target != nullptr ? *target.byref_target : target.value;
    if (named != nullptr && !target.typed_target && !target.array_target) {
        return static_cast<long>(as_double(*named));
    }
    if (const auto* array = std::get_if<ArrayValue>(&held)) {
        return !array->is_variant_element && !array->is_object_element &&
                       array->element_type_index == Value{Byte{}}.index()
                   ? wfc::mswinsck::kByteArray
                   : 0;
    }
    return std::visit(
        [](const auto& value) -> long {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, Empty>) {
                return wfc::mswinsck::kByteArray;
            } else if constexpr (std::is_same_v<T, Int16>) {
                return 2;
            } else if constexpr (std::is_same_v<T, Integer>) {
                return 3;
            } else if constexpr (std::is_same_v<T, float>) {
                return 4;
            } else if constexpr (std::is_same_v<T, double>) {
                return 5;
            } else if constexpr (std::is_same_v<T, Currency>) {
                return 6;
            } else if constexpr (std::is_same_v<T, DateValue>) {
                return 7;
            } else if constexpr (std::is_same_v<T, std::string>) {
                return 8;
            } else if constexpr (std::is_same_v<T, ErrorValue>) {
                return 10;
            } else if constexpr (std::is_same_v<T, bool>) {
                return 11;
            } else if constexpr (std::is_same_v<T, Byte>) {
                return 17;
            } else {
                return 0;
            }
        },
        held);
}

// One pass over a socket control; false when a handler failed.
[[nodiscard]] bool poll_socket(Interpreter& in, ControlObject& control) {
    auto& socket = socket_state(control);
    int error = 0;
    if (socket.sent > 0) {
        // One pair of events for everything sent since the last look.
        const Value sent{static_cast<Integer>(std::exchange(socket.sent, 0))};
        if (!raise_socket_event(in, control, {"SendProgress", "bytesSent", "bytesRemaining"},
                                {sent, Value{Integer{0}}})) {
            return false;
        }
        if (socket_status(control) == kConnected &&
            !raise_socket_event(in, control, {"SendComplete"}, {})) {
            return false;
        }
    }
    const long state = socket_status(control);
    if (state == kResolving) {
        std::string address;
        const auto progress = socket.lookup != nullptr
                                  ? socket.lookup->status(address, error)
                                  : net::Progress::Failed;
        if (progress == net::Progress::Pending) {
            return true;
        }
        socket.lookup.reset();
        if (progress == net::Progress::Failed) {
            return socket_error(in, control, error);
        }
        control.values["remotehostip"] = Value{address};
        if (net::connect(
                socket.socket, address,
                static_cast<int>(property_whole(control, "remoteport")),
                address, error) == net::Progress::Failed) {
            return socket_error(in, control, error);
        }
        set_state(in, control, kConnecting);
        return true;
    }
    if (state == kListening) {
        for (;;) {
            const net::Handle accepted = net::accept(socket.socket, error);
            if (accepted == net::kInvalid) {
                return error == 0 || socket_error(in, control, error);
            }
            const long request = static_cast<long>(accepted);
            socket.pending[request] = accepted;
            if (!raise_socket_event(in, control, {"ConnectionRequest", "requestID"},
                                    {Value{static_cast<Integer>(request)}})) {
                return false;
            }
            // A request nobody accepted is refused.
            if (const auto left = socket.pending.find(request);
                left != socket.pending.end()) {
                net::close(left->second);
                socket.pending.erase(left);
            }
        }
    }
    if (state == kConnecting) {
        const auto progress = net::connect_status(socket.socket, error);
        if (progress == net::Progress::Pending) {
            return true;
        }
        if (progress == net::Progress::Failed) {
            return socket_error(in, control, error);
        }
        std::string address;
        int port = 0;
        if (net::peer(socket.socket, address, port)) {
            control.values["remotehostip"] = Value{address};
        }
        take_local_port(control);
        set_state(in, control, kConnected);
        return raise_socket_event(in, control, {"Connect"}, {});
    }
    if (state == kConnected && !is_udp(control)) {
        const long count = net::receive(socket.socket, socket.received, error);
        if (count > 0) {
            control.values["bytesreceived"] =
                Value{static_cast<Integer>(socket.received.size())};
            if (!raise_socket_event(
                    in, control, {"DataArrival", "bytesTotal"},
                    {Value{static_cast<Integer>(socket.received.size())}})) {
                return false;
            }
        } else if (count == 0) {
            set_state(in, control, kClosing);
            return raise_socket_event(in, control, {"Close"}, {});
        } else if (error != 0) {
            return socket_error(in, control, error);
        }
        return true;
    }
    if (state == kOpen && is_udp(control)) {
        for (;;) {
            std::string datagram;
            std::string address;
            int port = 0;
            const long count =
                net::receive_from(socket.socket, datagram, address, port, error);
            if (count < 0) {
                return error == 0 || socket_error(in, control, error);
            }
            socket.received = datagram;
            control.values["remotehostip"] = Value{address};
            control.values["remoteport"] = Value{static_cast<Integer>(port)};
            control.values["bytesreceived"] =
                Value{static_cast<Integer>(socket.received.size())};
            if (!raise_socket_event(
                    in, control, {"DataArrival", "bytesTotal"},
                    {Value{static_cast<Integer>(socket.received.size())}})) {
                return false;
            }
            // What the handler leaves of a datagram is lost.
            socket.received.clear();
            control.values["bytesreceived"] = Value{Integer{0}};
            if (socket_status(control) != kOpen) {
                return true;
            }
        }
    }
    return true;
}

// Opens the control's socket when it has none; false on failure.
[[nodiscard]] bool ensure_socket(Interpreter& in, ControlObject& control,
                                 NativeFailure& failure) {
    auto& socket = socket_state(control);
    if (socket.socket != net::kInvalid) {
        return true;
    }
    int error = 0;
    socket.socket = net::open(is_udp(control), error);
    if (socket.socket == net::kInvalid) {
        failure = NativeFailure{static_cast<Integer>(error),
                                net::error_text(error)};
        return false;
    }
    control.values["sockethandle"] =
        Value{static_cast<Integer>(socket.socket)};
    static_cast<void>(in);
    return true;
}

[[nodiscard]] bool bind_socket(Interpreter& in, ControlObject& self,
                               const std::string& address, const long port,
                               NativeFailure& failure) {
    if (!ensure_socket(in, self, failure)) {
        return false;
    }
    auto& socket = socket_state(self);
    int error = 0;
    if (!net::bind(socket.socket, address, static_cast<int>(port), error)) {
        failure = NativeFailure{static_cast<Integer>(error),
                                net::error_text(error)};
        return false;
    }
    take_local_port(self);
    socket.bound = true;
    return true;
}

bool winsock_get(Interpreter& in, ControlObject& self, const std::string& member,
                 std::vector<CallArgument>& arguments, Value& result,
                 NativeFailure& failure) {
    auto& socket = socket_state(self);
    const auto optional = [&](const std::size_t at) -> const Value* {
        return at < arguments.size() && !arguments[at].omitted
                   ? &arguments[at].value
                   : nullptr;
    };
    result = Value{Empty{}};
    if (member == "localip") {
        result = Value{net::local_address()};
        return true;
    }
    if (member == "localhostname") {
        result = Value{net::host_name()};
        return true;
    }
    if (member == "close") {
        const bool had_socket = socket.socket != net::kInvalid;
        reset_socket(in, self, kClosed);
        static_cast<void>(had_socket);
        return true;
    }
    if (member == "listen") {
        if (const auto refused = wfc::mswinsck::check_listen(
                current_state(self), is_udp(self));
            refused != wfc::mswinsck::Result::ok) {
            failure = refusal(refused);
            return true;
        }
        if (socket.socket == net::kInvalid &&
            !bind_socket(in, self, "", property_whole(self, "localport"),
                         failure)) {
            return true;
        }
        int error = 0;
        if (!net::listen(socket.socket, error)) {
            failure = NativeFailure{static_cast<Integer>(error),
                                    net::error_text(error)};
            return true;
        }
        set_state(in, self, kListening);
        return true;
    }
    if (member == "bind") {
        if (const auto refused = wfc::mswinsck::check_closed(
                    current_state(self));
                refused != wfc::mswinsck::Result::ok) {
            failure = refusal(refused);
            return true;
        }
        const long port = optional(0) != nullptr
                              ? static_cast<long>(as_double(*optional(0)))
                              : property_whole(self, "localport");
        const std::string address =
            optional(1) != nullptr ? FormSupport::text_of(*optional(1))
                                   : std::string{};
        if (bind_socket(in, self, address, port, failure)) {
            set_state(in, self, kOpen);
        }
        return true;
    }
    if (member == "connect") {
        if (const auto refused = wfc::mswinsck::check_closed(
                    current_state(self));
                refused != wfc::mswinsck::Result::ok) {
            failure = refusal(refused);
            return true;
        }
        if (optional(0) != nullptr) {
            self.values["remotehost"] = Value{FormSupport::text_of(*optional(0))};
        }
        if (optional(1) != nullptr) {
            self.values["remoteport"] =
                Value{static_cast<Integer>(as_double(*optional(1)))};
        }
        if (is_udp(self)) {
            // A datagram socket "connects" by remembering the peer.
            if (ensure_socket(in, self, failure)) {
                set_state(in, self, kOpen);
            }
            return true;
        }
        if (!ensure_socket(in, self, failure)) {
            return true;
        }
        std::string address;
        int error = 0;
        if (const std::string host = property_text(self, "remotehost");
            net::is_name(host)) {
            socket.lookup = net::look_up(host, error);
            if (socket.lookup == nullptr) {
                if (!socket_error(in, self, error)) {
                    failure = FormSupport::reported();
                }
                return true;
            }
            set_state(in, self, kResolving);
            return true;
        }
        const auto progress = net::connect(
            socket.socket, property_text(self, "remotehost"),
            static_cast<int>(property_whole(self, "remoteport")), address, error);
        if (progress == net::Progress::Failed) {
            if (!socket_error(in, self, error)) {
                failure = FormSupport::reported();
            }
            return true;
        }
        self.values["remotehostip"] = Value{address};
        set_state(in, self, kConnecting);
        return true;
    }
    if (member == "accept") {
        if (const auto refused = wfc::mswinsck::check_closed(
                    current_state(self));
                refused != wfc::mswinsck::Result::ok) {
            failure = refusal(refused);
            return true;
        }
        const long request = optional(0) != nullptr
                                 ? static_cast<long>(as_double(*optional(0)))
                                 : 0;
        // The request belongs to the listening control that raised it.
        const auto form = self.form.lock();
        net::Handle taken = net::kInvalid;
        if (form != nullptr) {
            FormSupport::for_each_control(*form, [&](ControlObject& other) {
                if (other.comctl != nullptr &&
                    other.comctl->ocx != nullptr && &other != &self) {
                    auto& state = static_cast<WinsockState&>(*other.comctl->ocx);
                    const auto found = state.pending.find(request);
                    if (found != state.pending.end() && taken == net::kInvalid) {
                        taken = found->second;
                        state.pending.erase(found);
                    }
                }
            });
        }
        if (taken == net::kInvalid) {
            constexpr int kNotASocket = 10038;
            failure = NativeFailure{kNotASocket, net::error_text(kNotASocket)};
            return true;
        }
        socket.socket = taken;
        std::string address;
        int port = 0;
        if (net::peer(taken, address, port)) {
            self.values["remotehostip"] = Value{address};
            self.values["remoteport"] = Value{static_cast<Integer>(port)};
        }
        take_local_port(self);
        self.values["sockethandle"] = Value{static_cast<Integer>(taken)};
        set_state(in, self, kConnected);
        return true;
    }
    if (member == "senddata") {
        if (arguments.size() != 1U) {
            failure = NativeFailure{450, "Wrong number of arguments"};
            return true;
        }
        const auto refused = wfc::mswinsck::check_send(current_state(self),
                                                       is_udp(self));
        if (refused != wfc::mswinsck::Result::ok) {
            failure = refusal(refused);
            return true;
        }
        const auto wire =
            wire_bytes(arguments[0].lent_array &&
                               arguments[0].byref_target != nullptr
                           ? *arguments[0].byref_target
                           : arguments[0].value);
        if (!wire.has_value()) {
            failure = refusal(wfc::mswinsck::Result::unsupported_type);
            return true;
        }
        const std::string& bytes = *wire;
        int error = 0;
        if (is_udp(self)) {
            if (!ensure_socket(in, self, failure)) {
                return true;
            }
            if (!socket.bound && property_whole(self, "localport") > 0 &&
                !bind_socket(in, self, "", property_whole(self, "localport"),
                             failure)) {
                return true;  // a datagram uses LocalPort as its own port
            }
            if (socket_status(self) == kClosed) {
                set_state(in, self, kOpen);
            }
            if (!net::send_to(socket.socket, bytes,
                              property_text(self, "remotehost"),
                              static_cast<int>(property_whole(self, "remoteport")),
                              error)) {
                failure = NativeFailure{static_cast<Integer>(error),
                                        net::error_text(error)};
                return true;
            }
        } else {
            if (!net::send(socket.socket, bytes, error)) {
                if (!socket_error(in, self, error)) {
                    failure = FormSupport::reported();
                }
                return true;
            }
            // SendProgress and SendComplete follow when events run.
            socket.sent += static_cast<long>(bytes.size());
        }
        return true;
    }
    if (member == "getdata" || member == "peekdata") {
        if (arguments.empty()) {
            failure = NativeFailure{450, "Wrong number of arguments"};
            return true;
        }
        const bool udp = is_udp(self);
        if (const auto refused =
                wfc::mswinsck::check_receive(current_state(self), udp);
            refused != wfc::mswinsck::Result::ok) {
            failure = refusal(refused);
            return true;
        }
        if (udp && socket.received.empty()) {
            return true;  // no datagram: the variable stays as it is
        }
        const long type = wire_type(arguments[0], optional(1));
        if (!wfc::mswinsck::type_travels(type)) {
            failure = refusal(wfc::mswinsck::Result::unsupported_type);
            return true;
        }
        std::size_t limit = socket.received.size();
        if (optional(2) != nullptr) {
            const double most = as_double(*optional(2));
            if (most < 0.0) {
                constexpr int kBadArgument = 10014;
                failure =
                    NativeFailure{kBadArgument, net::error_text(kBadArgument)};
                return true;
            }
            limit = std::min(limit, static_cast<std::size_t>(most));
        }
        if (const auto width =
                static_cast<std::size_t>(wfc::mswinsck::type_width(type));
            width > 0U) {
            limit = limit < width ? 0U : width;  // all of the value or nothing
        }
        if (Value* target = arguments[0].byref_target; target != nullptr) {
            // An array of fixed size has no room for other elements.
            const auto* fixed = std::get_if<ArrayValue>(target);
            if (!arguments[0].array_target || fixed == nullptr ||
                fixed->is_dynamic) {
                *target = wire_value(socket.received.substr(0, limit), type);
            }
        }
        const bool cut = udp && limit < socket.received.size();
        if (member == "getdata") {
            socket.received.erase(0, udp ? std::string::npos : limit);
            self.values["bytesreceived"] =
                Value{static_cast<Integer>(socket.received.size())};
        }
        if (cut) {
            // The rest of a datagram is lost.
            constexpr int kMessageSize = 10040;
            failure =
                NativeFailure{kMessageSize, net::error_text(kMessageSize)};
        }
        return true;
    }
    return false;
}

bool winsock_put(Interpreter& in, ControlObject& self, const std::string& member,
                 const Value& value, NativeFailure& failure) {
    if (member == "protocol" || member == "localport" ||
        ((member == "remotehost" || member == "remoteport") &&
         !is_udp(self))) {
        if (const auto refused =
                wfc::mswinsck::check_closed(current_state(self));
            refused != wfc::mswinsck::Result::ok) {
            failure = refusal(refused);
            return true;
        }
    }
    static_cast<void>(in);
    static_cast<void>(value);
    return false;
}

}  // namespace

// Polls every Winsock control for connections, data and closes; false when an
// event handler failed. Called from the event loop and DoEvents.
bool ocx_poll_sockets(Interpreter& in) {
    auto& sockets = live_sockets();
    // Handlers may create or release controls: work on a snapshot.
    std::vector<std::shared_ptr<InstanceData>> snapshot;
    for (auto it = sockets.begin(); it != sockets.end();) {
        if (auto locked = it->lock()) {
            snapshot.push_back(std::move(locked));
            ++it;
        } else {
            it = sockets.erase(it);
        }
    }
    // A listener tells of a connection before the other end does.
    std::stable_partition(
        snapshot.begin(), snapshot.end(), [](const auto& instance) {
            ControlObject* control = control_of(*instance);
            return control != nullptr && socket_status(*control) == kListening;
        });
    for (const auto& instance : snapshot) {
        ControlObject* control = control_of(*instance);
        if (control == nullptr || control->comctl == nullptr ||
            control->comctl->ocx == nullptr) {
            continue;
        }
        if (!poll_socket(in, *control)) {
            return false;
        }
    }
    return true;
}

bool ocx_has_sockets() {
    for (const auto& weak : live_sockets()) {
        if (const auto locked = weak.lock()) {
            const ControlObject* control = control_of(*locked);
            if (control != nullptr && control->comctl != nullptr &&
                control->comctl->ocx != nullptr &&
                FormSupport::number_of(*control, "state") != 0.0) {
                return true;
            }
        }
    }
    return false;
}
