// The Winsock control when a COM client creates it (wfc/ocx/class_factory.hpp):
// the engine of the library (engine.hpp) with Variants for values and events
// for the sinks. The control looks at its sockets by a timer, so the thread
// that made it has to get its messages, as with the original. Windows only;
// internal to the library.

#ifndef WFC_MSWINSCK_COM_WINSOCK_HPP
#define WFC_MSWINSCK_COM_WINSOCK_HPP

#include <wfc/mswinsck/engine.hpp>
#include <wfc/ocx/class_factory.hpp>

#include <cstring>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace wfc::mswinsck {

// A Variant that frees what it holds.
class Variant {
public:
    Variant() { VariantInit(&value_); }
    Variant(const Variant&) = delete;
    Variant& operator=(const Variant&) = delete;
    ~Variant() { VariantClear(&value_); }
    [[nodiscard]] VARIANT& get() { return value_; }
    // Converts a copy of `from`; false when it has no such value.
    [[nodiscard]] bool convert(const VARIANT& from, const VARTYPE type) {
        return VariantCopyInd(&value_, &from) == S_OK && value_.vt != VT_NULL &&
               VariantChangeType(&value_, &value_, 0, type) == S_OK;
    }

private:
    VARIANT value_;
};

inline std::string ansi_text(const BSTR text) {
    const int units = static_cast<int>(SysStringLen(text));
    if (units == 0) {
        return {};
    }
    const int count = WideCharToMultiByte(CP_ACP, 0, text, units, nullptr, 0,
                                          nullptr, nullptr);
    std::string bytes(static_cast<std::size_t>(count), '\0');
    WideCharToMultiByte(CP_ACP, 0, text, units, bytes.data(), count, nullptr,
                        nullptr);
    return bytes;
}

inline BSTR wide_text(const std::string& bytes) {
    const int size = static_cast<int>(bytes.size());
    const int count = size == 0 ? 0
                                : MultiByteToWideChar(CP_ACP, 0, bytes.data(),
                                                      size, nullptr, 0);
    BSTR text = SysAllocStringLen(nullptr, static_cast<UINT>(count));
    if (text != nullptr && count > 0) {
        MultiByteToWideChar(CP_ACP, 0, bytes.data(), size, text, count);
    }
    return text;
}

// The bytes SendData writes for a value; nothing when it does not travel.
inline std::optional<std::string> variant_bytes(const VARIANT& given) {
    Variant copy;
    if (VariantCopyInd(&copy.get(), &given) != S_OK) {
        return std::nullopt;
    }
    VARIANT& value = copy.get();
    if (value.vt == VT_DISPATCH &&
        VariantChangeType(&value, &value, 0, VT_BSTR) != S_OK) {
        return std::nullopt;  // an object sends its default property
    }
    if (value.vt == VT_BSTR) {
        return ansi_text(value.bstrVal);
    }
    if (value.vt == VT_NULL) {
        return std::string{};
    }
    if (value.vt == (VT_ARRAY | VT_UI1)) {
        if (value.parray == nullptr) {
            return std::string{};
        }
        // Only the first dimension travels. (COM keeps the bounds last first.)
        SAFEARRAY& array = *value.parray;
        const ULONG count = array.rgsabound[array.cDims - 1].cElements;
        void* data = nullptr;
        if (SafeArrayAccessData(&array, &data) != S_OK) {
            return std::nullopt;
        }
        std::string bytes(static_cast<const char*>(data), count);
        SafeArrayUnaccessData(&array);
        return bytes;
    }
    if (value.vt == VT_EMPTY || !type_travels(value.vt)) {
        return std::nullopt;
    }
    return std::string(reinterpret_cast<const char*>(&value.bVal),
                       static_cast<std::size_t>(type_width(value.vt)));
}

// The value GetData gives for the bytes. Too few of them give zero.
inline bool bytes_variant(const std::string& bytes, const long type,
                          VARIANT& value) {
    VariantInit(&value);
    if (type == VT_BSTR) {
        value.bstrVal = wide_text(bytes);
        value.vt = VT_BSTR;
        return value.bstrVal != nullptr;
    }
    if (type == kByteArray) {
        SAFEARRAY* array =
            SafeArrayCreateVector(VT_UI1, 0, static_cast<ULONG>(bytes.size()));
        void* data = nullptr;
        if (array == nullptr || SafeArrayAccessData(array, &data) != S_OK) {
            return false;
        }
        std::memcpy(data, bytes.data(), bytes.size());
        SafeArrayUnaccessData(array);
        value.parray = array;
        value.vt = VT_ARRAY | VT_UI1;
        return true;
    }
    if (bytes.size() == static_cast<std::size_t>(type_width(type))) {
        std::memcpy(&value.bVal, bytes.data(), bytes.size());
    }
    if (type == VT_BOOL && value.boolVal != VARIANT_FALSE) {
        value.boolVal = VARIANT_TRUE;
    }
    value.vt = static_cast<VARTYPE>(type);
    return true;
}

// The engine and the way to the sinks. The behaviour and the timer both hold
// it, so an event may release the control while the timer still runs.
class WinsockCore final : public Host,
                          public std::enable_shared_from_this<WinsockCore> {
public:
    using Raiser = std::function<void(const std::string& name,
                                      std::vector<VARIANT>& arguments)>;

    ~WinsockCore() override { stop(); }

    [[nodiscard]] Engine& engine() { return engine_; }
    void attach(Raiser raiser) { raiser_ = std::move(raiser); }

    // The control is gone: no more events.
    void detach() {
        raiser_ = nullptr;
        stop();
    }

    void changed() override {
        if (!engine_.awake() || raiser_ == nullptr) {
            stop();
            return;
        }
        if (window_ != nullptr) {
            return;
        }
        window_ = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0,
                                  HWND_MESSAGE, nullptr, nullptr, nullptr);
        if (window_ != nullptr) {
            SetTimer(window_, reinterpret_cast<UINT_PTR>(this), kPeriod, look);
        }
    }

    bool on_error(const int number, const std::string& text) override {
        BSTR description = wide_text(text);
        VARIANT_BOOL cancel = VARIANT_TRUE;
        const BSTR source = SysAllocString(L"Winsock");
        const BSTR help = SysAllocString(L"");
        std::vector<VARIANT> arguments(7);
        for (VARIANT& argument : arguments) {
            VariantInit(&argument);
        }
        arguments[0].vt = VT_I2;
        arguments[0].iVal = static_cast<SHORT>(number);
        arguments[1].vt = VT_BSTR | VT_BYREF;
        arguments[1].pbstrVal = &description;
        arguments[2].vt = VT_I4;
        arguments[2].lVal = static_cast<LONG>(
            0x800A0000UL | (static_cast<unsigned long>(number) & 0xFFFFUL));
        arguments[3].vt = VT_BSTR;
        arguments[3].bstrVal = source;
        arguments[4].vt = VT_BSTR;
        arguments[4].bstrVal = help;
        arguments[5].vt = VT_I4;
        arguments[6].vt = VT_BOOL | VT_BYREF;
        arguments[6].pboolVal = &cancel;
        const bool going_on = raise("Error", arguments);
        SysFreeString(description);
        SysFreeString(source);
        SysFreeString(help);
        return going_on;
    }
    bool on_data_arrival(const long total) override {
        return raise_longs("DataArrival", {total});
    }
    bool on_connect() override { return raise_longs("Connect", {}); }
    bool on_connection_request(const long request) override {
        return raise_longs("ConnectionRequest", {request});
    }
    bool on_close() override { return raise_longs("Close", {}); }
    bool on_send_progress(const long sent, const long remaining) override {
        return raise_longs("SendProgress", {sent, remaining});
    }
    bool on_send_complete() override { return raise_longs("SendComplete", {}); }

private:
    static constexpr UINT kPeriod = 10;  // milliseconds

    static void CALLBACK look(HWND, UINT, const UINT_PTR id, DWORD) {
        // The window, and the timer with it, ends before the core does.
        auto core = reinterpret_cast<WinsockCore*>(id)->shared_from_this();
        static_cast<void>(core->engine_.poll());
    }

    void stop() {
        if (window_ != nullptr) {
            DestroyWindow(std::exchange(window_, nullptr));
        }
    }

    [[nodiscard]] bool raise(const char* name,
                             std::vector<VARIANT>& arguments) {
        if (raiser_ == nullptr) {
            return false;
        }
        const Raiser raiser = raiser_;
        raiser(name, arguments);
        return raiser_ != nullptr;
    }

    [[nodiscard]] bool raise_longs(const char* name,
                                   const std::vector<long>& numbers) {
        std::vector<VARIANT> arguments;
        for (const long number : numbers) {
            VARIANT argument;
            VariantInit(&argument);
            argument.vt = VT_I4;
            argument.lVal = number;
            arguments.push_back(argument);
        }
        return raise(name, arguments);
    }

    Engine engine_{*this};
    Raiser raiser_;
    HWND window_{nullptr};
};

class WinsockBehaviour final : public wfc::com::Behaviour {
public:
    ~WinsockBehaviour() override { core_->detach(); }

    void attach(WinsockCore::Raiser raiser) override {
        core_->attach(std::move(raiser));
    }

    HRESULT put(const std::string& member, const Index&, const VARIANT& value,
                long* error, std::vector<std::string>*) override {
        Engine& engine = core_->engine();
        Variant converted;
        if (member == "remotehost" || member == "_remotehost") {
            return converted.convert(value, VT_BSTR)
                       ? done(engine.set_remote_host(
                                  ansi_text(converted.get().bstrVal)),
                              error)
                       : failed(13, error);
        }
        if (member != "protocol" && member != "localport" &&
            member != "remoteport") {
            return S_FALSE;
        }
        if (!converted.convert(value, VT_I4)) {
            return failed(13, error);
        }
        const long number = converted.get().lVal;
        return done(member == "protocol"    ? engine.set_protocol(number)
                    : member == "localport" ? engine.set_local_port(number)
                                            : engine.set_remote_port(number),
                    error);
    }

    HRESULT get(const std::string& member, const Index&, VARIANT* result,
                long* error) override {
        const Properties& own = core_->engine().properties();
        const auto number = [&](const long value) {
            result->vt = VT_I4;
            result->lVal = value;
            return S_OK;
        };
        const auto text = [&](const std::string& value) {
            result->bstrVal = wide_text(value);
            if (result->bstrVal == nullptr) {
                return failed(7, error);  // out of memory
            }
            result->vt = VT_BSTR;
            return S_OK;
        };
        if (member == "protocol") {
            return number(own.protocol);
        }
        if (member == "localport") {
            return number(own.local_port);
        }
        if (member == "remoteport") {
            return number(own.remote_port);
        }
        if (member == "sockethandle") {
            return number(own.handle);
        }
        if (member == "bytesreceived") {
            return number(own.bytes_received);
        }
        if (member == "state") {
            result->vt = VT_I2;
            result->iVal = static_cast<SHORT>(own.state);
            return S_OK;
        }
        if (member == "remotehost" || member == "_remotehost") {
            return text(own.remote_host);
        }
        if (member == "remotehostip") {
            return text(own.remote_host_ip);
        }
        if (member == "localip") {
            return text(net::local_address());
        }
        if (member == "localhostname") {
            return text(net::host_name());
        }
        return S_FALSE;
    }

    HRESULT call(const std::string& member, const Index& arguments, VARIANT*,
                 long* error) override {
        Engine& engine = core_->engine();
        // The core outlives a call that ends the control.
        const auto held = core_;
        const UINT count = arguments.count;
        if (member == "close" || member == "listen") {
            if (count != 0) {
                return DISP_E_BADPARAMCOUNT;
            }
            if (member == "listen") {
                return done(engine.listen(), error);
            }
            engine.close();
            return S_OK;
        }
        if (member == "accept" || member == "senddata") {
            if (count != 1) {
                return DISP_E_BADPARAMCOUNT;
            }
            const VARIANT& given = arguments.arguments[0];
            if (member == "accept") {
                Variant request;
                return request.convert(given, VT_I4)
                           ? done(engine.accept(request.get().lVal), error)
                           : failed(13, error);
            }
            if (const Failure refused = engine.check_send()) {
                return done(refused, error);
            }
            const auto bytes = variant_bytes(given);
            return done(bytes.has_value() ? engine.send(*bytes)
                                          : refusal(Result::unsupported_type),
                        error);
        }
        if (member == "bind" || member == "connect") {
            return count > 2          ? DISP_E_BADPARAMCOUNT
                   : member == "bind" ? bind(argument(arguments, 0),
                                             argument(arguments, 1), error)
                                      : connect(argument(arguments, 0),
                                                argument(arguments, 1), error);
        }
        if (member == "getdata" || member == "peekdata") {
            return count < 1 || count > 3
                       ? DISP_E_BADPARAMCOUNT
                       : read(arguments, member == "peekdata", error);
        }
        return S_FALSE;
    }

private:
    static HRESULT failed(const long number, long* error) {
        *error = number;
        return E_FAIL;
    }
    static HRESULT done(const Failure& failure, long* error) {
        return failure ? failed(failure.number, error) : S_OK;
    }

    // An argument by its place in the call; null when it is left out.
    static const VARIANT* argument(const Index& all, const UINT place) {
        if (place >= all.count) {
            return nullptr;
        }
        const VARIANT* const given = &all.arguments[all.count - 1U - place];
        return given->vt == VT_ERROR && given->scode == DISP_E_PARAMNOTFOUND
                   ? nullptr
                   : given;
    }

    HRESULT bind(const VARIANT* port, const VARIANT* address, long* error) {
        Engine& engine = core_->engine();
        if (const Failure refused =
                refusal(check_closed(engine.properties().state))) {
            return done(refused, error);
        }
        Variant number;
        Variant text;
        if ((port != nullptr && !number.convert(*port, VT_I4)) ||
            (address != nullptr && !text.convert(*address, VT_BSTR))) {
            return done(refusal(Result::unsupported_type), error);
        }
        if (port != nullptr) {
            if (const Failure refused =
                    engine.set_local_port(number.get().lVal)) {
                return done(refused, error);
            }
        }
        return done(
            engine.bind(address != nullptr ? ansi_text(text.get().bstrVal)
                                           : std::string{}),
            error);
    }

    HRESULT connect(const VARIANT* host, const VARIANT* port, long* error) {
        Engine& engine = core_->engine();
        if (const Failure refused =
                refusal(check_closed(engine.properties().state))) {
            return done(refused, error);
        }
        Variant text;
        Variant number;
        if ((host != nullptr && !text.convert(*host, VT_BSTR)) ||
            (port != nullptr && !number.convert(*port, VT_I4))) {
            return done(refusal(Result::unsupported_type), error);
        }
        if (host != nullptr) {
            static_cast<void>(
                engine.set_remote_host(ansi_text(text.get().bstrVal)));
        }
        if (port != nullptr) {
            if (const Failure refused =
                    engine.set_remote_port(number.get().lVal)) {
                return done(refused, error);
            }
        }
        return done(engine.connect(), error);
    }

    // The type GetData reads: that of a declared variable, else the one the
    // call names, else that of what the Variant holds.
    static long wanted_type(const VARIANT& target, const VARIANT* named) {
        if (target.vt != (VT_BYREF | VT_VARIANT)) {
            return target.vt & ~VT_BYREF;
        }
        if (named != nullptr) {
            Variant number;
            return named->vt != VT_EMPTY && number.convert(*named, VT_I4)
                       ? number.get().lVal
                       : 0;
        }
        const VARTYPE held = target.pvarVal->vt;
        return held == VT_EMPTY ? kByteArray : held;
    }

    // Puts a value into the variable of the caller.
    static bool store(const VARIANT& target, VARIANT& value) {
        if (target.vt == (VT_BYREF | VT_VARIANT)) {
            VariantClear(target.pvarVal);
            *target.pvarVal = value;
            VariantInit(&value);
            return true;
        }
        if (target.vt == (VT_BYREF | VT_BSTR)) {
            SysFreeString(*target.pbstrVal);
            *target.pbstrVal = value.bstrVal;
            VariantInit(&value);
            return true;
        }
        if (target.vt == (VT_BYREF | VT_ARRAY | VT_UI1)) {
            // An array of fixed size has no room for other elements.
            constexpr USHORT kFixed = FADF_STATIC | FADF_FIXEDSIZE | FADF_AUTO;
            if (*target.pparray != nullptr) {
                if (((*target.pparray)->fFeatures & kFixed) != 0) {
                    return true;
                }
                if (SafeArrayDestroy(*target.pparray) != S_OK) {
                    return false;
                }
            }
            *target.pparray = value.parray;
            VariantInit(&value);
            return true;
        }
        std::memcpy(target.byref, &value.bVal,
                    static_cast<std::size_t>(type_width(value.vt)));
        return true;
    }

    HRESULT read(const Index& arguments, const bool peek, long* error) {
        Engine& engine = core_->engine();
        bool nothing = false;
        if (const Failure refused = engine.check_receive(nothing)) {
            return done(refused, error);
        }
        if (nothing) {
            return S_OK;
        }
        const VARIANT* const target = argument(arguments, 0);
        if (target == nullptr || (target->vt & VT_BYREF) == 0) {
            return failed(13, error);  // there is no variable to fill
        }
        const long type = wanted_type(*target, argument(arguments, 1));
        if (!type_travels(type)) {
            return done(refusal(Result::unsupported_type), error);
        }
        Variant most;
        const VARIANT* const limit = argument(arguments, 2);
        // What is no number does not limit anything.
        const bool limited = limit != nullptr && most.convert(*limit, VT_R8);
        std::string bytes;
        const Failure failure =
            engine.receive(static_cast<std::size_t>(type_width(type)),
                           limited ? &most.get().dblVal : nullptr, peek, bytes);
        if (failure.number == kBadArgument) {
            return done(failure, error);
        }
        Variant value;
        if (!bytes_variant(bytes, type, value.get()) ||
            !store(*target, value.get())) {
            return failed(7, error);
        }
        return done(failure, error);
    }

    std::shared_ptr<WinsockCore> core_ = std::make_shared<WinsockCore>();
};

}  // namespace wfc::mswinsck

#endif  // WFC_MSWINSCK_COM_WINSOCK_HPP
