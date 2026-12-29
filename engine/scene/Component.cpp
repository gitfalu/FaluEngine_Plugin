#include "FaluEngine/Component.h"
#include "script/ScriptInstance.h"


namespace FaluEngine
{
	ScriptComponent::ScriptComponent() = default;
	ScriptComponent::~ScriptComponent() = default;
	ScriptComponent::ScriptComponent(ScriptComponent&&) noexcept = default;
	ScriptComponent& ScriptComponent::operator=(ScriptComponent&&) noexcept = default;
}
