// Native replacement for the Winsock control (`mswinsck.ocx`, library
// MSWinsockLib; MP-0008, REQ-0001). Included once by forms.cpp after ocx_support.inc,
// inside namespace wfc::detail. Internal to the WFC evaluator; not part of the
// public API.
//
// What the control does is in engine.hpp; here are the values and the events
// of the evaluator.

// ----- Winsock -------------------------------------------------------------------

namespace {

constexpr Integer kWrongArguments = 450;
constexpr const char* kWrongArgumentsText =
    "Wrong number of arguments or invalid property assignment";

[[nodiscard]] NativeFailure native_failure(
    const wfc::mswinsck::Failure& failure) {
    return NativeFailure{static_cast<Integer>(failure.number), failure.text};
}

// `value` as a property or an argument of `type` takes it; nothing when it is
// no such value.
[[nodiscard]] std::optional<Value> converted(Interpreter& in, Value value,
                                             const char* type) {
    if (std::holds_alternative<ObjectInstance>(value) &&
        !FormSupport::resolve(in, value)) {  // its default property
        return std::nullopt;
    }
    if (std::holds_alternative<Empty>(value) &&
        std::string_view{type} != "String") {
        value = Value{Integer{0}};
    }
    NativeFailure failure;
    if (std::holds_alternative<Null>(value) ||
        !coerce_property(in, value, type, failure)) {
        return std::nullopt;
    }
    return value;
}

// The engine of a control and the way to its events. `in` and `control` are
// set for each call, for the evaluator does not keep them for the control.
struct WinsockState final : OcxState, wfc::mswinsck::Host {
    wfc::mswinsck::Engine engine{*this};
    Interpreter* in{nullptr};
    ControlObject* control{nullptr};

    // While it is closed, the form may have set the properties by itself.
    void load() {
        if (engine.properties().state != wfc::mswinsck::SocketState::closed) {
            return;
        }
        // All of them first: each one set writes the others back (store).
        const long protocol = property_whole(*control, "protocol");
        const long local_port = property_whole(*control, "localport");
        const long remote_port = property_whole(*control, "remoteport");
        const std::string remote_host = property_text(*control, "remotehost");
        const auto& own = engine.properties();
        if (protocol != own.protocol) {
            static_cast<void>(engine.set_protocol(protocol));
        }
        if (local_port != own.local_port) {
            static_cast<void>(engine.set_local_port(local_port));
        }
        if (remote_port != own.remote_port) {
            static_cast<void>(engine.set_remote_port(remote_port));
        }
        if (remote_host != own.remote_host) {
            static_cast<void>(engine.set_remote_host(remote_host));
        }
    }

    void store() {
        if (control->comctl->ocx.get() != this) {
            return;  // the handler of an event unloaded the form
        }
        const auto& own = engine.properties();
        const auto whole = [&](const char* name, const long value) {
            control->values[name] = Value{static_cast<Integer>(value)};
        };
        whole("protocol", own.protocol);
        whole("localport", own.local_port);
        whole("remoteport", own.remote_port);
        whole("sockethandle", own.handle);
        whole("bytesreceived", own.bytes_received);
        control->values["state"] =
            Value{static_cast<Int16>(own.state)};  // an Integer
        control->values["remotehost"] = Value{own.remote_host};
        control->values["remotehostip"] = Value{own.remote_host_ip};
    }

    void changed() override { store(); }

    // Raises an event for the form and for the variables that hold the
    // control. `event`: its name and those of its parameters, as declared.
    [[nodiscard]] bool raise(const std::vector<std::string>& event,
                             const std::vector<Value>& values) {
        std::vector<CallArgument> arguments;
        arguments.reserve(values.size());
        for (const Value& value : values) {
            arguments.push_back(CallArgument{value, nullptr, false, {}});
        }
        // The handler may call the control, which sets these again.
        Interpreter* const running = in;
        ControlObject* const self = control;
        const bool ok = FormSupport::raise_from_host(
            *running, *self, lower_text(event.front()), event, arguments,
            FormSupport::offset_of(*running));
        in = running;
        control = self;
        return ok;
    }

    bool on_error(const int number, const std::string& text) override {
        return raise({"Error", "Number", "Description", "Scode", "Source",
                      "HelpFile", "HelpContext", "CancelDisplay"},
                     {Value{static_cast<Int16>(number)}, Value{text},
                      Value{static_cast<Integer>(
                          0x800A0000U |
                          (static_cast<unsigned>(number) & 0xFFFFU))},
                      Value{std::string{"Winsock"}}, Value{std::string{}},
                      Value{Integer{0}}, Value{true}});
    }
    bool on_data_arrival(const long total) override {
        return raise({"DataArrival", "bytesTotal"},
                     {Value{static_cast<Integer>(total)}});
    }
    bool on_connect() override { return raise({"Connect"}, {}); }
    bool on_connection_request(const long request) override {
        return raise({"ConnectionRequest", "requestID"},
                     {Value{static_cast<Integer>(request)}});
    }
    bool on_close() override { return raise({"Close"}, {}); }
    bool on_send_progress(const long sent, const long remaining) override {
        return raise({"SendProgress", "bytesSent", "bytesRemaining"},
                     {Value{static_cast<Integer>(sent)},
                      Value{static_cast<Integer>(remaining)}});
    }
    bool on_send_complete() override { return raise({"SendComplete"}, {}); }
};

std::vector<std::weak_ptr<InstanceData>>& live_sockets() {
    static std::vector<std::weak_ptr<InstanceData>> sockets;
    return sockets;
}

// The state of a control, ready for a call.
[[nodiscard]] std::shared_ptr<WinsockState> socket_state(
    Interpreter& in, ControlObject& control) {
    if (control.comctl->ocx == nullptr) {
        auto made = std::make_shared<WinsockState>();
        // A real host sleeps in its message loop: news of a socket wake it.
        if (auto& runtime = FormSupport::runtime(in);
            runtime.headless == nullptr) {
            made->engine.watch([host = runtime.host.get()] { host->wake(); });
        }
        control.comctl->ocx = std::move(made);
        // The control of a form that is loaded again is there already.
        auto& sockets = live_sockets();
        const auto self = control.self.lock();
        if (std::none_of(sockets.begin(), sockets.end(), [&](const auto& one) {
                return one.lock() == self;
            })) {
            sockets.push_back(control.self);
        }
    }
    auto state = std::static_pointer_cast<WinsockState>(control.comctl->ocx);
    state->in = &in;
    state->control = &control;
    state->load();
    return state;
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
// names (0 when it names none), else that of what the Variant holds (an empty
// one takes bytes).
[[nodiscard]] long wire_type(Interpreter& in, const CallArgument& target,
                             const Value* named) {
    const Value& held =
        target.byref_target != nullptr ? *target.byref_target : target.value;
    if (named != nullptr && !target.typed_target && !target.array_target) {
        const auto number = converted(in, *named, "Long");
        return number.has_value() && !std::holds_alternative<Empty>(*named)
                   ? static_cast<long>(std::get<Integer>(*number))
                   : 0;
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

bool winsock_get(Interpreter& in, ControlObject& self, const std::string& member,
                 std::vector<CallArgument>& arguments, Value& result,
                 NativeFailure& failure) {
    if (member == "localip" || member == "localhostname") {
        result = Value{member == "localip" ? net::local_address()
                                           : net::host_name()};
        return true;
    }
    // The fewest and the most arguments of each method.
    static const std::map<std::string, std::pair<std::size_t, std::size_t>>
        kMethods{{"close", {0, 0}},    {"listen", {0, 0}},
                 {"bind", {0, 2}},     {"connect", {0, 2}},
                 {"accept", {1, 1}},   {"senddata", {1, 1}},
                 {"getdata", {1, 3}},  {"peekdata", {1, 3}}};
    const auto method = kMethods.find(member);
    const auto state = socket_state(in, self);
    if (method == kMethods.end()) {
        state->store();
        return false;  // the value of a property
    }
    result = Value{Empty{}};
    if (arguments.size() < method->second.first ||
        arguments.size() > method->second.second) {
        failure = NativeFailure{kWrongArguments, kWrongArgumentsText};
        return true;
    }
    auto& engine = state->engine;
    const auto done = [&](const wfc::mswinsck::Failure& refused) {
        state->store();
        if (refused) {
            failure = native_failure(refused);
        }
        return true;
    };
    const auto optional = [&](const std::size_t at) -> const Value* {
        return at < arguments.size() && !arguments[at].omitted
                   ? &arguments[at].value
                   : nullptr;
    };
    using wfc::mswinsck::refusal;
    using wfc::mswinsck::Result;
    if (member == "close") {
        engine.close();
        return done({});
    }
    if (member == "listen") {
        return done(engine.listen());
    }
    if (member == "bind" || member == "connect") {
        if (const auto refused = refusal(
                wfc::mswinsck::check_closed(engine.properties().state))) {
            return done(refused);
        }
        const bool bind = member == "bind";
        const Value* const port = optional(bind ? 0 : 1);
        const Value* const host = optional(bind ? 1 : 0);
        std::optional<Value> number;
        std::optional<Value> text;
        if ((port != nullptr &&
             !(number = converted(in, *port, "Long")).has_value()) ||
            (host != nullptr &&
             !(text = converted(in, *host, "String")).has_value())) {
            return done(refusal(Result::unsupported_type));
        }
        if (text.has_value() && !bind) {
            static_cast<void>(
                engine.set_remote_host(std::get<std::string>(*text)));
        }
        if (number.has_value()) {
            const long wanted = std::get<Integer>(*number);
            if (const auto refused = bind ? engine.set_local_port(wanted)
                                          : engine.set_remote_port(wanted)) {
                return done(refused);
            }
        }
        return done(bind ? engine.bind(text.has_value()
                                           ? std::get<std::string>(*text)
                                           : std::string{})
                         : engine.connect());
    }
    if (member == "accept") {
        const auto request = converted(in, arguments[0].value, "Long");
        if (!request.has_value()) {
            failure = NativeFailure{13, "Type mismatch"};
            return true;
        }
        return done(engine.accept(std::get<Integer>(*request)));
    }
    if (member == "senddata") {
        if (const auto refused = engine.check_send()) {
            return done(refused);
        }
        if (std::holds_alternative<ObjectInstance>(arguments[0].value) &&
            !FormSupport::resolve(in, arguments[0].value)) {
            return done(refusal(Result::unsupported_type));
        }
        const auto wire =
            wire_bytes(arguments[0].lent_array &&
                               arguments[0].byref_target != nullptr
                           ? *arguments[0].byref_target
                           : arguments[0].value);
        return done(wire.has_value() ? engine.send(*wire)
                                     : refusal(Result::unsupported_type));
    }
    // GetData and PeekData
    bool nothing = false;
    if (const auto refused = engine.check_receive(nothing)) {
        return done(refused);
    }
    if (nothing) {
        return true;  // no datagram: the variable stays as it is
    }
    const long type = wire_type(in, arguments[0], optional(1));
    if (!wfc::mswinsck::type_travels(type)) {
        return done(refusal(Result::unsupported_type));
    }
    std::optional<double> most;
    if (optional(2) != nullptr) {
        // What is no number does not limit anything.
        if (const auto number = converted(in, *optional(2), "Double")) {
            most = std::get<double>(*number);
        }
    }
    std::string bytes;
    const auto refused = engine.receive(
        static_cast<std::size_t>(wfc::mswinsck::type_width(type)),
        most.has_value() ? &*most : nullptr, member == "peekdata", bytes);
    if (refused.number == wfc::mswinsck::kBadArgument) {
        return done(refused);
    }
    if (Value* target = arguments[0].byref_target; target != nullptr) {
        // An array of fixed size has no room for other elements.
        const auto* fixed = std::get_if<ArrayValue>(target);
        if (!arguments[0].array_target || fixed == nullptr ||
            fixed->is_dynamic) {
            *target = wire_value(bytes, type);
        }
    }
    return done(refused);
}

bool winsock_put(Interpreter& in, ControlObject& self, const std::string& member,
                 const Value& value, NativeFailure& failure) {
    if (member == "state" || member == "bytesreceived" ||
        member == "sockethandle" || member == "localip" ||
        member == "localhostname" || member == "remotehostip") {
        failure = NativeFailure{kWrongArguments, kWrongArgumentsText};
        return true;
    }
    const bool host = member == "remotehost" || member == "_remotehost";
    if (!host && member != "protocol" && member != "localport" &&
        member != "remoteport") {
        return false;
    }
    const auto wanted = converted(in, value, host ? "String" : "Long");
    if (!wanted.has_value()) {
        failure = NativeFailure{13, "Type mismatch"};
        return true;
    }
    const auto state = socket_state(in, self);
    auto& engine = state->engine;
    const long number =
        host ? 0L : static_cast<long>(std::get<Integer>(*wanted));
    const auto refused =
        host ? engine.set_remote_host(std::get<std::string>(*wanted))
        : member == "protocol"  ? engine.set_protocol(number)
        : member == "localport" ? engine.set_local_port(number)
                                : engine.set_remote_port(number);
    state->store();
    if (refused) {
        failure = native_failure(refused);
    }
    return true;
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
            return control != nullptr && FormSupport::number_of(*control, "state") == 2.0;
        });
    for (const auto& instance : snapshot) {
        ControlObject* control = control_of(*instance);
        if (control == nullptr || control->comctl == nullptr ||
            control->comctl->ocx == nullptr) {
            continue;
        }
        const auto state = socket_state(in, *control);
        if (!state->engine.poll()) {
            return false;
        }
        state->store();
    }
    return true;
}

// The form of the control is unloaded: its socket goes, and the form has a new
// one when it is loaded again. An event may be running; its state lives on
// until it ends, without a socket.
void ocx_unloaded(ControlObject& control) {
    if (control.class_key != "winsock" || control.comctl == nullptr ||
        control.comctl->ocx == nullptr) {
        return;
    }
    const auto state = std::static_pointer_cast<WinsockState>(
        std::exchange(control.comctl->ocx, nullptr));
    state->engine.close();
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
