// Input of the MSM2 program platform, following Wine (ValveSoftware/wine proton_10.0: dlls/win32u input.c,
// rawinput.c; dlls/hidclass.sys pnp.c): keyboard layouts and the raw input devices. The platform's input devices are
// the ones Wine's winebus always makes: its virtual mouse (HID 845E:0001) and keyboard (845E:0002); their registry
// keys come from the user's prefix (engine/config/msm2-machine.reg) with their interfaces linked for the session.
#include "win32.h"
#include "tse/native_xinput.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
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
std::u16string Upper(std::u16string s) {for(char16_t& ch:s)if(ch>=u'a'&&ch<=u'z')ch=char16_t(ch-32);return s;}

// get_locale_kbd_layout: MAKELONG(user default LCID, the same) = en-GB 0x0809.
constexpr uint64_t kLocaleLayout=0x08090809;

struct Device {uint64_t handle;uint32_t type;std::u16string path;};
// rawinput_update_device_list: enumerate_devices(mouse class), (keyboard class), (HID class) over the registry's
// DeviceClasses keys in the server's order; a device is added when its file opens (the interface is linked for the
// session) unless a device with its rawinput handle is in the list. hidclass gives every mouse-usage collection
// handle 1 (WINE_MOUSE_HANDLE) and every keyboard-usage one 2; a collection used by mouhid / kbdhid (an interface of
// the mouse / keyboard class on the same device instance) has that usage.
std::vector<Device> Devices(Win32Call& c) {
    static const char16_t* mouse=u"{378DE44C-56EF-11D1-BC8C-00A0C91405DD}";
    static const char16_t* keyboard=u"{884B96C3-56EF-11D1-BC8C-00A0C91405DD}";
    static const char16_t* hid=u"{4D1E55B2-F16F-11CF-88CB-001111000030}";
    const std::u16string base=u"System\\CurrentControlSet\\Control\\DeviceClasses\\";
    auto instanceOf=[](const std::u16string& iface) {  // "##?#HID#VID..#inst#{class}" -> "HID#VID..#inst"
        const size_t a=4,b=iface.rfind(u'#');return Upper(iface.substr(a,b-a));};
    auto linked=[&](const std::u16string& cls,const std::u16string& iface) {
        uint32_t type;std::vector<uint8_t> data;
        return Win32RegQuery(c,HKLM,base+cls+u"\\"+iface+u"\\#\\Control",u"Linked",type,data)&&type==4&&data.size()==4&&data[0]==1;
    };
    std::map<std::u16string,uint64_t> usage;  // device instance -> its rawinput handle by mouhid/kbdhid
    for(const std::u16string& i:Win32RegEnumKeys(c,HKLM,base+mouse))usage[instanceOf(i)]=1;
    for(const std::u16string& i:Win32RegEnumKeys(c,HKLM,base+keyboard))usage[instanceOf(i)]=2;
    std::vector<Device> out;
    auto enumerate=[&](const char16_t* cls,uint32_t type) {
        for(const std::u16string& iface:Win32RegEnumKeys(c,HKLM,base+cls)) {
            for(const std::u16string& ref:Win32RegEnumKeys(c,HKLM,base+cls+u"\\"+iface)) {
                if(ref!=u"#")Stop("a device interface with reference string "+std::string(ref.begin(),ref.end()));
                if(!linked(cls,iface))continue;  // NtOpenFile fails: the device is not present
                uint32_t vt;std::vector<uint8_t> v;
                if(!Win32RegQuery(c,HKLM,base+cls+u"\\"+iface+u"\\#",u"SymbolicLink",vt,v)||vt!=1)Stop("a device interface without its symbolic link");
                std::u16string path(reinterpret_cast<const char16_t*>(v.data()),v.size()/2);
                path.resize(std::char_traits<char16_t>::length(path.c_str()));
                for(size_t k=0,n=0;k<path.size()&&n<2;++k) {if(path[k]==u'#')++n;if(path[k]>=u'a'&&path[k]<=u'z')path[k]=char16_t(path[k]-32);}
                path[1]=u'\\';
                auto u=usage.find(instanceOf(iface));
                if(u==usage.end())Stop("a HID collection that is neither a mouse nor a keyboard");
                bool dup=false;for(const Device& d:out)if(d.handle==u->second)dup=true;
                if(!dup)out.push_back(Device{u->second,type,path});
            }
        }
    };
    enumerate(mouse,0);enumerate(keyboard,1);enumerate(hid,2);  // RIM_TYPEMOUSE, RIM_TYPEKEYBOARD, RIM_TYPEHID
    return out;
}
// HID device files: the present HID class interfaces opened by their symbolic link (case-insensitive), with
// winebus's identity for Wine's virtual mouse / keyboard (VID 845E, PID 1 / 2, version 0, "The Wine Project",
// "Wine HID mouse" / "Wine HID keyboard", serial "0000").
struct HidDevice {uint16_t vid,pid,version;std::u16string manufacturer,product,serial;};
std::mutex hidMutex;
std::map<uint64_t,HidDevice> hidHandles;
std::u16string Lower(std::u16string s) {for(char16_t& ch:s)if(ch>=u'A'&&ch<=u'Z')ch=char16_t(ch+32);return s;}
// The process's raw input registrations (registered_devices: sorted by usage page then usage), as the server keeps
// them for WM_INPUT delivery.
struct Registration {uint16_t page,usage;uint32_t flags;uint64_t target;};
std::mutex registrationMutex;
std::vector<Registration> registrations;
}  // namespace

bool Win32OpenDevice(Win32Call& c,const std::u16string& path,uint64_t& handle,uint32_t& error) {
    const std::u16string want=Lower(path.substr(4));
    const std::u16string base=u"System\\CurrentControlSet\\Control\\DeviceClasses\\{4D1E55B2-F16F-11CF-88CB-001111000030}";
    for(const std::u16string& iface:Win32RegEnumKeys(c,HKLM,base)) {
        uint32_t type;std::vector<uint8_t> v;
        if(!Win32RegQuery(c,HKLM,base+u"\\"+iface+u"\\#",u"SymbolicLink",type,v)||type!=1)continue;
        std::u16string link(reinterpret_cast<const char16_t*>(v.data()),v.size()/2);
        link.resize(std::char_traits<char16_t>::length(link.c_str()));
        if(Lower(link.substr(4))!=want)continue;
        std::vector<uint8_t> l;
        if(!Win32RegQuery(c,HKLM,base+u"\\"+iface+u"\\#\\Control",u"Linked",type,l)||l.empty()||l[0]!=1)break;  // not present
        HidDevice d;
        if(want.find(u"vid_845e&pid_0001#")!=std::u16string::npos)d={0x845e,1,0,u"The Wine Project",u"Wine HID mouse",u"0000"};
        else if(want.find(u"vid_845e&pid_0002#")!=std::u16string::npos)d={0x845e,2,0,u"The Wine Project",u"Wine HID keyboard",u"0000"};
        else Stop("a present HID device other than Wine's virtual mouse and keyboard");
        Win32Objects::Object o{Win32Objects::Object::Kind::Other};o.path="hid";
        handle=c.win.objects().add(o);
        std::lock_guard<std::mutex> lock(hidMutex);hidHandles[handle]=d;
        return true;
    }
    if(want.rfind(u"hid#",0)!=0)Stop("CreateFileW of device "+std::string(path.begin(),path.end()));
    error=2;  // ERROR_FILE_NOT_FOUND: no such present device
    return false;
}

void RegisterWin32Input(std::map<std::string,Win32Handler>& h) {
    auto U=[&](const char* name,Win32Handler f) {h[std::string("user32.dll!")+name]=std::move(f);};
    // xinput1_4.dll: the platform's gamepad boundary (coordinator 2026-10-06, decision 1). XInputGetState is Wine's
    // xinput1_4 over the engine's gamepad as winebus's SDL backend reports it (tse::nativeXInputGetState, checked
    // against the installed xinput1_4.dll by native_xinput_oracle; the SDL -> XInput values by nativeXInputSDL*).
    h["xinput1_4.dll!XInputGetState"]=[](Win32Call& c){
        c.ret(nativeXInputGetState(c.win.gamepads(),uint32_t(c.arg(0)),reinterpret_cast<void*>(c.arg(1))));};
    h["xinput1_4.dll!XInputSetState"]=[](Win32Call& c){
        c.ret(nativeXInputSetState(c.win.gamepads(),uint32_t(c.arg(0)),reinterpret_cast<const void*>(c.arg(1))));};
    h["xinput1_4.dll!XInputEnable"]=[](Win32Call& c){nativeXInputEnable(c.win.gamepads(),int32_t(c.arg(0)));};
    // HidD_GetHidGuid(GUID*): GUID_DEVINTERFACE_HID {4D1E55B2-F16F-11CF-88CB-001111000030} (Wine's hid.dll).
    h["hid.dll!HidD_GetHidGuid"]=[](Win32Call& c){
        static const uint8_t guid[16]={0xb2,0x55,0x1e,0x4d,0x6f,0xf1,0xcf,0x11,0x88,0xcb,0x00,0x11,0x11,0x00,0x00,0x30};
        std::memcpy(reinterpret_cast<void*>(c.arg(0)),guid,16);};
    // HidD_GetAttributes(file, HIDD_ATTRIBUTES*): IOCTL_HID_GET_COLLECTION_INFORMATION's ids (Wine's hid.dll).
    h["hid.dll!HidD_GetAttributes"]=[](Win32Call& c){
        std::lock_guard<std::mutex> lock(hidMutex);
        auto it=hidHandles.find(c.arg(0));
        if(it==hidHandles.end())Stop("HidD_GetAttributes of a handle that is not a HID device");
        const uint64_t a=c.arg(1);
        Wr<uint32_t>(a,12);Wr<uint16_t>(a+4,it->second.vid);Wr<uint16_t>(a+6,it->second.pid);Wr<uint16_t>(a+8,it->second.version);
        c.ret(1);};
    // GetKeyboardLayout(thread): the thread's layout, the locale's until ActivateKeyboardLayout sets one.
    U("GetKeyboardLayout",[](Win32Call& c){
        if(c.arg(0)&&uint32_t(c.arg(0))!=c.win.threadId())Stop("GetKeyboardLayout of another thread");
        c.ret(kLocaleLayout);});
    // GetKeyboardLayoutNameW(name): the thread's layout id once found, else the layout's KLID: the
    // HKLM\...\Keyboard Layouts key whose id ("Layout Id" as 0xf000 | id, else the key name) is the layout's high
    // word, or the layout's own number ("%08X" of its low word when both words match).
    U("GetKeyboardLayoutNameW",[](Win32Call& c){
        static std::mutex m;static std::map<uint32_t,uint32_t> ids;  // thread -> kbd_layout_id
        const uint64_t name=c.arg(0);
        if(!name) {c.win.setLastError(998);c.ret(0);return;}
        auto write=[&](const std::string& s){for(size_t i=0;i<s.size();++i)Wr<char16_t>(name+2*i,char16_t(s[i]));Wr<char16_t>(name+2*s.size(),0);};
        char b[16];
        {std::lock_guard<std::mutex> lock(m);auto it=ids.find(c.win.threadId());
         if(it!=ids.end()) {std::snprintf(b,sizeof b,"%08X",it->second);write(b);c.ret(1);return;}}
        const uint64_t layout=kLocaleLayout;
        uint32_t id=uint32_t(layout);if((id>>16)==(id&0xffff))id&=0xffff;
        std::snprintf(b,sizeof b,"%08X",id);std::string result=b;
        const std::u16string key=u"System\\CurrentControlSet\\Control\\Keyboard Layouts";
        for(const std::u16string& klid:Win32RegEnumKeys(c,HKLM,key)) {
            uint32_t type;std::vector<uint8_t> v;uint32_t kid;
            const std::string k(klid.begin(),klid.end());
            if(Win32RegQuery(c,HKLM,key+u"\\"+klid,u"Layout Id",type,v)&&type==1) {
                std::string t;for(size_t i=0;i+1<v.size()&&v[i];i+=2)t+=char(v[i]);
                kid=0xf000u|(uint32_t(std::strtoul(t.c_str(),nullptr,16))&0xfffu);
            } else kid=uint32_t(std::strtoul(k.c_str(),nullptr,16));
            if(((layout>>16)&0xffff)==kid) {result=k.substr(0,8);break;}
        }
        write(result);
        std::lock_guard<std::mutex> lock(m);ids[c.win.threadId()]=uint32_t(std::strtoul(result.c_str(),nullptr,16));
        c.ret(1);});
    // RegisterRawInputDevices(devices, count, size): Wine's checks, then each registration replaces or is inserted in
    // order (RIDEV_REMOVE removes); RIDEV_DEVNOTIFY with a target posts WM_INPUT_DEVICE_CHANGE (stops).
    U("RegisterRawInputDevices",[](Win32Call& c){
        const uint64_t devices=c.arg(0);const uint32_t count=uint32_t(c.arg(1));
        if(uint32_t(c.arg(2))!=16) {c.win.setLastError(87);c.ret(0);return;}
        for(uint32_t i=0;i<count;++i) {
            const uint64_t d=devices+16*i;const uint32_t flags=Rd<uint32_t>(d+4);const uint64_t target=Rd<uint64_t>(d+8);
            if((flags&0x100)&&!target) {c.win.setLastError(87);c.ret(0);return;}  // RIDEV_INPUTSINK
            if((flags&0x1)&&target) {c.win.setLastError(87);c.ret(0);return;}     // RIDEV_REMOVE
            if(flags&~(0x1u|0x30u|0x100u|0x2000u))Stop("raw input flags "+std::to_string(flags));
        }
        std::lock_guard<std::mutex> lock(registrationMutex);
        if(registrations.empty()&&!count) {c.ret(1);return;}
        (void)Devices(c);  // rawinput_update_device_list(TRUE)
        for(uint32_t i=0;i<count;++i) {
            const uint64_t d=devices+16*i;
            Registration r{Rd<uint16_t>(d),Rd<uint16_t>(d+2),Rd<uint32_t>(d+4),Rd<uint64_t>(d+8)};
            size_t pos=0;
            for(;pos<registrations.size();++pos) {
                if(registrations[pos].page<r.page)continue;
                if(registrations[pos].page>r.page)break;
                if(registrations[pos].usage>=r.usage)break;
            }
            const bool same=pos<registrations.size()&&registrations[pos].page==r.page&&registrations[pos].usage==r.usage;
            if(r.flags&0x1) {if(same)registrations.erase(registrations.begin()+long(pos));}
            else {
                if((r.flags&0x2000)&&r.target)Stop("RIDEV_DEVNOTIFY");
                if(same)registrations[pos]=r;else registrations.insert(registrations.begin()+long(pos),r);
            }
        }
        c.ret(1);});
    // GetRawInputDeviceList(list, count*, size)
    U("GetRawInputDeviceList",[](Win32Call& c){
        const uint64_t list=c.arg(0),countPtr=c.arg(1);
        if(uint32_t(c.arg(2))!=16) {c.win.setLastError(87);c.ret(0xffffffffu);return;}
        if(!countPtr) {c.win.setLastError(998);c.ret(0xffffffffu);return;}  // ERROR_NOACCESS
        const std::vector<Device> devices=Devices(c);
        const uint32_t have=Rd<uint32_t>(countPtr);uint32_t count=0;
        for(const Device& d:devices) {
            if(have<++count||!list)continue;
            Wr<uint64_t>(list+16*(count-1),d.handle);Wr<uint32_t>(list+16*(count-1)+8,d.type);
        }
        if(!list) {Wr<uint32_t>(countPtr,count);c.ret(0);return;}
        if(have<count) {c.win.setLastError(122);Wr<uint32_t>(countPtr,count);c.ret(0xffffffffu);return;}
        c.ret(count);});
    // GetRawInputDeviceInfoW(handle, command, data, size*): RIDI_DEVICENAME, RIDI_DEVICEINFO (Wine's fixed mouse
    // {1, 5 buttons, 0, no horizontal wheel} and keyboard {0, 0, 1, 12, 3, 101} infos), RIDI_PREPARSEDDATA (none for
    // a mouse or keyboard).
    U("GetRawInputDeviceInfoW",[](Win32Call& c){
        const uint64_t handle=c.arg(0),data=c.arg(2),sizePtr=c.arg(3);const uint32_t command=uint32_t(c.arg(1));
        if(!sizePtr) {c.win.setLastError(998);c.ret(0xffffffffu);return;}
        if(command!=0x20000007&&command!=0x2000000b&&command!=0x20000005) {c.win.setLastError(87);c.ret(0xffffffffu);return;}
        const Device* device=nullptr;
        const std::vector<Device> devices=Devices(c);
        for(const Device& d:devices)if(d.handle==handle)device=&d;
        if(!device) {c.win.setLastError(6);c.ret(0xffffffffu);return;}  // ERROR_INVALID_HANDLE
        const uint32_t dataLen=Rd<uint32_t>(sizePtr);uint32_t len=dataLen;
        switch(command) {
        case 0x20000007:  // RIDI_DEVICENAME (characters)
            if(device->path.rfind(u"\\\\?\\HID#VID_28DE&PID_11FF&IG_",0)==0)Stop("a Steam Input device name");
            len=uint32_t(device->path.size()+1);
            if(len<=dataLen&&data) {std::memcpy(reinterpret_cast<void*>(data),device->path.data(),2*device->path.size());Wr<char16_t>(data+2*device->path.size(),0);}
            Wr<uint32_t>(sizePtr,len);break;
        case 0x2000000b: {  // RIDI_DEVICEINFO
            uint32_t info[8]={32,device->type,0,0,0,0,0,0};
            if(device->type==0) {info[2]=1;info[3]=5;info[4]=0;info[5]=0;}
            else if(device->type==1) {info[2]=0;info[3]=0;info[4]=1;info[5]=12;info[6]=3;info[7]=101;}
            else Stop("RIDI_DEVICEINFO of a HID device");
            len=32;
            if(len<=dataLen&&data)std::memcpy(reinterpret_cast<void*>(data),info,32);
            Wr<uint32_t>(sizePtr,len);break;}
        case 0x20000005:  // RIDI_PREPARSEDDATA
            if(device->type==2)Stop("RIDI_PREPARSEDDATA of a HID device");
            len=0;Wr<uint32_t>(sizePtr,0);break;
        }
        if(!data) {c.ret(0);return;}
        if(dataLen<len) {c.win.setLastError(122);c.ret(0xffffffffu);return;}
        c.ret(Rd<uint32_t>(sizePtr));});
}
}  // namespace tse
