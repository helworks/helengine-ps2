#include "prefix.hpp"

// Instantiate helpers once for edits that keep the same template dependencies.
template struct HeCppDeferredStaticLifetime<HeCppString>;
template HeCppString String::Concat(const HeCppString&, const HeCppString&, const HeCppString&);
template Component*& List<Component*>::get_Item(int32_t);
template RoundedRectComponent* he_cpp_try_cast<RoundedRectComponent, Component>(Component*);
template TextComponent* he_cpp_try_cast<TextComponent, Component>(Component*);
template HeCppString String::ToJoinString<uint32_t>(const uint32_t&);
template void he_cpp_raise(const ArgumentNullException&);
template void he_cpp_raise(const InvalidOperationException&);
template HeCppManagedString<std::string>::HeCppManagedString(const char16_t*, size_t);
template HeCppString& HeCppManagedString<std::string>::operator+=(const char*);
template const char* HeCppManagedString<std::string>::c_str() const;
template HeCppString he_cpp_raise_value<HeCppString, ArgumentNullException>(const ArgumentNullException&);
