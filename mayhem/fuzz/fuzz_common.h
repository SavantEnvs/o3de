#pragma once
// Shared, read-only fixture for the AzCore harnesses: a SerializeContext and JsonRegistrationContext
// with AzCore's math types, JSON serializers and one reflected test struct. Built once and never
// modified after setup, so each input's result depends only on that input.
#include <AzCore/Math/Vector3.h>
#include <AzCore/Math/Quaternion.h>
#include <AzCore/Math/Uuid.h>
#include <AzCore/Serialization/SerializeContext.h>
#include <AzCore/Serialization/Json/RegistrationContext.h>
#include <AzCore/Serialization/Json/JsonSystemComponent.h>
#include <AzCore/std/containers/vector.h>
#include <AzCore/std/containers/unordered_map.h>
#include <AzCore/std/containers/map.h>
#include <AzCore/std/string/string.h>
#include <AzCore/std/smart_ptr/shared_ptr.h>
#include <AzCore/std/optional.h>

namespace MayhemFuzz
{
    struct Inner
    {
        AZ_TYPE_INFO(Inner, "{7B2E5C1A-4E5D-4F7A-9C61-0D6B8F0E3A11}");
        AZ_CLASS_ALLOCATOR(Inner, AZ::SystemAllocator);
        AZStd::string m_name;
        AZ::u64 m_value = 0;
        AZStd::vector<float> m_weights;
    };

    struct Root
    {
        AZ_TYPE_INFO(Root, "{3F9D8E21-6A4B-4C2D-8E7F-1A2B3C4D5E6F}");
        AZ_CLASS_ALLOCATOR(Root, AZ::SystemAllocator);
        int m_int = 0;
        float m_float = 0.0f;
        bool m_bool = false;
        AZStd::string m_string;
        AZ::Uuid m_id = AZ::Uuid::CreateNull();
        AZ::Vector3 m_position = AZ::Vector3::CreateZero();
        AZ::Quaternion m_rotation = AZ::Quaternion::CreateIdentity();
        AZStd::vector<int> m_list;
        AZStd::unordered_map<AZStd::string, double> m_table;
        AZStd::map<int, Inner> m_inners;
        AZStd::vector<Inner> m_innerList;
        AZStd::shared_ptr<Inner> m_shared;
        Inner m_inner;
    };

    struct Contexts
    {
        AZ::SerializeContext m_serialize;
        AZ::JsonRegistrationContext m_json;

        Contexts()
        {
            AZ::JsonSystemComponent::Reflect(&m_json);
            m_serialize.Class<Inner>()
                ->Field("name", &Inner::m_name)
                ->Field("value", &Inner::m_value)
                ->Field("weights", &Inner::m_weights);
            m_serialize.Class<Root>()
                ->Version(1)
                ->Field("int", &Root::m_int)
                ->Field("float", &Root::m_float)
                ->Field("bool", &Root::m_bool)
                ->Field("string", &Root::m_string)
                ->Field("id", &Root::m_id)
                ->Field("position", &Root::m_position)
                ->Field("rotation", &Root::m_rotation)
                ->Field("list", &Root::m_list)
                ->Field("table", &Root::m_table)
                ->Field("inners", &Root::m_inners)
                ->Field("innerList", &Root::m_innerList)
                ->Field("shared", &Root::m_shared)
                ->Field("inner", &Root::m_inner);
        }
    };

    inline Contexts& GetContexts()
    {
        static Contexts* contexts = new Contexts();
        return *contexts;
    }
}
