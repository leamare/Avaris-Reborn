// The part of a picture of the whole window that belongs to a viewport, for URenderDevice::ReadPixels.
#pragma once

// Window has blue, green, red and alpha for each pixel. What lies outside of it becomes black.
inline void CopyViewportPixels(const UViewport* Viewport, const BYTE* Window, INT Width, INT Height, FColor* Pixels)
{
	for (INT Y = 0; Y < Viewport->SizeY; ++Y)
		for (INT X = 0; X < Viewport->SizeX; ++X, ++Pixels)
		{
			const INT FromX = Viewport->OffsetX + X, FromY = Viewport->OffsetY + Y;
			*Pixels = FColor(0, 0, 0);
			if (FromX >= 0 && FromX < Width && FromY >= 0 && FromY < Height)
				appMemcpy(Pixels, Window + (FromY * Width + FromX) * 4, 4);
			Pixels->A = 255;
		}
}
