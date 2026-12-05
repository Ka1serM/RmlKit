#pragma once

#include <cstddef>
#include <string_view>

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/DataStructHandle.h>
#include <RmlUi/Core/DataTypeRegister.h>
#include <RmlUi/Core/DataVariable.h>

#include "RmlKit/Core/Reflect.h"

namespace RmlKit::UI {

//! RmlUi finds a member with a member pointer, and a plain struct gives only the position of each member.
template <typename T, std::size_t Index>
class MemberDefinition final : public Rml::BasePointerDefinition {
public:
    using BasePointerDefinition::BasePointerDefinition;

protected:
    void* DereferencePointer(void* object) override { return &Core::member<Index>(*static_cast<T*>(object)); }
};

template <typename T>
void registerType(Rml::DataModelConstructor& constructor) {
    Rml::DataTypeRegister& types = *constructor.GetDataTypeRegister();
    if constexpr (Rml::is_builtin_data_scalar_v<T>)
        return;
    else if constexpr (Core::IsVector<T>::value) {
        using Item = typename T::value_type;
        registerType<Item>(constructor);
        types.RegisterDefinition(Rml::Family<T>::Id(), Rml::MakeUnique<Rml::ArrayDefinition<T>>(types.GetDefinition<Item>()));
    } else if constexpr (Core::Reflectable<T>) {
        auto definition = Rml::MakeUnique<Rml::StructDefinition>();
        Rml::StructDefinition& members = *definition;
        if (!types.RegisterDefinition(Rml::Family<T>::Id(), std::move(definition)))
            return;
        Core::forEachMember<T>([&]<std::size_t Index>(const std::string_view name) {
            using Member = Core::MemberType<T, Index>;
            registerType<Member>(constructor);
            members.AddMember(Rml::String(name), Rml::MakeUnique<MemberDefinition<T, Index>>(types.GetDefinition<Member>()));
        });
    } else
        static_assert(false, "RmlUi cannot show this type: use a number, a bool, an enum, a string, a vector, or a plain struct.");
}

}
