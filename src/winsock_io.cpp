#include <wfc/mswinsck/winsock_io.hpp>

#if defined(_WIN32) && !defined(WFC_WINELIB)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
// inet_addr reads the short forms of an address (127.1), as the control does.
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#include <winsock2.h>
#include <ws2tcpip.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <mutex>
#include <sstream>
#endif

namespace wfc::net {

#if defined(_WIN32) && !defined(WFC_WINELIB)

namespace {

void ensure_started() {
    static std::once_flag once;
    std::call_once(once, [] {
        WSADATA data{};
        static_cast<void>(WSAStartup(MAKEWORD(2, 2), &data));
    });
}

// A virtual LAN for running several WFC programs on one machine: when
// WFC_LAN_ADDRESS is set (say 127.0.0.2), this program is the host with that
// loopback address -- it binds there, reports it as its LocalIP -- and a
// broadcast goes to every address in WFC_LAN_PEERS (comma separated), so
// programs that look for each other with broadcasts find one another.
[[nodiscard]] std::string environment(const char* name) {
    char text[512] = {};
    const DWORD length = GetEnvironmentVariableA(name, text, sizeof(text));
    return length > 0 && length < sizeof(text) ? std::string(text)
                                               : std::string();
}

// WFC_NET_TRACE=1 reports every datagram on standard error, for diagnosing
// programs that talk to each other.
void trace(const char* what, const std::string& peer, int port,
           const std::string& data) {
    static const bool enabled = !environment("WFC_NET_TRACE").empty();
    if (!enabled) {
        return;
    }
    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
                         std::chrono::system_clock::now().time_since_epoch())
                         .count();
    std::fprintf(stderr, "[net %lld %s] %s %s:%d '%s'\n",
                 static_cast<long long>(now % 1000000),
                 environment("WFC_LAN_ADDRESS").c_str(), what, peer.c_str(),
                 port, data.substr(0, 40).c_str());
}

[[nodiscard]] bool is_broadcast(const std::string& host) {
    return host == "255.255.255.255";
}

[[nodiscard]] SOCKET native(const Handle handle) {
    return static_cast<SOCKET>(handle);
}

[[nodiscard]] bool would_block(const int error) {
    return error == WSAEWOULDBLOCK || error == WSAEINPROGRESS ||
           error == WSAEALREADY;
}

// A dotted address, also with fewer than four numbers ("127.1", "5").
[[nodiscard]] bool numeric(const std::string& host, in_addr& address) {
    if (host.empty() || host.front() < '0' || host.front() > '9') {
        return false;
    }
    address.s_addr = inet_addr(host.c_str());
    return address.s_addr != INADDR_NONE || is_broadcast(host);
}

// An IPv4 address for `host` (a name or dotted address).
[[nodiscard]] bool resolve(const std::string& host, const int port,
                           sockaddr_in& address, int& error) {
    if (port < 0 || port > 65535) {
        error = WSAEINVAL;
        return false;
    }
    ensure_started();
    std::memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<u_short>(port));
    if (host.empty()) {
        address.sin_addr.s_addr = htonl(INADDR_ANY);
        return true;
    }
    if (numeric(host, address.sin_addr)) {
        return true;
    }
    addrinfo hints{};
    hints.ai_family = AF_INET;
    addrinfo* found = nullptr;
    const int status = getaddrinfo(host.c_str(), nullptr, &hints, &found);
    if (status != 0 || found == nullptr) {
        error = status != 0 ? status : WSAHOST_NOT_FOUND;
        return false;
    }
    address.sin_addr = reinterpret_cast<sockaddr_in*>(found->ai_addr)->sin_addr;
    freeaddrinfo(found);
    return true;
}

[[nodiscard]] std::string dotted(const in_addr& address) {
    char text[INET_ADDRSTRLEN] = {};
    InetNtopA(AF_INET, const_cast<in_addr*>(&address), text, sizeof(text));
    return text;
}

// Windows 7 and Vista search only while the caller waits, and have no way to
// end a search: the functions for that come from Windows 8. (As imports they
// would keep the program from starting there.)
struct SearchFunctions {
    decltype(&GetAddrInfoExCancel) cancel{};
    decltype(&GetAddrInfoExOverlappedResult) result{};

    [[nodiscard]] static const SearchFunctions& get() {
        static const SearchFunctions functions = [] {
            SearchFunctions found;
            const HMODULE module = GetModuleHandleW(L"ws2_32.dll");
            if (module != nullptr) {
                found.cancel = reinterpret_cast<decltype(found.cancel)>(
                    reinterpret_cast<void*>(
                        GetProcAddress(module, "GetAddrInfoExCancel")));
                found.result = reinterpret_cast<decltype(found.result)>(
                    reinterpret_cast<void*>(GetProcAddress(
                        module, "GetAddrInfoExOverlappedResult")));
            }
            return found;
        }();
        return functions;
    }
    [[nodiscard]] bool present() const {
        return cancel != nullptr && result != nullptr;
    }
};

// A search in a thread of its own, for Windows 7 and Vista. Nobody waits for
// the thread when the search is given up: what it writes to is its own as well.
class ThreadLookup final : public Lookup {
public:
    ThreadLookup() = default;
    ThreadLookup(const ThreadLookup&) = delete;
    ThreadLookup& operator=(const ThreadLookup&) = delete;
    ~ThreadLookup() override {
        if (thread_ != nullptr) {
            CloseHandle(thread_);
        }
    }

    [[nodiscard]] bool start(const std::string& host, int& error) {
        ensure_started();
        auto work = std::make_unique<Work>();
        work->search = search_;
        search_->host = host;
        // The code of the thread stays loaded as long as it runs, also when
        // this library is a DLL that its program lets go.
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                               reinterpret_cast<LPCWSTR>(&run),
                               &work->module) == 0) {
            error = WSAENOBUFS;
            return false;
        }
        thread_ = CreateThread(nullptr, 0, &run, work.get(), 0, nullptr);
        if (thread_ == nullptr) {
            FreeLibrary(work->module);
            error = WSAENOBUFS;
            return false;
        }
        static_cast<void>(work.release());
        return true;
    }

    [[nodiscard]] Progress status(std::string& address, int& error) override {
        if (!search_->done.load()) {
            return Progress::Pending;
        }
        if (search_->error != 0) {
            error = search_->error;
            return Progress::Failed;
        }
        address = dotted(search_->address.sin_addr);
        return Progress::Done;
    }

private:
    struct Search {
        std::string host;
        sockaddr_in address{};
        int error{};
        std::atomic<bool> done{};
    };
    struct Work {
        std::shared_ptr<Search> search;
        HMODULE module{};
    };

    static DWORD WINAPI run(void* parameter) {
        HMODULE module = nullptr;
        {
            const std::unique_ptr<Work> work(static_cast<Work*>(parameter));
            module = work->module;
            auto& search = *work->search;
            if (!resolve(search.host, 0, search.address, search.error) &&
                search.error == 0) {
                search.error = WSAHOST_NOT_FOUND;
            }
            search.done.store(true);
        }
        FreeLibraryAndExitThread(module, 0);
    }

    std::shared_ptr<Search> search_ = std::make_shared<Search>();
    HANDLE thread_{};
};

class SystemLookup final : public Lookup {
public:
    SystemLookup() = default;
    SystemLookup(const SystemLookup&) = delete;
    SystemLookup& operator=(const SystemLookup&) = delete;
    ~SystemLookup() override {
        if (running_) {
            // The system writes to this object until the event is set.
            SearchFunctions::get().cancel(&cancel_);
            WaitForSingleObject(overlapped_.hEvent, INFINITE);
        }
        if (found_ != nullptr) {
            FreeAddrInfoExW(found_);
        }
        if (overlapped_.hEvent != nullptr) {
            CloseHandle(overlapped_.hEvent);
        }
    }

    [[nodiscard]] bool start(const std::string& host, int& error) {
        ensure_started();
        const int length = MultiByteToWideChar(
            CP_ACP, 0, host.c_str(), static_cast<int>(host.size()), nullptr, 0);
        name_.resize(static_cast<std::size_t>(std::max(length, 0)));
        MultiByteToWideChar(CP_ACP, 0, host.c_str(),
                            static_cast<int>(host.size()), name_.data(),
                            length);
        overlapped_.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (overlapped_.hEvent == nullptr) {
            error = WSAENOBUFS;
            return false;
        }
        ADDRINFOEXW hints{};
        hints.ai_family = AF_INET;
        result_ =
            GetAddrInfoExW(name_.c_str(), nullptr, NS_ALL, nullptr, &hints,
                           &found_, nullptr, &overlapped_, nullptr, &cancel_);
        running_ = result_ == WSA_IO_PENDING;
        return true;  // a failure is told by status()
    }

    [[nodiscard]] Progress status(std::string& address, int& error) override {
        if (running_) {
            if (WaitForSingleObject(overlapped_.hEvent, 0) != WAIT_OBJECT_0) {
                return Progress::Pending;
            }
            running_ = false;
            result_ = SearchFunctions::get().result(&overlapped_);
        }
        if (result_ != 0 || found_ == nullptr) {
            error = result_ != 0 ? result_ : WSAHOST_NOT_FOUND;
            return Progress::Failed;
        }
        address =
            dotted(reinterpret_cast<sockaddr_in*>(found_->ai_addr)->sin_addr);
        return Progress::Done;
    }

private:
    std::wstring name_;
    OVERLAPPED overlapped_{};
    HANDLE cancel_{};
    ADDRINFOEXW* found_{};
    int result_{};
    bool running_{};
};

}  // namespace

bool is_name(const std::string& host) {
    in_addr address{};
    return !host.empty() && !numeric(host, address);
}

bool is_lookup_error(const int error) {
    return error >= WSAHOST_NOT_FOUND && error <= WSANO_DATA;
}

std::unique_ptr<Lookup> look_up(const std::string& host, int& error) {
    // (WFC_NET_THREAD_LOOKUP=1 searches as on Windows 7, for the tests.)
    if (!SearchFunctions::get().present() ||
        !environment("WFC_NET_THREAD_LOOKUP").empty()) {
        auto lookup = std::make_unique<ThreadLookup>();
        if (!lookup->start(host, error)) {
            return nullptr;
        }
        return lookup;
    }
    auto lookup = std::make_unique<SystemLookup>();
    if (!lookup->start(host, error)) {
        return nullptr;
    }
    return lookup;
}

Handle open(const bool udp, int& error) {
    ensure_started();
    const SOCKET created = socket(AF_INET, udp ? SOCK_DGRAM : SOCK_STREAM,
                                  udp ? IPPROTO_UDP : IPPROTO_TCP);
    if (created == INVALID_SOCKET) {
        error = WSAGetLastError();
        return kInvalid;
    }
    u_long on = 1;
    ioctlsocket(created, FIONBIO, &on);
    if (udp) {
        // Datagram sockets may send to a broadcast address, as Winsock's do.
        BOOL broadcast = TRUE;
        setsockopt(created, SOL_SOCKET, SO_BROADCAST,
                   reinterpret_cast<const char*>(&broadcast),
                   sizeof(broadcast));
    }
    return static_cast<Handle>(created);
}

void close(const Handle handle) {
    if (handle != kInvalid) {
        closesocket(native(handle));
    }
}

bool bind(const Handle handle, const std::string& address, const int port,
          int& error) {
    sockaddr_in local{};
    const std::string lan = environment("WFC_LAN_ADDRESS");
    if (!resolve(address.empty() ? lan : address, port, local, error)) {
        return false;
    }
    if (::bind(native(handle), reinterpret_cast<sockaddr*>(&local),
               sizeof(local)) == SOCKET_ERROR) {
        error = WSAGetLastError();
        return false;
    }
    return true;
}

int local_port(const Handle handle) {
    sockaddr_in local{};
    int size = sizeof(local);
    if (getsockname(native(handle), reinterpret_cast<sockaddr*>(&local),
                    &size) == SOCKET_ERROR) {
        return 0;
    }
    return ntohs(local.sin_port);
}

bool listen(const Handle handle, int& error) {
    if (::listen(native(handle), SOMAXCONN) == SOCKET_ERROR) {
        error = WSAGetLastError();
        return false;
    }
    return true;
}

Handle accept(const Handle handle, int& error) {
    error = 0;
    const SOCKET accepted = ::accept(native(handle), nullptr, nullptr);
    if (accepted == INVALID_SOCKET) {
        const int code = WSAGetLastError();
        error = would_block(code) ? 0 : code;
        return kInvalid;
    }
    u_long on = 1;
    ioctlsocket(accepted, FIONBIO, &on);
    return static_cast<Handle>(accepted);
}

Progress connect(const Handle handle, const std::string& host, const int port,
                 std::string& address, int& error) {
    sockaddr_in remote{};
    if (!resolve(host, port, remote, error)) {
        return Progress::Failed;
    }
    address = dotted(remote.sin_addr);
    if (::connect(native(handle), reinterpret_cast<sockaddr*>(&remote),
                  sizeof(remote)) == SOCKET_ERROR) {
        const int code = WSAGetLastError();
        if (would_block(code)) {
            return Progress::Pending;
        }
        error = code;
        return Progress::Failed;
    }
    return Progress::Done;
}

Progress connect_status(const Handle handle, int& error) {
    fd_set writable;
    fd_set failed;
    FD_ZERO(&writable);
    FD_ZERO(&failed);
    FD_SET(native(handle), &writable);
    FD_SET(native(handle), &failed);
    timeval none{0, 0};
    const int ready = select(0, nullptr, &writable, &failed, &none);
    if (ready == SOCKET_ERROR) {
        error = WSAGetLastError();
        return Progress::Failed;
    }
    error = 0;
    if (ready == 0) {
        return Progress::Pending;
    }
    if (FD_ISSET(native(handle), &failed)) {
        int code = 0;
        int size = sizeof(code);
        if (getsockopt(native(handle), SOL_SOCKET, SO_ERROR,
                       reinterpret_cast<char*>(&code), &size) == SOCKET_ERROR) {
            error = WSAGetLastError();
            return Progress::Failed;
        }
        error = code != 0 ? code : WSAECONNREFUSED;
        return Progress::Failed;
    }
    return Progress::Done;
}

long receive(const Handle handle, std::string& data, int& error) {
    error = 0;
    char buffer[8192];
    long total = 0;
    while (static_cast<std::size_t>(total) < kPiece) {
        const int count = recv(native(handle), buffer, sizeof(buffer), 0);
        if (count > 0) {
            data.append(buffer, static_cast<std::size_t>(count));
            total += count;
            continue;
        }
        if (count == 0) {
            return total;  // closed, but the data come first
        }
        const int code = WSAGetLastError();
        if (!would_block(code)) {
            error = code;
        }
        return total > 0 ? total : -1;
    }
    return total;
}

long send(const Handle handle, const std::string& data, const std::size_t from,
          int& error) {
    std::size_t sent = from;
    while (sent < data.size()) {
        const auto length = std::min(data.size() - sent, kPiece);
        const int count = ::send(native(handle), data.data() + sent,
                                 static_cast<int>(length), 0);
        if (count == SOCKET_ERROR) {
            const int code = WSAGetLastError();
            if (would_block(code)) {
                break;  // the system says when it takes more
            }
            error = code;
            return -1;
        }
        sent += static_cast<std::size_t>(count);
    }
    return static_cast<long>(sent - from);
}

namespace {

// A window that gets the messages of the system about sockets. It is a plain
// STATIC with its own procedure: a DLL has no window class to take back.
class SystemWatcher final : public Watcher {
public:
    explicit SystemWatcher(std::function<void()> call)
        : call_(std::move(call)),
          window_(CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0,
                                  HWND_MESSAGE, nullptr, nullptr, nullptr)) {
        if (window_ != nullptr) {
            SetWindowLongPtrW(window_, GWLP_USERDATA,
                              reinterpret_cast<LONG_PTR>(this));
            SetWindowLongPtrW(window_, GWLP_WNDPROC,
                              reinterpret_cast<LONG_PTR>(&procedure));
        }
    }
    SystemWatcher(const SystemWatcher&) = delete;
    SystemWatcher& operator=(const SystemWatcher&) = delete;
    ~SystemWatcher() override {
        if (window_ != nullptr) {
            SetWindowLongPtrW(window_, GWLP_USERDATA, 0);
            DestroyWindow(window_);
        }
    }

    [[nodiscard]] bool ready() const { return window_ != nullptr; }

    void watch(const Handle handle) override {
        WSAAsyncSelect(native(handle), window_, kNews,
                       FD_READ | FD_WRITE | FD_ACCEPT | FD_CONNECT | FD_CLOSE);
    }
    void wake() override {
        if (!woken_) {
            woken_ = PostMessageW(window_, kWake, 0, 0) != 0;
        }
    }
    void timer(const bool on) override {
        if (on != timed_) {
            timed_ = on;
            if (on) {
                SetTimer(window_, 1, 15, nullptr);
            } else {
                KillTimer(window_, 1);
            }
        }
    }

private:
    static constexpr UINT kNews = WM_APP + 1;
    static constexpr UINT kWake = WM_APP + 2;

    static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wparam,
                                      LPARAM lparam) {
        auto* const self = reinterpret_cast<SystemWatcher*>(
            GetWindowLongPtrW(window, GWLP_USERDATA));
        if (self != nullptr &&
            (message == kNews || message == kWake || message == WM_TIMER)) {
            if (message == kWake) {
                self->woken_ = false;
            }
            const auto call = self->call_;  // it may end the watcher
            call();
            return 0;
        }
        return DefWindowProcW(window, message, wparam, lparam);
    }

    std::function<void()> call_;
    HWND window_;
    bool woken_{false};
    bool timed_{false};
};

}  // namespace

std::unique_ptr<Watcher> make_watcher(std::function<void()> call) {
    ensure_started();
    auto watcher = std::make_unique<SystemWatcher>(std::move(call));
    if (!watcher->ready()) {
        return nullptr;
    }
    return watcher;
}

long receive_from(const Handle handle, std::string& data, std::string& address,
                  int& port, int& error) {
    error = 0;
    char buffer[65536];
    sockaddr_in from{};
    int size = sizeof(from);
    const int count = recvfrom(native(handle), buffer, sizeof(buffer), 0,
                               reinterpret_cast<sockaddr*>(&from), &size);
    if (count == SOCKET_ERROR) {
        const int code = WSAGetLastError();
        // A reset from an earlier datagram is not an error of this one.
        error = would_block(code) || code == WSAECONNRESET ? 0 : code;
        return -1;
    }
    data.append(buffer, static_cast<std::size_t>(count));
    address = dotted(from.sin_addr);
    port = ntohs(from.sin_port);
    trace("recv", address, port, std::string(buffer, count));
    return count;
}

bool send_to(const Handle handle, const std::string& data,
             const std::string& host, const int port, int& error) {
    if (port < 0 || port > 65535) {
        error = WSAEINVAL;
        return false;
    }
    trace("send", host, port, data);
    const std::string peers = environment("WFC_LAN_PEERS");
    if (is_broadcast(host) && !peers.empty() &&
        !environment("WFC_LAN_ADDRESS").empty()) {
        // The virtual LAN: a broadcast reaches each peer (and this host).
        bool sent = false;
        std::stringstream list(peers);
        std::string peer_address;
        while (std::getline(list, peer_address, ',')) {
            sockaddr_in target{};
            if (!resolve(peer_address, port, target, error)) {
                continue;
            }
            sent = sendto(native(handle), data.data(),
                          static_cast<int>(data.size()), 0,
                          reinterpret_cast<sockaddr*>(&target),
                          sizeof(target)) != SOCKET_ERROR ||
                   sent;
        }
        if (!sent) {
            error = WSAGetLastError();
        }
        return sent;
    }
    sockaddr_in remote{};
    // An empty host is this host (on the virtual LAN: its own address).
    const std::string lan = environment("WFC_LAN_ADDRESS");
    if (!lan.empty() && !host.empty() && host.rfind("127.", 0) != 0) {
        return true;  // outside the virtual LAN: the datagram is lost
    }
    if (!resolve(host.empty() ? lan : host, port, remote, error)) {
        return false;
    }
    if (sendto(native(handle), data.data(), static_cast<int>(data.size()), 0,
               reinterpret_cast<sockaddr*>(&remote),
               sizeof(remote)) == SOCKET_ERROR) {
        error = WSAGetLastError();
        return false;
    }
    return true;
}

bool peer(const Handle handle, std::string& address, int& port) {
    sockaddr_in remote{};
    int size = sizeof(remote);
    if (getpeername(native(handle), reinterpret_cast<sockaddr*>(&remote),
                    &size) == SOCKET_ERROR) {
        return false;
    }
    address = dotted(remote.sin_addr);
    port = ntohs(remote.sin_port);
    return true;
}

std::string host_name() {
    ensure_started();
    char name[256] = {};
    return gethostname(name, sizeof(name)) == 0 ? name : "localhost";
}

std::string local_address() {
    if (const std::string lan = environment("WFC_LAN_ADDRESS"); !lan.empty()) {
        return lan;
    }
    sockaddr_in address{};
    int error = 0;
    if (resolve(host_name(), 0, address, error) &&
        address.sin_addr.s_addr != htonl(INADDR_ANY)) {
        return dotted(address.sin_addr);
    }
    return "127.0.0.1";
}

bool virtual_lan() {
    return !environment("WFC_LAN_ADDRESS").empty();
}

std::string error_text(const int error) {
    switch (error) {
        case WSAEADDRINUSE:
            return "Address in use";
        case WSAECONNREFUSED:
            return "Connection is forcefully rejected";
        case WSAEACCES:
            return "The requested address is a broadcast address, but flag is "
                   "not set";
        case WSAEADDRNOTAVAIL:
            return "Address is not available from the local machine";
        case WSAEAFNOSUPPORT:
            return "Address Family is not supported";
        case WSAECONNRESET:
            return "The connection is reset by remote side";
        case WSAECONNABORTED:
            return "Connection is aborted due to timeout or other failure";
        case WSAETIMEDOUT:
            return "Connection timed out";
        case WSAHOST_NOT_FOUND:
        case WSANO_DATA:
            return "Authoritative answer: Host not found";
        case WSAENETUNREACH:
            return "Network is unreachable";
        case WSAEFAULT:
            return "Invalid argument";
        case WSAENOTSOCK:
            return "The descriptor is not a socket";
        case WSAEMSGSIZE:
            return "The datagram is too large to fit into the buffer and is "
                   "truncated";
        default:
            break;
    }
    char text[256] = {};
    const DWORD length = FormatMessageA(
        FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr,
        static_cast<DWORD>(error), 0, text, sizeof(text), nullptr);
    std::string result(text, length);
    while (!result.empty() && (result.back() == '\r' || result.back() == '\n' ||
                               result.back() == ' ' || result.back() == '.')) {
        result.pop_back();
    }
    return result.empty() ? "Unexpected error " + std::to_string(error)
                          : result;
}

#else

bool is_name(const std::string&) {
    return false;
}
bool is_lookup_error(int) {
    return false;
}
std::unique_ptr<Lookup> look_up(const std::string&, int& error) {
    error = 10047;
    return nullptr;
}
Handle open(bool, int& error) {
    error = 10047;
    return kInvalid;
}
void close(Handle) {}
bool bind(Handle, const std::string&, int, int& error) {
    error = 10047;
    return false;
}
int local_port(Handle) {
    return 0;
}
bool listen(Handle, int& error) {
    error = 10047;
    return false;
}
Handle accept(Handle, int& error) {
    error = 10047;
    return kInvalid;
}
Progress connect(Handle, const std::string&, int, std::string&, int& error) {
    error = 10047;
    return Progress::Failed;
}
Progress connect_status(Handle, int& error) {
    error = 10047;
    return Progress::Failed;
}
long receive(Handle, std::string&, int& error) {
    error = 10047;
    return -1;
}
long send(Handle, const std::string&, std::size_t, int& error) {
    error = 10047;
    return -1;
}
std::unique_ptr<Watcher> make_watcher(std::function<void()>) {
    return nullptr;
}
long receive_from(Handle, std::string&, std::string&, int&, int& error) {
    error = 10047;
    return -1;
}
bool send_to(Handle, const std::string&, const std::string&, int, int& error) {
    error = 10047;
    return false;
}
bool peer(Handle, std::string&, int&) {
    return false;
}
std::string host_name() {
    return "localhost";
}
std::string local_address() {
    return "127.0.0.1";
}
bool virtual_lan() {
    return false;
}
std::string error_text(int) {
    return "Sockets are not available";
}

#endif

}  // namespace wfc::net
