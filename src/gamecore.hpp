// Small wrappers over the game's UI framework (AVUI, a WPF clone inside forza_durango_release_final.exe).
// Every address is an offset from the game's base; see the notes next to each one.
#pragma once

#include <windows.h>

#include <cstdint>
#include <string>

namespace gcm {

extern char* g_base; // set once the game's code is mapped

// RTTI class name of a C++ object (".?AVItemsSelector@@" -> "ItemsSelector"), or "" if it doesn't look like one.
std::string class_name(void* obj);

// The game's ref-counted objects: count at +0x10, freed by game+0x257730 when it reaches 0.
void release(void* obj);

// A property of any object by name, as {Binding Name} reads it: Type::FindProperty (game+0x157FF60) on the
// object's type (its vtable slot 3), then the descriptor's getter (+0x28). Returns the boxed value with a
// reference the caller releases, or null.
void* get_property(void* obj, const char* name);

// The property `name` of obj's type, as {Binding Name} finds it (Type::FindProperty), or null. Cached per type and
// name (`name` must be a string that stays put, such as a literal).
unsigned char* find_descriptor(void* obj, const char* name);

// What a boxed string holds: its text (a wchar_t* at +0x28, its length at +0x30).
std::wstring boxed_string(void* boxed);

// An ItemsControl's items (its ItemCollection at +0x1F8, made on first use by game+0x14CDA90).
void* items_of(void* items_control);
int item_count(void* item_collection);           // vtable +0xB8

} // namespace gcm
