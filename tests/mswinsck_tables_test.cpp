// Checks the Winsock table against the MSWinsockLib 1.0 capture.

#include <wfc/mswinsck/mswinsck.hpp>

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <span>

namespace {

int failures = 0;

void expect(const bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

struct DispatchEntry {
    const char* name;
    char kind;
    long id;
};

// Expected identifiers from MSWINSCK.OCX 6.00.8169. Match by name and
// accessor kind so a change to table order does not affect the test.
constexpr DispatchEntry kMembers[] = {
    {"AboutBox", 'm', -552},   {"_RemoteHost", 'g', 0},
    {"_RemoteHost", 'l', 0},   {"RemotePort", 'g', 1},
    {"RemotePort", 'l', 1},    {"LocalPort", 'g', 2},
    {"LocalPort", 'l', 2},     {"Protocol", 'g', 3},
    {"Protocol", 'l', 3},      {"RemoteHostIP", 'g', 4},
    {"LocalHostName", 'g', 5}, {"LocalIP", 'g', 6},
    {"SocketHandle", 'g', 7},  {"State", 'g', 8},
    {"BytesReceived", 'g', 9}, {"RemoteHost", 'g', 10},
    {"RemoteHost", 'l', 10},   {"Connect", 'm', 64},
    {"Listen", 'm', 65},       {"Accept", 'm', 66},
    {"SendData", 'm', 67},     {"GetData", 'm', 68},
    {"PeekData", 'm', 69},     {"Close", 'm', 70},
    {"Bind", 'm', 71},
};
constexpr DispatchEntry kEvents[] = {
    {"DataArrival", 'm', 0},
    {"Connect", 'm', 1},
    {"ConnectionRequest", 'm', 2},
    {"SendProgress", 'm', 3},
    {"SendComplete", 'm', 4},
    {"Close", 'm', 5},
    {"Error", 'm', 6},
};

void check_dispatch(std::span<const wfc::ui::MemberRow> rows,
                    std::span<const DispatchEntry> expected) {
    expect(rows.size() == expected.size(), "dispatch entry count");
    for (const auto& entry : expected) {
        std::size_t matches = 0;
        for (const auto& row : rows) {
            if (row.name != nullptr && row.kind == entry.kind &&
                std::strcmp(row.name, entry.name) == 0) {
                expect(row.id == entry.id, entry.name);
                ++matches;
            }
        }
        expect(matches == 1U, entry.name);
    }
}

}  // namespace

int main() {
    const auto classes = wfc::ui::mswinsck_classes();
    expect(classes.size() == 1U, "the number of classes");
    if (classes.size() == 1U) {
        const auto& entry = classes.front();
        expect(std::strcmp(entry.name, "Winsock") == 0, "class name");
        check_dispatch({entry.members, entry.member_count}, kMembers);
        check_dispatch({entry.events, entry.event_count}, kEvents);
    }
    if (failures == 0) {
        std::printf("mswinsck: %zu classes\n", classes.size());
    }
    return failures == 0 ? 0 : 1;
}
