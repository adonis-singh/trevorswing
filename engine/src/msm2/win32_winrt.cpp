// WinRT activation of Windows.Gaming.Input on the MSM2 program platform (coordinator 2026-10-06: gamepads are a
// platform boundary at XInput, and the WinRT activation of Windows.Gaming.Input is answered at that boundary). Engine
// init's Windows.Gaming.Input step 0x321fe50 loads api-ms-win-core-winrt-l1-1-0.dll (Wine's apiset -> combase.dll),
// calls RoInitialize(MTA), makes the class names with WindowsCreateStringReference, gets the Gamepad statics
// (IGamepadStatics2) and the RawGameController statics (IRawGameControllerStatics) with RoGetActivationFactory,
// registers its RawGameControllerAdded / Removed handlers and starts its controller thread 0x321f690, which reads
// get_RawGameControllers (get_Size, GetAt) and IGamepadStatics2::FromGameController.
//
// combase (RoInitialize, RoGetActivationFactory, WindowsCreateStringReference, WindowsGetStringRawBuffer) follows
// Wine's dlls/combase roapi.c / string.c; the activation factories follow Wine's dlls/windows.gaming.input (main.c
// DllGetActivationFactory, gamepad.c / controller.c statics, event_handlers.c, vector.c), objects laid out as there,
// with platform thunks ("windows.gaming.input.dll!<object>.<method>") as their methods. The game controllers are the
// boundary's: Wine's provider list comes from the HID game controllers its monitor thread enumerates
// (provider.c initialize_providers), and the boundary exposes no HID game controller (its gamepads are XInput users;
// its HID devices are winebus's virtual mouse and keyboard), so RawGameControllers and Gamepads are empty and no
// Added event is raised -- as in the shipped run, whose log has no "new Windows.Gaming.Input raw-controller found"
// line. Wine's monitor thread (a message-only window and a device notification, internal to the DLL) is not made.
#include "win32.h"
#include <cstring>
#include <list>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>

namespace tse {
namespace {
template<class T> T Rd(uint64_t p) {T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
template<class T> void Wr(uint64_t p,T v) {std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
[[noreturn]] void Stop(const std::string& what) {throw std::runtime_error("MSM2 program: "+what);}
constexpr uint64_t HKLM=0x80000002;
constexpr uint32_t S_OK_=0,E_NOTIMPL_=0x80004001,E_NOINTERFACE_=0x80004002,E_POINTER_=0x80004003,
    E_INVALIDARG_=0x80070057,E_BOUNDS_=0x8000000b,REGDB_E_READREGDB_=0x80040150,REGDB_E_CLASSNOTREG_=0x80040154,
    CLASS_E_CLASSNOTAVAILABLE_=0x80040111;

struct Guid {uint32_t a;uint16_t b,c;uint8_t d[8];};
bool Is(uint64_t iid,const Guid& g) {return !std::memcmp(reinterpret_cast<const void*>(iid),&g,16);}
const Guid kIUnknown{0x00000000,0x0000,0x0000,{0xc0,0,0,0,0,0,0,0x46}};
const Guid kIInspectable{0xaf86e2e0,0xb12d,0x4c6a,{0x9c,0x5a,0xd7,0xaa,0x65,0x10,0x1e,0x90}};
const Guid kIAgileObject{0x94ea2b94,0xe9cc,0x49e0,{0xc0,0xff,0xee,0x64,0xca,0x8f,0x5b,0x90}};
const Guid kIActivationFactory{0x00000035,0x0000,0x0000,{0xc0,0,0,0,0,0,0,0x46}};
const Guid kIGamepadStatics{0x8bbce529,0xd49c,0x39e9,{0x95,0x60,0xe4,0x7d,0xde,0x96,0xb7,0xc8}};
const Guid kIGamepadStatics2{0x42676dc5,0x0856,0x47c4,{0x92,0x13,0xb3,0x95,0x50,0x4c,0x3a,0x3c}};
const Guid kIRawGameControllerStatics{0xeb8d0792,0xe95a,0x4b19,{0xaf,0xc7,0x0a,0x59,0xf8,0xbf,0x75,0x9e}};
const Guid kICustomGameControllerFactory{0x69a0ae5e,0x758e,0x4cbe,{0xac,0xe6,0x62,0x15,0x5f,0xe9,0x12,0x6f}};
// IVectorView / IIterable of RawGameController and of Gamepad (Wine's windows.gaming.input.h)
const Guid kIVectorViewRawGameController{0x779cc322,0x40c0,0x55c1,{0x8d,0xc5,0xcc,0x6e,0x3a,0xfe,0x02,0xcf}};
const Guid kIIterableRawGameController{0x8f2f08cc,0xf4f4,0x5539,{0x93,0x57,0x1f,0x07,0x33,0x4d,0x38,0x1f}};
const Guid kIVectorViewGamepad{0xeb97bb69,0x09c9,0x5a99,{0x86,0xb2,0x3e,0x36,0x08,0x52,0x84,0xd4}};
const Guid kIIterableGamepad{0x47132ba0,0x6b17,0x5cd2,{0xa8,0xbd,0xb5,0xd3,0x44,0x3c,0xcb,0x13}};

const std::string kDll="windows.gaming.input.dll!";

// The statics objects (Wine: static structs with a reference count starting at 1). gamepad_statics:
// IActivationFactory, IGamepadStatics, IGamepadStatics2, ICustomGameControllerFactory, ref; controller_statics:
// IActivationFactory, IRawGameControllerStatics, ICustomGameControllerFactory, ref.
alignas(16) uint64_t gamepadStatics[5];
alignas(16) uint64_t controllerStatics[4];
uint64_t GamepadAt() {return uint64_t(uintptr_t(gamepadStatics));}
uint64_t ControllerAt() {return uint64_t(uintptr_t(controllerStatics));}

// The method tables, by object kind; filled with thunks once.
struct Tables {
    std::vector<uint64_t> gamepadFactory,gamepadStatics,gamepadStatics2,gamepadCustom,
        controllerFactory,controllerStatics,controllerCustom,view,iterable;
};
Tables& TheTables() {static Tables t;return t;}
std::once_flag tablesOnce;
uint64_t Table(std::vector<uint64_t>& t) {return uint64_t(uintptr_t(t.data()));}
const char* kInspectable[]={"QueryInterface","AddRef","Release","GetIids","GetRuntimeClassName","GetTrustLevel"};
void Fill(Msm2Win32& w,std::vector<uint64_t>& t,const std::string& object,std::initializer_list<const char*> methods) {
    for(const char* m:kInspectable)t.push_back(w.thunk(kDll+object+"."+m));
    for(const char* m:methods)t.push_back(w.thunk(kDll+object+"."+m));
}
void Init(Msm2Win32& w) {
    std::call_once(tablesOnce,[&]{
        Tables& t=TheTables();
        Fill(w,t.gamepadFactory,"gamepad_factory",{"ActivateInstance"});
        Fill(w,t.gamepadStatics,"gamepad_statics",{"add_GamepadAdded","remove_GamepadAdded","add_GamepadRemoved",
                                                    "remove_GamepadRemoved","get_Gamepads"});
        Fill(w,t.gamepadStatics2,"gamepad_statics2",{"FromGameController"});
        Fill(w,t.gamepadCustom,"gamepad_controller_factory",{"CreateGameController","OnGameControllerAdded",
                                                              "OnGameControllerRemoved"});
        Fill(w,t.controllerFactory,"controller_factory",{"ActivateInstance"});
        Fill(w,t.controllerStatics,"controller_statics",{"add_RawGameControllerAdded","remove_RawGameControllerAdded",
            "add_RawGameControllerRemoved","remove_RawGameControllerRemoved","get_RawGameControllers","FromGameController"});
        Fill(w,t.controllerCustom,"controller_controller_factory",{"CreateGameController","OnGameControllerAdded",
                                                                    "OnGameControllerRemoved"});
        Fill(w,t.view,"vector_view",{"GetAt","get_Size","IndexOf","GetMany"});
        Fill(w,t.iterable,"iterable_view",{"First"});
        gamepadStatics[0]=Table(t.gamepadFactory);gamepadStatics[1]=Table(t.gamepadStatics);
        gamepadStatics[2]=Table(t.gamepadStatics2);gamepadStatics[3]=Table(t.gamepadCustom);gamepadStatics[4]=1;
        controllerStatics[0]=Table(t.controllerFactory);controllerStatics[1]=Table(t.controllerStatics);
        controllerStatics[2]=Table(t.controllerCustom);controllerStatics[3]=1;
    });
}

// A statics object's IInspectable over its IActivationFactory: QueryInterface by the object's interfaces (offsets
// from the object), the reference count at refAt.
struct Statics {
    uint64_t (*at)();
    uint64_t refAt;
    std::vector<std::pair<const Guid*,uint64_t>> interfaces;  // beyond IUnknown/IInspectable/IAgileObject/IActivationFactory
};
const Statics kGamepad{GamepadAt,0x20,{{&kIGamepadStatics,8},{&kIGamepadStatics2,0x10},{&kICustomGameControllerFactory,0x18}}};
const Statics kController{ControllerAt,0x18,{{&kIRawGameControllerStatics,8},{&kICustomGameControllerFactory,0x10}}};
uint32_t AddRef(const Statics& s) {return uint32_t(__atomic_add_fetch(reinterpret_cast<int32_t*>(s.at()+s.refAt),1,__ATOMIC_SEQ_CST));}
uint32_t Release(const Statics& s) {return uint32_t(__atomic_sub_fetch(reinterpret_cast<int32_t*>(s.at()+s.refAt),1,__ATOMIC_SEQ_CST));}
uint32_t QueryInterface(const Statics& s,uint64_t iid,uint64_t out) {
    if(Is(iid,kIUnknown)||Is(iid,kIInspectable)||Is(iid,kIAgileObject)||Is(iid,kIActivationFactory)) {
        Wr<uint64_t>(out,s.at());AddRef(s);return S_OK_;}
    for(const auto& [g,offset]:s.interfaces)
        if(Is(iid,*g)) {Wr<uint64_t>(out,s.at()+offset);AddRef(s);return S_OK_;}
    Wr<uint64_t>(out,0);return E_NOINTERFACE_;
}

// event_handlers.c: one token sequence for every list; a handler holds a reference while registered.
struct Handlers {
    std::mutex mutex;
    int64_t next=1;
    std::map<std::string,std::list<std::pair<int64_t,uint64_t>>> lists;
};
Handlers& TheHandlers() {static Handlers h;return h;}
uint64_t GuestAddRef(Win32Call& c,uint64_t object) {return c.win.callback(c.entryRsp,Rd<uint64_t>(Rd<uint64_t>(object)+8),{object});}
uint64_t GuestRelease(Win32Call& c,uint64_t object) {return c.win.callback(c.entryRsp,Rd<uint64_t>(Rd<uint64_t>(object)+16),{object});}
uint32_t Append(Win32Call& c,const std::string& list,uint64_t handler,uint64_t token) {
    if(!handler)return E_INVALIDARG_;
    GuestAddRef(c,handler);
    Handlers& h=TheHandlers();
    std::lock_guard<std::mutex> lock(h.mutex);
    const int64_t value=h.next++;
    Wr<int64_t>(token,value);
    h.lists[list].emplace_back(value,handler);
    return S_OK_;
}
uint32_t Remove(Win32Call& c,const std::string& list,int64_t token) {
    uint64_t handler=0;
    {
        Handlers& h=TheHandlers();
        std::lock_guard<std::mutex> lock(h.mutex);
        auto& l=h.lists[list];
        for(auto it=l.begin();it!=l.end();++it)if(it->first==token) {handler=it->second;l.erase(it);break;}
    }
    if(handler)GuestRelease(c,handler);
    return S_OK_;
}

// vector.c's vector_view of an empty vector (IVectorView at +0, IIterable at +8, the iids {vector, view, iterable,
// iterator} at +0x10, ref at +0x30, size at +0x34): what IVector::GetView returns for the boundary's controllers.
uint64_t EmptyView(const Guid& view,const Guid& iterable) {
    const uint64_t v=Win32HeapAlloc(0x40);
    std::memset(reinterpret_cast<void*>(v),0,0x40);
    Wr<uint64_t>(v,Table(TheTables().view));Wr<uint64_t>(v+8,Table(TheTables().iterable));
    Wr<uint64_t>(v+0x18,uint64_t(uintptr_t(&view)));Wr<uint64_t>(v+0x20,uint64_t(uintptr_t(&iterable)));
    Wr<int32_t>(v+0x30,1);
    return v;
}

}  // namespace

void RegisterWin32WinRT(std::map<std::string,Win32Handler>& h) {
    auto D=[&](const char* dll,const char* name,Win32Handler f) {h[std::string(dll)+"!"+name]=std::move(f);};
    // ---- combase ----
    // RoInitialize: CoInitializeEx(NULL, COINIT_MULTITHREADED) (RO_INIT_SINGLETHREADED: apartment threaded).
    D("combase.dll","RoInitialize",[](Win32Call& c){c.ret(Win32CoInitializeEx());});
    // WindowsCreateStringReference(ptr, len, header, out): the header holds {flags = reference, length, 0, 0, ptr}.
    D("combase.dll","WindowsCreateStringReference",[](Win32Call& c){
        const uint64_t ptr=c.arg(0),header=c.arg(2),out=c.arg(3);const uint32_t len=uint32_t(c.arg(1));
        if(!out||!header) {c.ret(E_INVALIDARG_);return;}
        if(ptr&&Rd<uint16_t>(ptr+2*uint64_t(len))!=0) {c.ret(E_INVALIDARG_);return;}
        if(!len) {Wr<uint64_t>(out,0);c.ret(S_OK_);return;}
        if(!ptr) {c.ret(E_POINTER_);return;}
        Wr<uint64_t>(header+0x10,ptr);Wr<uint32_t>(header+4,len);Wr<uint32_t>(header,1);
        Wr<uint64_t>(out,header);c.ret(S_OK_);});
    // WindowsGetStringRawBuffer(str, len*): a null string is the empty one.
    D("combase.dll","WindowsGetStringRawBuffer",[](Win32Call& c){
        static const uint16_t empty[1]={0};
        const uint64_t s=c.arg(0),len=c.arg(1);
        if(!s) {if(len)Wr<uint32_t>(len,0);c.ret(uint64_t(uintptr_t(empty)));return;}
        if(len)Wr<uint32_t>(len,Rd<uint32_t>(s+4));
        c.ret(Rd<uint64_t>(s+0x10));});
    // RoGetActivationFactory(classid, iid, factory*): the class's DllPath under
    // HKLM\Software\Microsoft\WindowsRuntime\ActivatableClassId, that DLL's DllGetActivationFactory, then
    // QueryInterface(iid) on the factory (and its release). Only windows.gaming.input.dll's classes are answered.
    D("combase.dll","RoGetActivationFactory",[](Win32Call& c){
        const uint64_t s=c.arg(0),iid=c.arg(1),out=c.arg(2);
        if(!iid||!out) {c.ret(E_INVALIDARG_);return;}
        std::u16string cls;
        if(s)for(uint32_t i=0,n=Rd<uint32_t>(s+4);i<n;++i)cls+=char16_t(Rd<uint16_t>(Rd<uint64_t>(s+0x10)+2*uint64_t(i)));
        const std::u16string root=u"Software\\Microsoft\\WindowsRuntime\\ActivatableClassId";
        const std::vector<std::u16string> classes=Win32RegEnumKeys(c,HKLM,root);
        if(classes.empty()) {c.ret(REGDB_E_READREGDB_);return;}
        auto lower=[](std::u16string x){for(char16_t& ch:x)if(ch>=u'A'&&ch<=u'Z')ch=char16_t(ch+32);return x;};
        bool known=false;for(const auto& k:classes)known|=lower(k)==lower(cls);
        if(!known) {c.ret(REGDB_E_CLASSNOTREG_);return;}
        uint32_t type=0;std::vector<uint8_t> data;
        if(!Win32RegQuery(c,HKLM,root+u"\\"+cls,u"DllPath",type,data)||(type!=1&&type!=2)) {c.ret(REGDB_E_READREGDB_);return;}
        std::u16string path(reinterpret_cast<const char16_t*>(data.data()),data.size()/2);
        while(!path.empty()&&path.back()==0)path.pop_back();
        if(lower(path)!=u"c:\\windows\\system32\\windows.gaming.input.dll")
            Stop("RoGetActivationFactory of a class in "+std::string(path.begin(),path.end()));
        // windows.gaming.input DllGetActivationFactory
        Init(c.win);
        const Statics* statics=nullptr;
        if(cls==u"Windows.Gaming.Input.RawGameController")statics=&kController;
        else if(cls==u"Windows.Gaming.Input.Gamepad")statics=&kGamepad;
        else if(cls==u"Windows.Gaming.Input.RacingWheel"||cls==u"Windows.Gaming.Input.Custom.GameControllerFactoryManager"||
                cls.rfind(u"Windows.Gaming.Input.ForceFeedback.",0)==0)
            Stop("RoGetActivationFactory("+std::string(cls.begin(),cls.end())+"): not answered at the gamepad boundary");
        if(!statics) {c.ret(CLASS_E_CLASSNOTAVAILABLE_);return;}
        AddRef(*statics);  // QueryInterface(IID_IActivationFactory)
        const uint32_t r=QueryInterface(*statics,iid,out);
        Release(*statics);
        c.ret(r);});

    // ---- windows.gaming.input.dll objects ----
    auto M=[&](const std::string& object,const char* method,Win32Handler f) {h[kDll+object+"."+method]=std::move(f);};
    // The statics' interfaces: IInspectable of the factory (each interface at its offset in the object).
    struct Iface {const char* object;const Statics* statics;uint64_t offset;};
    const Iface ifaces[]={{"gamepad_factory",&kGamepad,0},{"gamepad_statics",&kGamepad,8},{"gamepad_statics2",&kGamepad,0x10},
        {"gamepad_controller_factory",&kGamepad,0x18},{"controller_factory",&kController,0},
        {"controller_statics",&kController,8},{"controller_controller_factory",&kController,0x10}};
    for(const Iface& f:ifaces) {
        const Statics* s=f.statics;
        M(f.object,"QueryInterface",[s](Win32Call& c){c.ret(QueryInterface(*s,c.arg(1),c.arg(2)));});
        M(f.object,"AddRef",[s](Win32Call& c){c.ret(AddRef(*s));});
        M(f.object,"Release",[s](Win32Call& c){c.ret(Release(*s));});
        for(const char* m:{"GetIids","GetRuntimeClassName","GetTrustLevel"})M(f.object,m,[](Win32Call& c){c.ret(E_NOTIMPL_);});
    }
    for(const char* object:{"gamepad_factory","controller_factory"})
        M(object,"ActivateInstance",[](Win32Call& c){c.ret(E_NOTIMPL_);});
    // IGamepadStatics: Gamepad added / removed handlers; Gamepads (the boundary's: none).
    M("gamepad_statics","add_GamepadAdded",[](Win32Call& c){c.ret(Append(c,"gamepad_added",c.arg(1),c.arg(2)));});
    M("gamepad_statics","remove_GamepadAdded",[](Win32Call& c){c.ret(Remove(c,"gamepad_added",int64_t(c.arg(1))));});
    M("gamepad_statics","add_GamepadRemoved",[](Win32Call& c){c.ret(Append(c,"gamepad_removed",c.arg(1),c.arg(2)));});
    M("gamepad_statics","remove_GamepadRemoved",[](Win32Call& c){c.ret(Remove(c,"gamepad_removed",int64_t(c.arg(1))));});
    M("gamepad_statics","get_Gamepads",[](Win32Call& c){
        Wr<uint64_t>(c.arg(1),EmptyView(kIVectorViewGamepad,kIIterableGamepad));c.ret(S_OK_);});
    // IRawGameControllerStatics: the same for raw controllers.
    M("controller_statics","add_RawGameControllerAdded",[](Win32Call& c){c.ret(Append(c,"controller_added",c.arg(1),c.arg(2)));});
    M("controller_statics","remove_RawGameControllerAdded",[](Win32Call& c){c.ret(Remove(c,"controller_added",int64_t(c.arg(1))));});
    M("controller_statics","add_RawGameControllerRemoved",[](Win32Call& c){c.ret(Append(c,"controller_removed",c.arg(1),c.arg(2)));});
    M("controller_statics","remove_RawGameControllerRemoved",[](Win32Call& c){c.ret(Remove(c,"controller_removed",int64_t(c.arg(1))));});
    M("controller_statics","get_RawGameControllers",[](Win32Call& c){
        Wr<uint64_t>(c.arg(1),EmptyView(kIVectorViewRawGameController,kIIterableRawGameController));c.ret(S_OK_);});
    // vector_view of the empty vectors
    M("vector_view","QueryInterface",[](Win32Call& c){
        const uint64_t v=c.arg(0),iid=c.arg(1),out=c.arg(2);
        const Guid& view=*reinterpret_cast<const Guid*>(Rd<uint64_t>(v+0x18));
        const Guid& iterable=*reinterpret_cast<const Guid*>(Rd<uint64_t>(v+0x20));
        if(Is(iid,kIUnknown)||Is(iid,kIInspectable)||Is(iid,kIAgileObject)||Is(iid,view)) {
            Wr<uint64_t>(out,v);__atomic_add_fetch(reinterpret_cast<int32_t*>(v+0x30),1,__ATOMIC_SEQ_CST);c.ret(S_OK_);return;}
        if(Is(iid,iterable)) {
            Wr<uint64_t>(out,v+8);__atomic_add_fetch(reinterpret_cast<int32_t*>(v+0x30),1,__ATOMIC_SEQ_CST);c.ret(S_OK_);return;}
        Wr<uint64_t>(out,0);c.ret(E_NOINTERFACE_);});
    M("vector_view","AddRef",[](Win32Call& c){c.ret(uint32_t(__atomic_add_fetch(reinterpret_cast<int32_t*>(c.arg(0)+0x30),1,__ATOMIC_SEQ_CST)));});
    M("vector_view","Release",[](Win32Call& c){
        const uint64_t v=c.arg(0);
        const int32_t r=__atomic_sub_fetch(reinterpret_cast<int32_t*>(v+0x30),1,__ATOMIC_SEQ_CST);
        if(!r)Win32HeapFree(v);  // no elements to release
        c.ret(uint32_t(r));});
    for(const char* m:{"GetIids","GetRuntimeClassName","GetTrustLevel"})M("vector_view",m,[](Win32Call& c){c.ret(E_NOTIMPL_);});
    // the views are empty: GetAt and GetMany are out of bounds
    M("vector_view","GetAt",[](Win32Call& c){Wr<uint64_t>(c.arg(2),0);c.ret(E_BOUNDS_);});
    M("vector_view","get_Size",[](Win32Call& c){Wr<uint32_t>(c.arg(1),Rd<uint32_t>(c.arg(0)+0x34));c.ret(S_OK_);});
    M("vector_view","IndexOf",[](Win32Call& c){Wr<uint8_t>(c.arg(3),0);Wr<uint32_t>(c.arg(2),0);c.ret(S_OK_);});
    M("vector_view","GetMany",[](Win32Call& c){c.ret(E_BOUNDS_);});
}
}  // namespace tse
