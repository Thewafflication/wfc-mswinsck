/* Black-box check of mswinsck.ocx: exports, version resource, the
 * registration round trip (see dll_check.h) and controls that talk to each
 * other without a form. Run by CTest with the DLL,
 * the version and the target as arguments. */
/* First: windows.h would bring the older winsock.h. */
#include <winsock2.h>

#include "dll_check.h"

#include <ocidl.h>

static const struct wfc_check_class kClasses[] = {
    {L"WFC.MSWinsockLib.Winsock", L"{321E9CDB-8E15-5447-9E85-37085D23CD1E}",
     L"MSWinsock.Winsock.1", L"{248DD896-BB45-11CF-9ABC-0080C7E7B78D}"},
};

static void check_network_properties(IDispatch* control, const wchar_t* path) {
    static const struct {
        DISPID id;
        LONG maximum;
        unsigned long range_error;
    } settings[] = {
        {1, 65535, 0x800a9c4eUL},
        {2, 65535, 0x800a017cUL},
        {3, 1, 0x800a017cUL},
    };
    DISPID named = DISPID_PROPERTYPUT;
    VARIANT value;
    DISPPARAMS put = {&value, &named, 1, 1};
    DISPPARAMS none = {NULL, NULL, 0, 0};
    size_t i;
    VariantInit(&value);
    for (i = 0; i < sizeof(settings) / sizeof(settings[0]); ++i) {
        EXCEPINFO error = {0};
        VARIANT result;
        const DISPID id = settings[i].id;
        VariantInit(&result);
        if (control->lpVtbl->Invoke(control, id, &IID_NULL, 0,
                                    DISPATCH_PROPERTYGET, &none, &result, NULL,
                                    NULL) != S_OK ||
            result.vt != VT_I4 || result.lVal != 0) {
            wfc_check_fail("unexpected networking property default in", path);
        }
        VariantClear(&result);
        value.vt = VT_I4;
        value.lVal = settings[i].maximum;
        if (control->lpVtbl->Invoke(control, id, &IID_NULL, 0,
                                    DISPATCH_PROPERTYPUT, &put, NULL, NULL,
                                    NULL) != S_OK) {
            wfc_check_fail("valid networking setting was refused in", path);
        }
        value.lVal++;
        if (control->lpVtbl->Invoke(control, id, &IID_NULL, 0,
                                    DISPATCH_PROPERTYPUT, &put, NULL, &error,
                                    NULL) != DISP_E_EXCEPTION ||
            (unsigned long)error.scode != settings[i].range_error) {
            wfc_check_fail("unexpected networking range error in", path);
        }
        SysFreeString(error.bstrDescription);
        SysFreeString(error.bstrSource);
        SysFreeString(error.bstrHelpFile);
        if (control->lpVtbl->Invoke(control, id, &IID_NULL, 0,
                                    DISPATCH_PROPERTYGET, &none, &result, NULL,
                                    NULL) != S_OK ||
            result.vt != VT_I4 || result.lVal != settings[i].maximum) {
            wfc_check_fail("failed write changed a networking setting in",
                           path);
        }
        VariantClear(&result);
    }
}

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
                                DISPATCH_PROPERTYGET, &none, &result, NULL,
                                NULL) != S_OK ||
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
                                    DISPATCH_PROPERTYGET, &none, &result, NULL,
                                    NULL) != S_OK ||
            result.vt != VT_BSTR || result.bstrVal == NULL ||
            wcscmp(result.bstrVal, hosts[i]) != 0) {
            wfc_check_fail("RemoteHost and its default alias differ in", path);
        }
        VariantClear(&result);
    }
    check_network_properties(control, path);
    control->lpVtbl->Release(control);
    factory->lpVtbl->Release(factory);
    FreeLibrary(dll);
}

/* A client of the events of one control. */
struct sink {
    IDispatch base; /* first: a pointer to it is the sink */
    IDispatch* control;
    IDispatch* server; /* accepts what the control is asked */
    char events[64];
    LONG error;
};

static HRESULT __stdcall sink_query(IDispatch* self, REFIID iid,
                                    void** object) {
    if (!IsEqualIID(iid, &IID_IUnknown) && !IsEqualIID(iid, &IID_IDispatch)) {
        *object = NULL;
        return E_NOINTERFACE;
    }
    *object = self;
    return S_OK;
}
static ULONG __stdcall sink_reference(IDispatch* self) {
    (void)self;
    return 1;
}
static HRESULT __stdcall sink_count(IDispatch* self, UINT* count) {
    (void)self;
    *count = 0;
    return S_OK;
}
static HRESULT __stdcall sink_info(IDispatch* self, UINT index, LCID locale,
                                   ITypeInfo** info) {
    (void)self;
    (void)index;
    (void)locale;
    *info = NULL;
    return E_NOTIMPL;
}
static HRESULT __stdcall sink_names(IDispatch* self, REFIID iid,
                                    LPOLESTR* names, UINT count, LCID locale,
                                    DISPID* ids) {
    (void)self;
    (void)iid;
    (void)names;
    (void)count;
    (void)locale;
    (void)ids;
    return E_NOTIMPL;
}

/* Calls a method; the arguments come last first. */
static BSTR told; /* the description of the last refusal */
static HRESULT call(IDispatch* control, DISPID method, VARIANT* arguments,
                    UINT count, SCODE* error) {
    DISPPARAMS parameters = {arguments, NULL, count, 0};
    EXCEPINFO exception = {0};
    const HRESULT result =
        control->lpVtbl->Invoke(control, method, &IID_NULL, 0, DISPATCH_METHOD,
                                &parameters, NULL, &exception, NULL);
    if (error != NULL) {
        *error = exception.scode;
        SysFreeString(told);
        told = SysAllocString(exception.bstrDescription);
    }
    SysFreeString(exception.bstrDescription);
    SysFreeString(exception.bstrSource);
    SysFreeString(exception.bstrHelpFile);
    return result;
}

static LONG number_of(IDispatch* control, DISPID property) {
    DISPPARAMS none = {NULL, NULL, 0, 0};
    VARIANT result;
    VariantInit(&result);
    control->lpVtbl->Invoke(control, property, &IID_NULL, 0,
                            DISPATCH_PROPERTYGET, &none, &result, NULL, NULL);
    return result.vt == VT_I2 ? result.iVal : result.lVal;
}

/* Writes down each event by its first letter; accepts a connection. */
static HRESULT __stdcall sink_invoke(IDispatch* self, DISPID id, REFIID iid,
                                     LCID locale, WORD flags,
                                     DISPPARAMS* parameters, VARIANT* result,
                                     EXCEPINFO* exception, UINT* bad) {
    static const char kLetters[] = "DCRPSXE"; /* ids 0 to 6 */
    struct sink* sink = (struct sink*)self;
    const size_t length = strlen(sink->events);
    (void)iid;
    (void)locale;
    (void)flags;
    (void)result;
    (void)exception;
    (void)bad;
    if (id >= 0 && id <= 6 && length + 1 < sizeof(sink->events)) {
        sink->events[length] = kLetters[id];
        sink->events[length + 1] = '\0';
    }
    if (id == 2 && sink->server != NULL && parameters->cArgs == 1) {
        VARIANT request = parameters->rgvarg[0];
        if (call(sink->server, 66, &request, 1, NULL) != S_OK) {
            strcpy_s(sink->events, sizeof(sink->events), "accept failed");
        }
    }
    if (id == 6 && parameters->cArgs == 7) {
        sink->error = parameters->rgvarg[6].iVal;
        if (parameters->rgvarg[5].vt != (VT_BSTR | VT_BYREF) ||
            parameters->rgvarg[0].vt != (VT_BOOL | VT_BYREF)) {
            sink->error = -1;
        }
    }
    return S_OK;
}

static IDispatchVtbl kSink = {sink_query, sink_reference, sink_reference,
                              sink_count, sink_info,      sink_names,
                              sink_invoke};

static void advise(struct sink* sink, IDispatch* control, const wchar_t* path) {
    IConnectionPointContainer* container = NULL;
    IConnectionPoint* point = NULL;
    DWORD cookie = 0;
    memset(sink, 0, sizeof(*sink));
    sink->base.lpVtbl = &kSink;
    sink->control = control;
    if (control->lpVtbl->QueryInterface(control, &IID_IConnectionPointContainer,
                                        (void**)&container) != S_OK ||
        container->lpVtbl->FindConnectionPoint(container, &IID_IDispatch,
                                               &point) != S_OK ||
        point->lpVtbl->Advise(point, (IUnknown*)&sink->base, &cookie) != S_OK) {
        wfc_check_fail("cannot advise a sink of", path);
    }
    point->lpVtbl->Release(point);
    container->lpVtbl->Release(container);
}

/* Runs the message loop until the control is in `state`. */
static int wait_state(IDispatch* control, LONG state) {
    const ULONGLONG until = GetTickCount64() + 10000;
    while (number_of(control, 8) != state) {
        MSG message;
        if (GetTickCount64() > until) {
            return 0;
        }
        while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
            DispatchMessageW(&message);
        }
        Sleep(2);
    }
    return 1;
}

static void pump_for(DWORD milliseconds) {
    const ULONGLONG until = GetTickCount64() + milliseconds;
    while (GetTickCount64() < until) {
        MSG message;
        while (PeekMessageW(&message, NULL, 0, 0, PM_REMOVE)) {
            DispatchMessageW(&message);
        }
        Sleep(2);
    }
}

/* The test must not listen on an address other computers can reach. */
static void check_loopback(IDispatch* listener, const wchar_t* path) {
    SOCKADDR_IN local = {0};
    int size = sizeof(local);
    if (getsockname((SOCKET)number_of(listener, 7), (SOCKADDR*)&local, &size) !=
            0 ||
        local.sin_addr.s_addr != htonl(INADDR_LOOPBACK)) {
        wfc_check_fail("the listener is not on the loopback address in", path);
    }
}

/* Three controls without a form or the WFC runtime: one listens, one accepts,
 * one connects and sends. */
static void check_sockets(const wchar_t* path) {
    typedef HRESULT(__stdcall * get_class_object)(REFCLSID, REFIID, void**);
    HMODULE dll = LoadLibraryW(path);
    CLSID clsid;
    IClassFactory* factory = NULL;
    IDispatch* controls[3] = {NULL, NULL, NULL};
    struct sink sinks[3];
    IDispatch* listener;
    IDispatch* server;
    IDispatch* client;
    get_class_object get;
    VARIANT arguments[3];
    VARIANT data;
    SCODE error = 0;
    LONG port;
    size_t i;
    if (dll == NULL) {
        wfc_check_fail("cannot load", path);
    }
    get = (get_class_object)(void*)GetProcAddress(dll, "DllGetClassObject");
    if (get == NULL ||
        CLSIDFromString((LPOLESTR)kClasses[0].clsid, &clsid) != S_OK ||
        get(&clsid, &IID_IClassFactory, (void**)&factory) != S_OK) {
        wfc_check_fail("cannot get the class of", path);
    }
    for (i = 0; i < 3; ++i) {
        if (factory->lpVtbl->CreateInstance(factory, NULL, &IID_IDispatch,
                                            (void**)&controls[i]) != S_OK) {
            wfc_check_fail("cannot create Winsock", path);
        }
        advise(&sinks[i], controls[i], path);
    }
    listener = controls[0];
    server = controls[1];
    client = controls[2];
    sinks[0].server = server;

    if (number_of(listener, 7) != -1 ||
        call(listener, 65, NULL, 0, NULL) != S_OK ||
        number_of(listener, 8) != 2 || number_of(listener, 7) == -1) {
        wfc_check_fail("Listen failed in", path);
    }
    port = number_of(listener, 2);
    check_loopback(listener, path);
    if (call(client, 67, NULL, 0, NULL) != DISP_E_BADPARAMCOUNT) {
        wfc_check_fail("SendData without data in", path);
    }
    /* Connect "127.0.0.1", port */
    VariantInit(&arguments[0]);
    VariantInit(&arguments[1]);
    arguments[0].vt = VT_I4;
    arguments[0].lVal = port;
    arguments[1].vt = VT_BSTR;
    arguments[1].bstrVal = SysAllocString(L"127.0.0.1");
    if (call(client, 64, arguments, 2, NULL) != S_OK ||
        number_of(client, 8) != 6 || !wait_state(client, 7) ||
        !wait_state(server, 7)) {
        wfc_check_fail("no connection between two controls of", path);
    }
    if (strcmp(sinks[0].events, "R") != 0 ||
        strcmp(sinks[2].events, "C") != 0) {
        wfc_check_fail("unexpected events of a connection in", path);
    }
    VariantClear(&arguments[1]);

    arguments[0].vt = VT_BSTR;
    arguments[0].bstrVal = SysAllocString(L"hello");
    if (call(client, 67, arguments, 1, NULL) != S_OK) {
        wfc_check_fail("SendData failed in", path);
    }
    VariantClear(&arguments[0]);
    pump_for(200);
    if (strcmp(sinks[2].events, "CPS") != 0 ||
        strcmp(sinks[1].events, "D") != 0 || number_of(server, 9) != 5) {
        wfc_check_fail("the data did not arrive in", path);
    }
    /* GetData data, vbString, 4 */
    VariantInit(&data);
    arguments[2].vt = VT_BYREF | VT_VARIANT;
    arguments[2].pvarVal = &data;
    arguments[1].vt = VT_I2;
    arguments[1].iVal = VT_BSTR;
    arguments[0].vt = VT_I4;
    arguments[0].lVal = 4;
    if (call(server, 68, arguments, 3, NULL) != S_OK || data.vt != VT_BSTR ||
        wcscmp(data.bstrVal, L"hell") != 0 || number_of(server, 9) != 1) {
        wfc_check_fail("GetData did not read the text in", path);
    }
    VariantClear(&data);
    /* GetData data: the rest as an array of bytes */
    arguments[0] = arguments[2];
    if (call(server, 68, arguments, 1, NULL) != S_OK ||
        data.vt != (VT_ARRAY | VT_UI1) ||
        data.parray->rgsabound[0].cElements != 1 ||
        *(const char*)data.parray->pvData != 'o') {
        wfc_check_fail("GetData did not read the bytes in", path);
    }
    VariantClear(&data);

    call(client, 70, NULL, 0, NULL);
    if (number_of(client, 8) != 0 || !wait_state(server, 8) ||
        strcmp(sinks[1].events, "DX") != 0 ||
        call(server, 68, arguments, 1, &error) != DISP_E_EXCEPTION ||
        (unsigned long)error != 0x800a9c46UL || told == NULL ||
        wcscmp(told,
               L"Wrong protocol or connection state for the requested "
               L"transaction or request") != 0) {
        wfc_check_fail("the end of the connection was not told in", path);
    }
    /* Nobody listens on the port any more. */
    call(listener, 70, NULL, 0, NULL);
    arguments[0].vt = VT_I4;
    arguments[0].lVal = port;
    arguments[1].vt = VT_BSTR;
    arguments[1].bstrVal = SysAllocString(L"127.0.0.1");
    if (call(client, 64, arguments, 2, NULL) != S_OK ||
        !wait_state(client, 9) || sinks[2].error != 10061 ||
        strcmp(sinks[2].events, "CPSE") != 0) {
        wfc_check_fail("a refused connection was not told in", path);
    }
    VariantClear(&arguments[1]);
    /* A control may go while it is in use. */
    call(listener, 65, NULL, 0, NULL);
    for (i = 0; i < 3; ++i) {
        controls[i]->lpVtbl->Release(controls[i]);
    }
    pump_for(50);
    factory->lpVtbl->Release(factory);
    FreeLibrary(dll);
}

int main(int argc, char** argv) {
    /* Only the loopback address: a listener on every address makes Windows ask
     * about its firewall for each new path of this program. */
    if (!SetEnvironmentVariableW(L"WFC_LAN_ADDRESS", L"127.0.0.1")) {
        fputs("cannot keep the sockets on the loopback address\n", stderr);
        return EXIT_FAILURE;
    }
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
    check_sockets(path);
    return 0;
}
