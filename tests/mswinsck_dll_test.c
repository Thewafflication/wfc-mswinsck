/* Black-box check of mswinsck.ocx: exports, version resource and the
 * registration round trip (see dll_check.h). Run by CTest with the DLL,
 * the version and the target as arguments. */
#include "dll_check.h"

static const struct wfc_check_class kClasses[] = {
    {L"WFC.MSWinsockLib.Winsock", L"{321E9CDB-8E15-5447-9E85-37085D23CD1E}",
     L"MSWinsock.Winsock.1", L"{248DD896-BB45-11CF-9ABC-0080C7E7B78D}"},
};

static void check_host_alias(const wchar_t* path) {
    typedef HRESULT(__stdcall * get_class_object)(REFCLSID, REFIID, void**);
    static const DISPID ids[] = {DISPID_VALUE, 10};
    static const wchar_t* const hosts[] = {L"localhost", L"127.0.0.1"};
    HMODULE dll = LoadLibraryW(path);
    CLSID clsid;
    IClassFactory* factory = NULL;
    IDispatch* control = NULL;
    get_class_object get;
    VARIANT arg;
    VARIANT result;
    DISPID named = DISPID_PROPERTYPUT;
    DISPPARAMS put = {&arg, &named, 1, 1};
    DISPPARAMS none = {NULL, NULL, 0, 0};
    size_t i;
    if (dll == NULL) {
        wfc_check_fail("cannot load", path);
    }
    get = (get_class_object)(void*)GetProcAddress(dll, "DllGetClassObject");
    if (get == NULL ||
        CLSIDFromString((LPOLESTR)kClasses[0].clsid, &clsid) != S_OK ||
        get(&clsid, &IID_IClassFactory, (void**)&factory) != S_OK ||
        factory->lpVtbl->CreateInstance(factory, NULL, &IID_IDispatch,
                                        (void**)&control) != S_OK) {
        wfc_check_fail("cannot create Winsock", path);
    }
    VariantInit(&result);
    if (control->lpVtbl->Invoke(control, ids[0], &IID_NULL, 0,
                                DISPATCH_PROPERTYGET, &none, &result,
                                NULL, NULL) != S_OK ||
        result.vt != VT_BSTR || SysStringLen(result.bstrVal) != 0) {
        wfc_check_fail("default RemoteHost was not an empty String", path);
    }
    VariantClear(&result);
    for (i = 0; i < 2; ++i) {
        VariantInit(&arg);
        arg.vt = VT_BSTR;
        arg.bstrVal = SysAllocString(hosts[i]);
        if (arg.bstrVal == NULL) {
            wfc_check_fail("cannot allocate the test host name for", path);
        }
        if (control->lpVtbl->Invoke(control, ids[i], &IID_NULL, 0,
                                    DISPATCH_PROPERTYPUT, &put, NULL, NULL,
                                    NULL) != S_OK) {
            wfc_check_fail("cannot set the host of", path);
        }
        VariantClear(&arg);
        if (control->lpVtbl->Invoke(control, ids[1U - i], &IID_NULL, 0,
                                    DISPATCH_PROPERTYGET, &none, &result,
                                    NULL, NULL) != S_OK ||
            result.vt != VT_BSTR || result.bstrVal == NULL ||
            wcscmp(result.bstrVal, hosts[i]) != 0) {
            wfc_check_fail("RemoteHost and its default alias differ in", path);
        }
        VariantClear(&result);
    }
    control->lpVtbl->Release(control);
    factory->lpVtbl->Release(factory);
    FreeLibrary(dll);
}

int main(int argc, char** argv) {
    int checked = wfc_check_dll(argc, argv, L"mswinsck", kClasses,
                                sizeof(kClasses) / sizeof(kClasses[0]));
    if (checked != 0) {
        return checked;
    }
    const wchar_t* path = wfc_check_widen(argv[1]);
    checked = wfc_check_create(path, kClasses[0].clsid, L"LocalPort", L"Close");
    if (checked != 0) {
        return checked;
    }
    check_host_alias(path);
    return 0;
}
