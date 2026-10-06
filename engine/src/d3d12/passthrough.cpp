// The D3D12/DXGI passthrough (include/tse/d3d12_msabi.h): object table, IUnknown, the handwritten methods and the
// Microsoft x64 exports. The per-method code and vtables are generated (passthrough_gen.cpp).
#include "passthrough_runtime.h"

#include "tse/d3d12_msabi.h"

#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>
#include <unordered_set>

namespace tse::d3d12::pass {
namespace {

#define MSABI __attribute__((ms_abi))

struct PrivateKey {
  IUnknown* real;
  GUID guid;
  bool operator<(const PrivateKey& o) const {
    return real != o.real ? real < o.real : std::memcmp(&guid, &o.guid, sizeof guid) < 0;
  }
};
struct ForeignObject;
// An object the caller stored as private data of a real object: a passthrough object (stored as its real object) or
// one of the caller's own (stored as a ForeignObject).
struct PrivateObject {
  IUnknown* real;
  const Family* family;
  ForeignObject* foreign;
  IUnknown* app;
};
struct State {
  std::mutex mutex;
  std::map<std::pair<IUnknown*, const Family*>, Wrapper*> byReal;
  std::unordered_set<const void*> live;  // the passthrough objects
  std::map<PrivateKey, PrivateObject> privateObjects;
  std::atomic<PlatformEvents*> events{nullptr};
};
State& S() {
  static State s;
  return s;
}
const Api& Real() { return Host(); }

std::string GuidText(const GUID& g) {
  char b[64];
  std::snprintf(b, sizeof b, "{%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x}", unsigned(g.Data1), g.Data2, g.Data3, g.Data4[0],
                g.Data4[1], g.Data4[2], g.Data4[3], g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
  return b;
}

}  // namespace

void Unsupported(const std::string& what) {
  std::fprintf(stderr, "tse::d3d12 passthrough: %s\n", what.c_str());
  std::fflush(stderr);
  std::abort();
}

IUnknown* Unwrap(const void* iface) {
  if (!iface) return nullptr;
  const auto* w = static_cast<const Wrapper*>(iface);
  if (w->magic != kMagic) Unsupported("an object that was not created through the passthrough");
  return w->real;
}

void* WrapOut(void* realObject, const Family* family) {
  State& s = S();
  std::lock_guard lock(s.mutex);
  auto* real = static_cast<IUnknown*>(realObject);
  auto found = s.byReal.find({real, family});
  if (found != s.byReal.end()) {
    found->second->references += 1;
    return found->second;
  }
  auto* w = new Wrapper{kTables[family->index], real, family, kMagic, {1}};
  s.byReal[{real, family}] = w;
  s.live.insert(w);
  return w;
}

void* WrapOutIid(void* real, REFIID iid, const char* what) {
  const Family* family = FamilyOf(iid);
  if (!family) Unsupported(std::string(what) + " returning " + GuidText(iid));
  return WrapOut(real, family);
}

HRESULT QueryInterface(Wrapper* self, REFIID iid, void** out) {
  const HRESULT r = self->real->QueryInterface(iid, out);
  if (SUCCEEDED(r) && out && *out) {
    bool sameFamily = false;
    for (const IID* const* p = self->family->iids; *p; ++p) sameFamily |= **p == iid;
    if (sameFamily) {
      // The real object took a reference through the interface asked for; this object stands for it.
      *out = WrapOut(self->real, self->family);
    } else if (const Family* family = FamilyOf(iid)) {
      *out = WrapOut(*out, family);
    } else {
      Unsupported(std::string(self->family->leaf) + ".QueryInterface(" + GuidText(iid) + "): an interface the headers do not declare");
    }
  }
  return r;
}

ULONG AddRef(Wrapper* self) {
  const ULONG r = self->real->AddRef();
  self->references += 1;
  return r;
}

ULONG Release(Wrapper* self) {
  const ULONG r = self->real->Release();
  State& s = S();
  std::lock_guard lock(s.mutex);
  if (--self->references == 0) {
    s.byReal.erase({self->real, self->family});
    s.live.erase(self);
    delete self;
  }
  return r;
}

// A pipeline state stream: the subobjects one after another, each {type, value} aligned to a pointer; the root
// signature's object replaced by the real one.
namespace {
template <class T> size_t SubobjectSize() {
  struct alignas(void*) Sub {
    D3D12_PIPELINE_STATE_SUBOBJECT_TYPE type;
    T value;
  };
  return sizeof(Sub);
}
}  // namespace

HRESULT Pass_ID3D12Device2_CreatePipelineState(Wrapper* self, const D3D12_PIPELINE_STATE_STREAM_DESC* desc, REFIID riid,
                                               void** pipeline_state) {
  std::vector<unsigned char> stream;
  D3D12_PIPELINE_STATE_STREAM_DESC real{};
  if (desc) {
    const auto* base = static_cast<const unsigned char*>(desc->pPipelineStateSubobjectStream);
    stream.assign(base, base + desc->SizeInBytes);
    real = {desc->SizeInBytes, stream.data()};
    for (size_t at = 0; at < desc->SizeInBytes;) {
      const auto type = *reinterpret_cast<const D3D12_PIPELINE_STATE_SUBOBJECT_TYPE*>(base + at);
      size_t size;
      switch (type) {
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_ROOT_SIGNATURE: {
          auto* slot = reinterpret_cast<IUnknown**>(stream.data() + at + sizeof(void*));
          *slot = Unwrap(*slot);
          size = SubobjectSize<ID3D12RootSignature*>();
          break;
        }
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_VS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_HS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_GS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_CS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_AS:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_MS: size = SubobjectSize<D3D12_SHADER_BYTECODE>(); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_STREAM_OUTPUT: size = SubobjectSize<D3D12_STREAM_OUTPUT_DESC>(); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_BLEND: size = SubobjectSize<D3D12_BLEND_DESC>(); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_SAMPLE_MASK:
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_NODE_MASK: size = SubobjectSize<UINT>(); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RASTERIZER: size = SubobjectSize<D3D12_RASTERIZER_DESC>(); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL: size = SubobjectSize<D3D12_DEPTH_STENCIL_DESC>(); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_INPUT_LAYOUT: size = SubobjectSize<D3D12_INPUT_LAYOUT_DESC>(); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_IB_STRIP_CUT_VALUE: size = SubobjectSize<D3D12_INDEX_BUFFER_STRIP_CUT_VALUE>(); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_PRIMITIVE_TOPOLOGY: size = SubobjectSize<D3D12_PRIMITIVE_TOPOLOGY_TYPE>(); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_RENDER_TARGET_FORMATS: size = SubobjectSize<D3D12_RT_FORMAT_ARRAY>(); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL_FORMAT: size = SubobjectSize<DXGI_FORMAT>(); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_SAMPLE_DESC: size = SubobjectSize<DXGI_SAMPLE_DESC>(); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_CACHED_PSO: size = SubobjectSize<D3D12_CACHED_PIPELINE_STATE>(); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_FLAGS: size = SubobjectSize<D3D12_PIPELINE_STATE_FLAGS>(); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_DEPTH_STENCIL1: size = SubobjectSize<D3D12_DEPTH_STENCIL_DESC1>(); break;
        case D3D12_PIPELINE_STATE_SUBOBJECT_TYPE_VIEW_INSTANCING: size = SubobjectSize<D3D12_VIEW_INSTANCING_DESC>(); break;
        default: Unsupported("pipeline state subobject type " + std::to_string(int(type)) + " (its size is not known here)");
      }
      at += size;
    }
  }
  const HRESULT r = static_cast<ID3D12Device2*>(self->real)->CreatePipelineState(desc ? &real : nullptr, riid, pipeline_state);
  if (SUCCEEDED(r) && pipeline_state && *pipeline_state)
    *pipeline_state = WrapOutIid(*pipeline_state, riid, "ID3D12Device2::CreatePipelineState");
  return r;
}

// A state object description with its root signatures and existing collections replaced by the real objects; the
// associations' subobject pointers into the copied array.
namespace {
struct StateObjectCopy {
  std::vector<D3D12_STATE_SUBOBJECT> subobjects;
  std::deque<D3D12_GLOBAL_ROOT_SIGNATURE> roots;
  std::deque<D3D12_EXISTING_COLLECTION_DESC> collections;
  std::deque<D3D12_SUBOBJECT_TO_EXPORTS_ASSOCIATION> associations;
  D3D12_STATE_OBJECT_DESC desc{};
};
const D3D12_STATE_OBJECT_DESC* CopyStateObject(const D3D12_STATE_OBJECT_DESC* in, StateObjectCopy& c) {
  if (!in) return nullptr;
  c.desc = *in;
  if (!in->pSubobjects) return &c.desc;
  c.subobjects.assign(in->pSubobjects, in->pSubobjects + in->NumSubobjects);
  for (D3D12_STATE_SUBOBJECT& s : c.subobjects) {
    switch (s.Type) {
      case D3D12_STATE_SUBOBJECT_TYPE_GLOBAL_ROOT_SIGNATURE:
      case D3D12_STATE_SUBOBJECT_TYPE_LOCAL_ROOT_SIGNATURE: {
        // D3D12_LOCAL_ROOT_SIGNATURE has the same layout: one root signature pointer.
        D3D12_GLOBAL_ROOT_SIGNATURE r = *static_cast<const D3D12_GLOBAL_ROOT_SIGNATURE*>(s.pDesc);
        r.pGlobalRootSignature = static_cast<ID3D12RootSignature*>(Unwrap(r.pGlobalRootSignature));
        c.roots.push_back(r);
        s.pDesc = &c.roots.back();
        break;
      }
      case D3D12_STATE_SUBOBJECT_TYPE_EXISTING_COLLECTION: {
        D3D12_EXISTING_COLLECTION_DESC e = *static_cast<const D3D12_EXISTING_COLLECTION_DESC*>(s.pDesc);
        e.pExistingCollection = static_cast<ID3D12StateObject*>(Unwrap(e.pExistingCollection));
        c.collections.push_back(e);
        s.pDesc = &c.collections.back();
        break;
      }
      case D3D12_STATE_SUBOBJECT_TYPE_SUBOBJECT_TO_EXPORTS_ASSOCIATION: {
        D3D12_SUBOBJECT_TO_EXPORTS_ASSOCIATION a = *static_cast<const D3D12_SUBOBJECT_TO_EXPORTS_ASSOCIATION*>(s.pDesc);
        const ptrdiff_t index = a.pSubobjectToAssociate - in->pSubobjects;
        if (index < 0 || index >= ptrdiff_t(in->NumSubobjects))
          Unsupported("a state object association with a subobject outside its description");
        a.pSubobjectToAssociate = &c.subobjects[size_t(index)];
        c.associations.push_back(a);
        s.pDesc = &c.associations.back();
        break;
      }
      default: break;  // no objects inside
    }
  }
  c.desc.pSubobjects = c.subobjects.data();
  return &c.desc;
}
}  // namespace

HRESULT Pass_ID3D12Device5_CreateStateObject(Wrapper* self, const D3D12_STATE_OBJECT_DESC* desc, REFIID riid, void** state_object) {
  StateObjectCopy copy;
  const HRESULT r = static_cast<ID3D12Device5*>(self->real)->CreateStateObject(CopyStateObject(desc, copy), riid, state_object);
  if (SUCCEEDED(r) && state_object && *state_object) *state_object = WrapOutIid(*state_object, riid, "ID3D12Device5::CreateStateObject");
  return r;
}

HRESULT Pass_ID3D12Device7_AddToStateObject(Wrapper* self, const D3D12_STATE_OBJECT_DESC* addition,
                                            ID3D12StateObject* state_object_to_grow_from, REFIID riid, void** new_state_object) {
  StateObjectCopy copy;
  const HRESULT r = static_cast<ID3D12Device7*>(self->real)->AddToStateObject(
      CopyStateObject(addition, copy), static_cast<ID3D12StateObject*>(Unwrap(state_object_to_grow_from)), riid, new_state_object);
  if (SUCCEEDED(r) && new_state_object && *new_state_object)
    *new_state_object = WrapOutIid(*new_state_object, riid, "ID3D12Device7::AddToStateObject");
  return r;
}

// The application's message callback has the Microsoft x64 convention: the real object calls a native trampoline.
namespace {
using MsMessageFunc = void(MSABI*)(D3D12_MESSAGE_CATEGORY, D3D12_MESSAGE_SEVERITY, D3D12_MESSAGE_ID, LPCSTR, void*);
struct Callback {
  MsMessageFunc func;
  void* context;
};
void Trampoline(D3D12_MESSAGE_CATEGORY category, D3D12_MESSAGE_SEVERITY severity, D3D12_MESSAGE_ID id, LPCSTR text, void* context) {
  const auto* cb = static_cast<const Callback*>(context);
  cb->func(category, severity, id, text, cb->context);
}
}  // namespace

HRESULT Pass_ID3D12InfoQueue1_RegisterMessageCallback(Wrapper* self, D3D12MessageFunc callback_func,
                                                      D3D12_MESSAGE_CALLBACK_FLAGS callback_filter_flags, void* context,
                                                      DWORD* callback_cookie) {
  // Lives as long as the process: the real object may call it until it is unregistered.
  auto* cb = new Callback{reinterpret_cast<MsMessageFunc>(callback_func), context};
  return static_cast<ID3D12InfoQueue1*>(self->real)->RegisterMessageCallback(callback_func ? &Trampoline : nullptr,
                                                                             callback_filter_flags, cb, callback_cookie);
}

// The caller's synchronization objects ------------------------------------------------------------------------------
namespace {

PlatformEvents& Events() {
  PlatformEvents* e = S().events.load();
  if (!e) Unsupported("a synchronization object before the first export call");
  return *e;
}

// The implementation's eventfds, watched on one thread: a one-shot event sets the caller's event and is closed, a
// semaphore releases the caller's semaphore once per count.
class Watcher {
public:
  Watcher() : epoll_(epoll_create1(EPOLL_CLOEXEC)) {
    if (epoll_ < 0) Unsupported("epoll_create1 failed");
    std::thread([this] { Run(); }).detach();
  }
  void Add(int fd, void* app, bool semaphore) {
    std::lock_guard lock(mutex_);
    entries_[fd] = {app, semaphore};
    epoll_event e{};
    e.events = EPOLLIN;
    e.data.fd = fd;
    if (epoll_ctl(epoll_, EPOLL_CTL_ADD, fd, &e) != 0) Unsupported("epoll_ctl add failed");
  }
  void Remove(int fd) {
    std::lock_guard lock(mutex_);
    epoll_ctl(epoll_, EPOLL_CTL_DEL, fd, nullptr);
    entries_.erase(fd);
    close(fd);
  }

private:
  struct Entry {
    void* app;
    bool semaphore;
  };
  void Run() {
    epoll_event ready[16];
    for (;;) {
      const int n = epoll_wait(epoll_, ready, 16, -1);
      for (int i = 0; i < n; ++i) {
        const int fd = ready[i].data.fd;
        Entry entry;
        {
          std::lock_guard lock(mutex_);
          auto it = entries_.find(fd);
          if (it == entries_.end()) continue;
          entry = it->second;
        }
        uint64_t count = 0;
        if (read(fd, &count, sizeof count) != sizeof count) Unsupported("reading an eventfd failed");
        if (entry.semaphore) {
          for (uint64_t k = 0; k < count; ++k) Events().release(entry.app);
        } else {
          Remove(fd);
          Events().set(entry.app);
        }
      }
    }
  }
  int epoll_;
  std::mutex mutex_;
  std::map<int, Entry> entries_;
};
Watcher& TheWatcher() {
  static Watcher w;
  return w;
}

// A fence completion event: the implementation signals a fresh eventfd (it may do so inside the call).
template <class Call> HRESULT WithEvent(HANDLE event, Call call) {
  if (!event) return call(HANDLE(nullptr));
  const int fd = eventfd(0, EFD_CLOEXEC);
  if (fd < 0) Unsupported("eventfd failed");
  TheWatcher().Add(fd, event, false);
  const HRESULT r = call(HANDLE(intptr_t(fd)));
  if (FAILED(r)) TheWatcher().Remove(fd);
  return r;
}

}  // namespace

HRESULT Pass_ID3D12Fence_SetEventOnCompletion(Wrapper* self, UINT64 value, HANDLE event) {
  return WithEvent(event, [&](HANDLE native) { return static_cast<ID3D12Fence*>(self->real)->SetEventOnCompletion(value, native); });
}

HRESULT Pass_ID3D12Device1_SetEventOnMultipleFenceCompletion(Wrapper* self, ID3D12Fence* const* fences, const UINT64* values,
                                                             UINT fence_count, D3D12_MULTIPLE_FENCE_WAIT_FLAGS flags, HANDLE event) {
  Arena a;
  ID3D12Fence* const* real = UnwrapObjects(fences, fence_count, a);
  return WithEvent(event, [&](HANDLE native) {
    return static_cast<ID3D12Device1*>(self->real)->SetEventOnMultipleFenceCompletion(real, values, fence_count, flags, native);
  });
}

HANDLE Pass_IDXGISwapChain2_GetFrameLatencyWaitableObject(Wrapper* self) {
  const HANDLE native = static_cast<IDXGISwapChain2*>(self->real)->GetFrameLatencyWaitableObject();
  if (!native) return nullptr;
  // vkd3d-proton's semaphore has maximum DXGI_MAX_SWAP_CHAIN_BUFFERS (its CreateSemaphoreA on Windows).
  void* app = Events().createSemaphore(DXGI_MAX_SWAP_CHAIN_BUFFERS);
  TheWatcher().Add(int(intptr_t(native)), app, true);
  return app;
}

// Private data holding objects -----------------------------------------------------------------------------------------
namespace {

using MsQueryInterface = HRESULT(MSABI*)(IUnknown*, REFIID, void**);
using MsAddRef = ULONG(MSABI*)(IUnknown*);
MsQueryInterface AppQueryInterface(IUnknown* app) { return reinterpret_cast<MsQueryInterface>((*reinterpret_cast<void* const* const*>(app))[0]); }
MsAddRef AppAddRef(IUnknown* app) { return reinterpret_cast<MsAddRef>((*reinterpret_cast<void* const* const*>(app))[1]); }
MsAddRef AppRelease(IUnknown* app) { return reinterpret_cast<MsAddRef>((*reinterpret_cast<void* const* const*>(app))[2]); }

// One of the caller's objects as the implementation sees it: each of the implementation's references is one on the
// caller's object.
struct ForeignObject final : IUnknown {
  explicit ForeignObject(IUnknown* a, ULONG held) : app(a), references(held) {}
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void** out) override {
    void* got = nullptr;
    const HRESULT r = AppQueryInterface(app)(app, iid, &got);
    *out = SUCCEEDED(r) && got ? static_cast<IUnknown*>(new ForeignObject(static_cast<IUnknown*>(got), 1)) : nullptr;
    return r;
  }
  ULONG STDMETHODCALLTYPE AddRef() override {
    references += 1;
    return AppAddRef(app)(app);
  }
  ULONG STDMETHODCALLTYPE Release() override {
    const ULONG r = AppRelease(app)(app);
    if (--references == 0) delete this;
    return r;
  }
  IUnknown* app;
  std::atomic<ULONG> references;
};

template <class I> HRESULT GetPrivate(Wrapper* self, REFGUID guid, UINT* data_size, void* data) {
  const HRESULT r = static_cast<I*>(self->real)->GetPrivateData(guid, data_size, data);
  if (FAILED(r) || !data || !data_size || *data_size != sizeof(void*)) return r;
  State& s = S();
  PrivateObject o;
  {
    std::lock_guard lock(s.mutex);
    auto it = s.privateObjects.find({self->real, guid});
    if (it == s.privateObjects.end()) return r;
    o = it->second;
  }
  if (o.foreign) {
    // The implementation's new reference went to the caller's object; it is the caller's now.
    o.foreign->references -= 1;
    *static_cast<IUnknown**>(data) = o.app;
  } else {
    *static_cast<void**>(data) = WrapOut(o.real, o.family);
  }
  return r;
}

template <class I> HRESULT SetPrivate(Wrapper* self, REFGUID guid, UINT data_size, const void* data) {
  {
    State& s = S();
    std::lock_guard lock(s.mutex);
    s.privateObjects.erase({self->real, guid});
  }
  return static_cast<I*>(self->real)->SetPrivateData(guid, data_size, data);
}

template <class I> HRESULT SetPrivateInterface(Wrapper* self, REFGUID guid, const IUnknown* data) {
  State& s = S();
  bool ours;
  {
    std::lock_guard lock(s.mutex);
    s.privateObjects.erase({self->real, guid});
    ours = s.live.count(data) != 0;
  }
  if (!data) return static_cast<I*>(self->real)->SetPrivateDataInterface(guid, nullptr);
  auto* app = const_cast<IUnknown*>(data);
  if (ours) {
    const auto* w = reinterpret_cast<const Wrapper*>(data);
    const HRESULT r = static_cast<I*>(self->real)->SetPrivateDataInterface(guid, w->real);
    if (SUCCEEDED(r)) {
      std::lock_guard lock(s.mutex);
      s.privateObjects[{self->real, guid}] = {w->real, w->family, nullptr, app};
    }
    return r;
  }
  auto* foreign = new ForeignObject(app, 0);
  const HRESULT r = static_cast<I*>(self->real)->SetPrivateDataInterface(guid, foreign);
  if (foreign->references == 0) {
    delete foreign;
    return r;
  }
  std::lock_guard lock(s.mutex);
  s.privateObjects[{self->real, guid}] = {nullptr, nullptr, foreign, app};
  return r;
}

}  // namespace

HRESULT Pass_ID3D12Object_GetPrivateData(Wrapper* self, REFGUID guid, UINT* data_size, void* data) {
  return GetPrivate<ID3D12Object>(self, guid, data_size, data);
}
HRESULT Pass_ID3D12Object_SetPrivateData(Wrapper* self, REFGUID guid, UINT data_size, const void* data) {
  return SetPrivate<ID3D12Object>(self, guid, data_size, data);
}
HRESULT Pass_ID3D12Object_SetPrivateDataInterface(Wrapper* self, REFGUID guid, const IUnknown* data) {
  return SetPrivateInterface<ID3D12Object>(self, guid, data);
}
HRESULT Pass_IDXGIObject_GetPrivateData(Wrapper* self, REFGUID guid, UINT* data_size, void* data) {
  return GetPrivate<IDXGIObject>(self, guid, data_size, data);
}
HRESULT Pass_IDXGIObject_SetPrivateData(Wrapper* self, REFGUID guid, UINT data_size, const void* data) {
  return SetPrivate<IDXGIObject>(self, guid, data_size, data);
}
HRESULT Pass_IDXGIObject_SetPrivateDataInterface(Wrapper* self, REFGUID guid, const IUnknown* data) {
  return SetPrivateInterface<IDXGIObject>(self, guid, data);
}

// Exports ----------------------------------------------------------------------------------------------------------------
namespace {

HRESULT Out(HRESULT r, REFIID iid, void** out, const char* what) {
  if (SUCCEEDED(r) && out && *out) *out = WrapOutIid(*out, iid, what);
  return r;
}
HRESULT Blobs(HRESULT r, ID3DBlob** blob, ID3DBlob** error) {
  const Family* family = FamilyOf(IID_ID3D10Blob);
  if (blob && *blob) *blob = static_cast<ID3DBlob*>(WrapOut(*blob, family));
  if (error && *error) *error = static_cast<ID3DBlob*>(WrapOut(*error, family));
  return r;
}

HRESULT MSABI D3D12CreateDevice(IUnknown* a, D3D_FEATURE_LEVEL l, REFIID i, void** o) {
  return Out(Real().D3D12CreateDevice(Unwrap(a), l, i, o), i, o, "D3D12CreateDevice");
}
HRESULT MSABI D3D12GetDebugInterface(REFIID i, void** o) { return Out(Real().D3D12GetDebugInterface(i, o), i, o, "D3D12GetDebugInterface"); }
HRESULT MSABI D3D12GetInterface(REFCLSID c, REFIID i, void** o) { return Out(Real().D3D12GetInterface(c, i, o), i, o, "D3D12GetInterface"); }
HRESULT MSABI D3D12SerializeRootSignature(const D3D12_ROOT_SIGNATURE_DESC* d, D3D_ROOT_SIGNATURE_VERSION v, ID3DBlob** b, ID3DBlob** e) {
  return Blobs(Real().D3D12SerializeRootSignature(d, v, b, e), b, e);
}
HRESULT MSABI D3D12SerializeVersionedRootSignature(const D3D12_VERSIONED_ROOT_SIGNATURE_DESC* d, ID3DBlob** b, ID3DBlob** e) {
  return Blobs(Real().D3D12SerializeVersionedRootSignature(d, b, e), b, e);
}
HRESULT MSABI D3D12CreateRootSignatureDeserializer(const void* d, SIZE_T n, REFIID i, void** o) {
  return Out(Real().D3D12CreateRootSignatureDeserializer(d, n, i, o), i, o, "D3D12CreateRootSignatureDeserializer");
}
HRESULT MSABI D3D12CreateVersionedRootSignatureDeserializer(const void* d, SIZE_T n, REFIID i, void** o) {
  return Out(Real().D3D12CreateVersionedRootSignatureDeserializer(d, n, i, o), i, o, "D3D12CreateVersionedRootSignatureDeserializer");
}
HRESULT MSABI D3D12EnableExperimentalFeatures(UINT n, const IID* i, void* c, UINT* s) { return Real().D3D12EnableExperimentalFeatures(n, i, c, s); }
HRESULT MSABI CreateDXGIFactory(REFIID i, void** o) { return Out(Real().CreateDXGIFactory(i, o), i, o, "CreateDXGIFactory"); }
HRESULT MSABI CreateDXGIFactory1(REFIID i, void** o) { return Out(Real().CreateDXGIFactory1(i, o), i, o, "CreateDXGIFactory1"); }
HRESULT MSABI CreateDXGIFactory2(UINT f, REFIID i, void** o) { return Out(Real().CreateDXGIFactory2(f, i, o), i, o, "CreateDXGIFactory2"); }
HRESULT MSABI DXGIGetDebugInterface1(UINT f, REFIID i, void** o) { return Out(Real().DXGIGetDebugInterface1(f, i, o), i, o, "DXGIGetDebugInterface1"); }
HRESULT MSABI DXGIDeclareAdapterRemovalSupport() { return Real().DXGIDeclareAdapterRemovalSupport(); }

struct Export {
  const char* name;
  const void* entry;
};
const Export kExports[] = {
    {"D3D12CreateDevice", (const void*)&D3D12CreateDevice},
    {"D3D12GetDebugInterface", (const void*)&D3D12GetDebugInterface},
    {"D3D12GetInterface", (const void*)&D3D12GetInterface},
    {"D3D12SerializeRootSignature", (const void*)&D3D12SerializeRootSignature},
    {"D3D12SerializeVersionedRootSignature", (const void*)&D3D12SerializeVersionedRootSignature},
    {"D3D12CreateRootSignatureDeserializer", (const void*)&D3D12CreateRootSignatureDeserializer},
    {"D3D12CreateVersionedRootSignatureDeserializer", (const void*)&D3D12CreateVersionedRootSignatureDeserializer},
    {"D3D12EnableExperimentalFeatures", (const void*)&D3D12EnableExperimentalFeatures},
    {"CreateDXGIFactory", (const void*)&CreateDXGIFactory},
    {"CreateDXGIFactory1", (const void*)&CreateDXGIFactory1},
    {"CreateDXGIFactory2", (const void*)&CreateDXGIFactory2},
    {"DXGIGetDebugInterface1", (const void*)&DXGIGetDebugInterface1},
    {"DXGIDeclareAdapterRemovalSupport", (const void*)&DXGIDeclareAdapterRemovalSupport},
};

}  // namespace
}  // namespace tse::d3d12::pass

namespace tse::d3d12 {
const void* MsAbiPassthrough(const char* name, PlatformEvents& events) {
  PlatformEvents* expected = nullptr;
  if (!pass::S().events.compare_exchange_strong(expected, &events) && expected != &events)
    pass::Unsupported("a second caller platform");
  for (const pass::Export& e : pass::kExports)
    if (!std::strcmp(e.name, name)) return e.entry;
  return nullptr;
}
void* MsAbiUnwrap(const void* passthroughObject) { return pass::Unwrap(passthroughObject); }
}  // namespace tse::d3d12
