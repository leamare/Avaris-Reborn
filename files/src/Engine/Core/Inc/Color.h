// A colour with a byte for each part, in the order in which video cards take it.
#pragma once

class FColor
{
public:
	union
	{
		struct { BYTE B, G, R, A; };
		DWORD Whole;		// Also gives it the alignment of a number, which the script expects.
	};

	FColor() {}
	FColor(BYTE InR, BYTE InG, BYTE InB, BYTE InA = 255) : B(InB), G(InG), R(InR), A(InA) {}
	FColor(DWORD Color) : Whole(Color) {}
	FColor(const FPlane& Color) : B(Part(Color.Z)), G(Part(Color.Y)), R(Part(Color.X)), A(Part(Color.W)) {}

	DWORD& DWColor()								{ return Whole; }
	const DWORD& DWColor() const					{ return Whole; }
	operator DWORD() const							{ return Whole; }
	operator FVector() const						{ return FVector(R * Step, G * Step, B * Step); }
	operator FPlane() const							{ return Plane(); }
	FPlane Plane() const							{ return FPlane(R * Step, G * Step, B * Step, A * Step); }

	UBOOL operator==(const FColor& Other) const		{ return Whole == Other.Whole; }
	UBOOL operator!=(const FColor& Other) const		{ return Whole != Other.Whole; }
	void operator+=(FColor Other)
	{
		R = Min(R + Other.R, 255);
		G = Min(G + Other.G, 255);
		B = Min(B + Other.B, 255);
		A = Min(A + Other.A, 255);
	}

	// Green counts most for the eye. The first gives up to 191, the second nearly 1.
	INT Brightness() const							{ return (2 * R + 3 * G + B) >> 3; }
	FLOAT FBrightness() const						{ return (2 * R + 3 * G + B) / (6.f * 256.f); }

	_WORD HiColor565() const						{ return R >> 3 << 11 | G >> 2 << 5 | B >> 3; }

	// Alpha is held between 0 and 1.
	void Lerp(const FColor& From, const FColor& To, FLOAT Alpha)
	{
		Alpha = Clamp(Alpha, 0.f, 1.f);
		R = Between(From.R, To.R, Alpha);
		G = Between(From.G, To.G, Alpha);
		B = Between(From.B, To.B, Alpha);
		A = Between(From.A, To.A, Alpha);
	}
	void Lerp(const FColor& To, FLOAT Alpha)		{ Lerp(FColor(*this), To, Alpha); }

	// In packages red comes first.
	friend FArchive& operator<<(FArchive& Ar, FColor& Color)
	{
		return Ar << Color.R << Color.G << Color.B << Color.A;
	}

private:
	static constexpr FLOAT Step = 1.f / 255.f;

	static BYTE Part(FLOAT Value)								{ return Clamp(appFloor(Value * 255), 0, 255); }
	static BYTE Between(BYTE From, BYTE To, FLOAT Alpha)		{ return appTrunc((FLOAT)From + Alpha * (To - From)); }
};
static_assert(sizeof(FColor) == 4 && alignof(FColor) == 4, "The script has colours of this form");
