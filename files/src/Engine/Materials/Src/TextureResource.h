// Textures as the renderer sees them.
#pragma once

// Both stay with their texture until it is destroyed.
FTexture* NewTextureResource(UTexture* Texture);
FCubemap* NewCubemapResource(UCubemap* Cubemap);
