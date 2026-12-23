#include "Pillar/ECS/Components/Rendering/SpriteComponent.h"
#include "Pillar/Assets/AssetRegistry.h"

namespace Pillar {

	const std::shared_ptr<Texture2D>& SpriteComponent::GetTexture() const
	{
		return Texture ? Texture : AssetRegistry::Get().GetTexture(TextureID);
	}

} // namespace Pillar
