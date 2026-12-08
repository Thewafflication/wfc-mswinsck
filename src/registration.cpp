// Registration of the Winsock library with Windows: the entry points
// regsvr32 calls. The work is in wfc/ocx/registration.hpp. Internal to the WFC
// libraries.
//
// The class table lists the controls of the library: WFC's own ProgIDs and
// class ids, and the Microsoft ones used when WFC_REGISTER_MICROSOFT_IDS=1.
// DllGetClassObject gives the class factory of a class
// (wfc/ocx/class_factory.hpp): its objects are late-bound controls built from
// the member table, without the WFC evaluator.

#include <wfc/mswinsck/mswinsck.hpp>
#include <wfc/ocx/class_factory.hpp>
#include <wfc/ocx/registration.hpp>
#include "registration_info.hpp"

#include <iterator>
#include <memory>

namespace {

const wfc::registration::Library kLibrary{L"mswinsck", L"" WFC_LIB_VERSION,
                                          L"" WFC_LIB_TARGET};

const wfc::registration::ComClass kClasses[] = {
    {L"Winsock", L"{321E9CDB-8E15-5447-9E85-37085D23CD1E}",
     L"WFC.MSWinsockLib.Winsock", L"{248DD896-BB45-11CF-9ABC-0080C7E7B78D}",
     L"MSWinsock.Winsock.1"},
};

// Both dispatch IDs describe the same host. Keep a BSTR per COM object
// so a caller using the default member observes writes through RemoteHost.
class WinsockBehaviour final : public wfc::com::Behaviour {
public:
    ~WinsockBehaviour() override { SysFreeString(remote_host_); }

    HRESULT put(const std::string& member, const Index&, const VARIANT& value,
                long* error, std::vector<std::string>*) override {
        long* const setting = number_property(member);
        if (setting == nullptr && member != "remotehost" &&
            member != "_remotehost") {
            return S_FALSE;
        }
        VARIANT converted{};
        const HRESULT copied =
            VariantCopyInd(&converted, const_cast<VARIANT*>(&value));
        HRESULT hr = copied;
        if (SUCCEEDED(copied)) {
            const VARTYPE target =
                static_cast<VARTYPE>(setting == nullptr ? VT_BSTR : VT_I4);
            hr = VariantChangeType(&converted, &converted, 0, target);
        }
        if (FAILED(hr)) {
            VariantClear(&converted);
            *error = hr == E_OUTOFMEMORY ? 7 : 13;
            return E_FAIL;
        }
        if (setting != nullptr) {
            const long maximum = member == "protocol" ? 1 : 65535;
            if (converted.lVal < 0 || converted.lVal > maximum) {
                *error = member == "remoteport" ? 40014 : 380;
                return E_FAIL;
            }
            *setting = converted.lVal;
            return S_OK;
        }
        SysFreeString(remote_host_);
        remote_host_ = converted.bstrVal;
        return S_OK;
    }

    HRESULT get(const std::string& member, const Index&, VARIANT* result,
                long* error) override {
        if (const auto* const setting = number_property(member)) {
            result->vt = VT_I4;
            result->lVal = *setting;
            return S_OK;
        }
        if (member != "remotehost" && member != "_remotehost") {
            return S_FALSE;
        }
        BSTR copy = SysAllocStringLen(remote_host_, SysStringLen(remote_host_));
        if (copy == nullptr) {
            *error = 7;  // Out of memory.
            return E_FAIL;
        }
        result->vt = VT_BSTR;
        result->bstrVal = copy;
        return S_OK;
    }

private:
    long* number_property(const std::string& name) {
        if (name == "protocol") {
            return &protocol_;
        }
        if (name == "remoteport") {
            return &remote_port_;
        }
        if (name == "localport") {
            return &local_port_;
        }
        return nullptr;
    }

    BSTR remote_host_ = nullptr;
    long protocol_ = 0;
    long remote_port_ = 0;
    long local_port_ = 0;
};

std::unique_ptr<wfc::com::Behaviour> make_behaviour(const char*) {
    return std::make_unique<WinsockBehaviour>();
}

HMODULE this_module() {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&this_module), &module);
    return module;
}

}  // namespace

extern "C" {

HRESULT __stdcall DllRegisterServer() {
    return wfc::registration::register_library(this_module(), kLibrary,
                                               kClasses, std::size(kClasses));
}

HRESULT __stdcall DllUnregisterServer() {
    return wfc::registration::unregister_library(
        kLibrary, kClasses, std::size(kClasses), this_module());
}

HRESULT __stdcall DllCanUnloadNow() {
    return wfc::com::can_unload();
}

HRESULT __stdcall DllGetClassObject(REFCLSID clsid, REFIID iid, void** object) {
    const auto tables = wfc::ui::mswinsck_classes();
    return wfc::com::get_class_object(clsid, iid, object, kClasses,
                                      std::size(kClasses), tables.data(),
                                      tables.size(), make_behaviour);
}

}  // extern "C"
