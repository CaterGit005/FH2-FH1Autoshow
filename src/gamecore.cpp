#include "gamecore.hpp"

#include <cstring>

namespace gcm {

char* g_base = nullptr;

namespace {
bool readable(const void* p, size_t n) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (!p || !VirtualQuery(p, &mbi, sizeof mbi) || mbi.State != MEM_COMMIT) return false;
    if (mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) return false;
    return static_cast<const char*>(p) + n <= static_cast<const char*>(mbi.BaseAddress) + mbi.RegionSize;
}

// The game's string object, built in place (game+0x1663220) and freed (game+0x16650A0).
struct GameString {
    alignas(16) unsigned char s[0x80] = {};
    explicit GameString(const char* text) {
        reinterpret_cast<void* (*)(void*, const char*, int)>(g_base + 0x1663220)(s, text, -1);
        InterlockedIncrement(reinterpret_cast<volatile LONG*>(s + 0x10));
    }
    ~GameString() { reinterpret_cast<void (*)(void*)>(g_base + 0x16650A0)(s); }
};
} // namespace

namespace {
const char* class_name_raw(void* obj) {
    __try {
        if (!readable(obj, 8)) return nullptr;
        auto* vt = *reinterpret_cast<uint64_t**>(obj);
        if (!readable(vt - 1, 8)) return nullptr;
        auto* col = reinterpret_cast<uint32_t*>(vt[-1]);
        if (!readable(col, 24) || col[0] != 1) return nullptr;
        const char* name = g_base + col[3] + 0x10;
        return readable(name, 4) && std::strncmp(name, ".?AV", 4) == 0 ? name + 4 : nullptr;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return nullptr;
    }
}
} // namespace

std::string class_name(void* obj) {
    const char* raw = class_name_raw(obj);
    if (!raw) return "";
    std::string n(raw);
    const size_t at = n.find("@@");
    return at == std::string::npos ? n : n.substr(0, at);
}

void release(void* o) {
    if (o && InterlockedDecrement(reinterpret_cast<volatile LONG*>(static_cast<char*>(o) + 0x10)) == 0)
        reinterpret_cast<void (*)(void*)>(g_base + 0x257730)(o);
}

namespace {
// Database records (CarRecord: Record, ICustomTypeDescriptor at +0x30) expose their columns through
// ICustomTypeDescriptor::GetProperty (interface vtable slot 0: (iface, &out, name)), which returns a
// RecordSetCollection::RecordDescriptor; its vtable slot 7 is GetValue(desc, &out, record).
void* record_descriptor(void* record, const char* name) {
    using PropFn = void** (*)(void* iface, void** out, void* name);
    char* iface = static_cast<char*>(record) + 0x30;
    GameString n(name);
    void* d = nullptr;
    (*reinterpret_cast<PropFn**>(iface))[0](iface, &d, n.s);
    return d;
}
} // namespace

namespace {
// A column's descriptor serves every record of its table (a record's table: the pointer at +0x40, which its
// ICustomTypeDescriptor reads), so it's looked up once per table and name and kept (one reference).
struct DescCache { void* table; const char* name; void* desc; };
DescCache g_desc_cache[64];

void* record_value(void* rec, const char* name) {
    using RecGetFn = void** (*)(void* desc, void** out, void* record);
    void* table = *reinterpret_cast<void**>(static_cast<char*>(rec) + 0x40);
    void* d     = nullptr;
    for (auto& c : g_desc_cache)
        if (c.name == name && c.table == table) { d = c.desc; break; }
    if (!d) {
        d = record_descriptor(rec, name);
        if (!d) return nullptr;
        for (auto& c : g_desc_cache)
            if (!c.name) { c = {table, name, d}; break; }
    }
    void* out = nullptr;
    (*reinterpret_cast<RecGetFn**>(d))[7](d, &out, rec);
    return out;
}
} // namespace

unsigned char* find_descriptor(void* obj, const char* name) {
    if (!obj) return nullptr;
    using TypeFn = void* (*)(void* self);
    using FindFn = unsigned char* (*)(void* type, void* name);
    static struct { void* type; const char* name; unsigned char* desc; } seen[64];   // per type and name; desc null: none
    void* type = (*reinterpret_cast<TypeFn**>(obj))[3](obj);
    if (!type) return nullptr;
    for (auto& e : seen)
        if (e.type == type && e.name == name) return e.desc;
    GameString n(name);
    unsigned char* desc = reinterpret_cast<FindFn>(g_base + 0x157FF60)(type, n.s);
    for (auto& e : seen)
        if (!e.type) { e = {type, name, desc}; break; }
    return desc;
}

void* get_property(void* obj, const char* name) {
    if (!obj) return nullptr;
    using GetterFn = void** (*)(void** out, void* desc, void* obj);
    // The object's own (C++) properties first, as {Binding} does; then a database record's columns.
    {
        unsigned char* desc = find_descriptor(obj, name);
        if (desc) {
            auto getter = *reinterpret_cast<GetterFn*>(desc + 0x28);
            void* out   = nullptr;
            if (getter) getter(&out, desc, obj);
            return out;
        }
    }
    return class_name(obj) == "CarRecord" ? record_value(obj, name) : nullptr;
}

std::wstring boxed_string(void* b) {
    if (!b || !readable(static_cast<char*>(b) + 0x28, 12)) return L"";
    const wchar_t* s = *reinterpret_cast<const wchar_t**>(static_cast<char*>(b) + 0x28);
    const int n      = *reinterpret_cast<int*>(static_cast<char*>(b) + 0x30);
    if (!s || n <= 0 || n > 4096 || !readable(s, n * sizeof(wchar_t))) return L"";
    return std::wstring(s, s + n);
}

void* items_of(void* ic) {
    char* c = static_cast<char*>(ic);
    if (!*reinterpret_cast<void**>(c + 0x1F8)) reinterpret_cast<void (*)(void*)>(g_base + 0x14CDA90)(ic);
    return *reinterpret_cast<void**>(c + 0x1F8);
}

int item_count(void* items) {
    using Fn = int (*)(void*);
    return (*reinterpret_cast<Fn**>(items))[0xB8 / 8](items);
}

} // namespace gcm
