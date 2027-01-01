// Paints a still picture of a fighter without the graphics card: the lights are those of a studio, not of a map.

#include <algorithm>
#include <cmath>
#include <thread>
#include <vector>

#include "Engine.h"
#include "PortraitPainter.h"

namespace
{
	struct FPoint2 { FLOAT X, Y; };
	using FShape = std::vector<FPoint2>;

	// =================================================================================================================
	//  The frames
	// =================================================================================================================

	// In pixels of the pictures of the game.
	struct FFrameShape
	{
		INT					Width, Height, LastRow;		// Below that one there is nothing.
		std::vector<FShape>	Board, Windows;
		FLOAT				HeadX, HeadY, HeadSize;		// The middle of the head, and its height.
	};

	const FFrameShape& GetFrame(EPortraitFrame Frame)
	{
		static const FFrameShape Large = { 256, 512, 400,
			{ { { 0, 8 }, { 20, 0 }, { 130, 17 }, { 137, 25.5f }, { 223, 37 }, { 256, 73 }, { 256, 342 }, { 241, 358.5f }, { 18, 398 }, { 0, 386 } } },
			{ { { 8, 18 }, { 12, 18.5f }, { 12, 384 }, { 8, 381 } },
			  { { 16, 19 }, { 222, 44 }, { 251, 76 }, { 251, 339 }, { 238, 354 }, { 16, 388 } } },
			146, 104, 92 };
		static const FFrameShape Tall = { 128, 256, 256,
			{ { { 10, 0 }, { 68, 0 }, { 73, 5 }, { 113, 5 }, { 113, 11 }, { 87, 11 }, { 83.5f, 14 }, { 6, 14 }, { 6, 4 } },
			  { { 1, 19 }, { 5, 15.5f }, { 86, 15.5f }, { 89, 13 }, { 113, 13 }, { 113, 246 }, { 102, 256 }, { 13, 256 }, { 1, 245 } } },
			{ { { 6, 23 }, { 9, 23 }, { 9, 214 }, { 6, 211 } },
			  { { 11, 23 }, { 16, 18 }, { 103, 18 }, { 110, 24 }, { 110, 241 }, { 105, 246 }, { 19, 246 }, { 13, 241 }, { 13, 217 }, { 11, 215 } } },
			62, 56, 52 };
		return Frame == PORTRAIT_Tall ? Tall : Large;
	}

	UBOOL IsInside(const FShape& Shape, FLOAT X, FLOAT Y)
	{
		UBOOL bInside = 0;
		for (size_t i = 0, j = Shape.size() - 1; i < Shape.size(); j = i++)
			if ((Shape[i].Y > Y) != (Shape[j].Y > Y) && X < (Shape[j].X - Shape[i].X) * (Y - Shape[i].Y) / (Shape[j].Y - Shape[i].Y) + Shape[i].X)
				bInside = !bInside;
		return bInside;
	}

	UBOOL IsInside(const std::vector<FShape>& Shapes, FLOAT X, FLOAT Y)
	{
		for (const FShape& Shape : Shapes)
			if (IsInside(Shape, X, Y))
				return 1;
		return 0;
	}

	// =================================================================================================================
	//  The fighter
	// =================================================================================================================

	FLOAT ToLight(FLOAT Value)		{ return Value * Value; }
	FVector Mix(const FVector& A, const FVector& B, FLOAT Part)		{ return A + (B - A) * Part; }
	FLOAT Smooth(FLOAT Low, FLOAT High, FLOAT Value)
	{
		const FLOAT T = Clamp((Value - Low) / (High - Low), 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}

	struct FSkin
	{
		INT				Width = 0, Height = 0;
		TArray<FColor>	Colors;

		UBOOL Load(const TCHAR* Name)
		{
			UTexture* const Texture = Cast<UTexture>(UObject::StaticLoadObject(UTexture::StaticClass(), NULL, Name, NULL, LOAD_NoWarn | LOAD_Quiet, NULL));
			return Texture && ReadTexturePicture(Texture, Width, Height, Colors) && Width > 0 && Height > 0;
		}

		// As light, not as the numbers of a screen. W is the alpha.
		FPlane Get(FLOAT U, FLOAT V) const
		{
			const FLOAT X = (U - std::floor(U)) * Width - 0.5f, Y = (V - std::floor(V)) * Height - 0.5f;
			const INT X0 = (INT)std::floor(X), Y0 = (INT)std::floor(Y);
			FPlane Sum(0, 0, 0, 0);
			for (INT i = 0; i < 4; ++i)
			{
				const FColor& C = Colors((Y0 + i / 2 + Height) % Height * Width + (X0 + i % 2 + Width) % Width);
				const FLOAT Part = (i % 2 ? X - X0 : 1 - X + X0) * (i / 2 ? Y - Y0 : 1 - Y + Y0) / 255.f;
				Sum.X += C.R * Part;
				Sum.Y += C.G * Part;
				Sum.Z += C.B * Part;
				Sum.W += C.A * Part;
			}
			return FPlane(ToLight(Sum.X), ToLight(Sum.Y), ToLight(Sum.Z), Sum.W);
		}

		// Painted scratches and edges, as if they were carved: bright is high. How steep it is for one turn of U or V.
		void GetSlope(FLOAT U, FLOAT V, FLOAT& SlopeU, FLOAT& SlopeV) const
		{
			const FLOAT StepU = 1.f / Width, StepV = 1.f / Height;
			auto High = [&](FLOAT U2, FLOAT V2) { const FPlane C = Get(U2, V2); return appSqrt(0.3f * C.X + 0.6f * C.Y + 0.1f * C.Z); };
			SlopeU = (High(U + StepU, V) - High(U - StepU, V)) / (2 * StepU);
			SlopeV = (High(U, V + StepV) - High(U, V - StepV)) / (2 * StepV);
		}
	};

	struct FCorner
	{
		FVector	Position, Normal;
		FLOAT	U, V;
	};

	struct FPart
	{
		FSkin					Skin, Glow;
		std::vector<FCorner>	Corners;			// Three for each triangle.
	};

	// What is seen at one place: which triangle, and how much of each corner.
	struct FSeen
	{
		const FPart*	Part;
		const FCorner*	Corners;
		FLOAT			Second, Third;

		FVector GetPlace() const
		{
			return Corners[0].Position * (1.f - Second - Third) + Corners[1].Position * Second + Corners[2].Position * Third;
		}
	};
}

// The only one that may ask an instance for its vertices.
class FPortraitSitter
{
public:
	// The actors themselves go with the next collection of garbage.
	~FPortraitSitter()
	{
		for (AActor* Actor : { Head, Body })
			if (Actor)
			{
				delete Actor->MeshInstance;
				Actor->MeshInstance = NULL;
				Actor->Mesh = NULL;
				Actor->Owner = NULL;
			}
	}

	UBOOL Sit(const FPortraitLook& Look, FPart& BodyPart, FPart& HeadPart)
	{
		UMeshAnimation* const Movements = Load<UMeshAnimation>(Look.Movements);
		Body = MakeActor(Load<USkeletalMesh>(Look.BodyMesh));
		Head = MakeActor(Load<USkeletalMesh>(Look.HeadMesh));
		if (!Movements || !Body || !Head || !BodyPart.Skin.Load(Look.BodySkin) || !HeadPart.Skin.Load(Look.HeadSkin))
			return 0;
		if (Look.HeadGlow)
			HeadPart.Glow.Load(Look.HeadGlow);

		USkeletalMeshInstance* const Instance = InstanceOf(Body);
		Instance->SetSkelAnim(Movements, NULL);
		if (!Instance->PlayAnim(0, FName(Look.Pose), 1.f, 0.f, 0))
			return 0;
		Instance->SetAnimFrame(0, Look.Frame);
		Instance->ForceBoneRefresh();
		Head->Owner = Body;
		Head->bAnimByOwner = 1;
		InstanceOf(Head)->ForceBoneRefresh();
		return GetCorners(Body, BodyPart) && GetCorners(Head, HeadPart);
	}

private:
	AActor	*Body = NULL, *Head = NULL;

	template <class T> static T* Load(const TCHAR* Name)
	{
		return Cast<T>(UObject::StaticLoadObject(T::StaticClass(), NULL, Name, NULL, LOAD_NoWarn | LOAD_Quiet, NULL));
	}

	static USkeletalMeshInstance* InstanceOf(AActor* Actor)		{ return Cast<USkeletalMeshInstance>(Actor->Mesh->MeshGetInstance(Actor)); }

	// Any actor will do. It is in no level, so nothing else ever sees it.
	static AActor* MakeActor(UMesh* Mesh)
	{
		if (!Mesh)
			return NULL;
		AActor* const Actor = ConstructObject<AActor>(ALight::StaticClass(), UObject::GetTransientPackage());
		Actor->Mesh = Mesh;
		Actor->DrawType = DT_Mesh;
		Actor->DrawScale = 1;
		Actor->DrawScale3D = FVector(1, 1, 1);
		return Actor;
	}

	static UBOOL GetCorners(AActor* Actor, FPart& Part)
	{
		USkeletalMeshInstance* const Instance = InstanceOf(Actor);
		USkeletalMesh* const Mesh = CastChecked<USkeletalMesh>(Actor->Mesh);
		if (!Mesh->LODModels.Num())
			return 0;
		FStaticLODModel& Model = Mesh->LODModels(0);
		const FMatrix ToWorld = Instance->MeshToWorld();
		auto Add = [&](const FAnimMeshVertex& Vertex, const FCoords* Bone)
		{
			const FVector Position = Bone ? Vertex.Position.PivotTransform(*Bone) : Vertex.Position;
			const FVector Normal = Bone ? Vertex.Normal.TransformVectorBy(*Bone) : Vertex.Normal;
			Part.Corners.push_back({ ToWorld.TransformFVector(Position), ToWorld.TransformNormal(Normal).SafeNormal(), Vertex.U, Vertex.V });
		};

		if (Model.SmoothSections.Num())
		{
			TArray<FAnimMeshVertex> Vertices;
			Vertices.AddZeroed(Model.SmoothStreamWedges);
			Instance->SkinVertices(0, Vertices.GetData());
			for (INT i = 0; i < Model.SmoothIndexBuffer.Indices.Num() / 3 * 3; ++i)
				if (!Vertices.IsValidIndex(Model.SmoothIndexBuffer.Indices(i)))
					return 0;
			for (INT i = 0; i < Model.SmoothIndexBuffer.Indices.Num() / 3 * 3; ++i)
				Add(Vertices(Model.SmoothIndexBuffer.Indices(i)), NULL);
		}
		TArray<FCoords> Bones;
		Instance->GetFinalBones(Bones);
		for (INT Index = 0; Index < Model.RigidSections.Num(); ++Index)
		{
			const FSkelMeshSection& Section = Model.RigidSections(Index);
			if (!Bones.IsValidIndex(Section.MaxInfluences) || Section.FirstIndex + Section.TotalFaces * 3 > Model.RigidIndexBuffer.Indices.Num())
				continue;
			for (INT i = 0; i < Section.TotalFaces * 3; ++i)
				Add(Model.RigidVertexStream.Vertices(Model.RigidIndexBuffer.Indices(Section.FirstIndex + i)), &Bones(Section.MaxInfluences));
		}
		return !Part.Corners.empty();
	}
};

namespace
{
	// =================================================================================================================
	//  Triangles
	// =================================================================================================================

	// X to the right, Y down, Z away from the painter.
	struct FView
	{
		FVector	Eye, Right, Down, Forward;
		FLOAT	Zoom, MiddleX, MiddleY;			// Zoom 0 has no perspective, then the size of a unit is Flat.
		FLOAT	Flat;

		FVector Project(const FVector& P) const
		{
			const FVector D = P - Eye;
			const FLOAT Z = D | Forward, Size = Zoom > 0 ? Zoom / Max(Z, 1.f) : Flat;
			return FVector(MiddleX + (D | Right) * Size, MiddleY + (D | Down) * Size, Z);
		}
	};

	// Calls Pixel(X, Y, Depth, parts of the three corners) for everything that is nearer than what was there.
	template <class T> void Fill(const FView& View, const FCorner* C, INT Width, INT Height, std::vector<FLOAT>& Depth, T Pixel)
	{
		FVector P[3];
		for (INT i = 0; i < 3; ++i)
			P[i] = View.Project(C[i].Position);
		if (View.Zoom > 0 && Min(P[0].Z, Min(P[1].Z, P[2].Z)) <= 1.f)
			return;
		const FLOAT Area = (P[1].X - P[0].X) * (P[2].Y - P[0].Y) - (P[2].X - P[0].X) * (P[1].Y - P[0].Y);
		if (Abs(Area) < 1e-6f)
			return;
		const INT X0 = Max(0, (INT)std::floor(Min(P[0].X, Min(P[1].X, P[2].X)))), X1 = Min(Width - 1, (INT)std::ceil(Max(P[0].X, Max(P[1].X, P[2].X))));
		const INT Y0 = Max(0, (INT)std::floor(Min(P[0].Y, Min(P[1].Y, P[2].Y)))), Y1 = Min(Height - 1, (INT)std::ceil(Max(P[0].Y, Max(P[1].Y, P[2].Y))));
		for (INT Y = Y0; Y <= Y1; ++Y)
			for (INT X = X0; X <= X1; ++X)
			{
				const FLOAT A = ((P[1].X - X - 0.5f) * (P[2].Y - Y - 0.5f) - (P[2].X - X - 0.5f) * (P[1].Y - Y - 0.5f)) / Area;
				const FLOAT B = ((P[2].X - X - 0.5f) * (P[0].Y - Y - 0.5f) - (P[0].X - X - 0.5f) * (P[2].Y - Y - 0.5f)) / Area;
				const FLOAT D = 1.f - A - B;
				if (A < 0 || B < 0 || D < 0)
					continue;
				FVector Part(A, B, D);
				FLOAT Z = A * P[0].Z + B * P[1].Z + D * P[2].Z;
				if (View.Zoom > 0)
				{
					Part = FVector(A / P[0].Z, B / P[1].Z, D / P[2].Z);
					Z = 1.f / (Part.X + Part.Y + Part.Z);
					Part *= Z;
				}
				FLOAT& Old = Depth[Y * Width + X];
				if (Z < Old)
				{
					Old = Z;
					Pixel(X, Y, Part);
				}
			}
	}

	// =================================================================================================================
	//  Light
	// =================================================================================================================

	struct FShadow
	{
		static constexpr INT	Size = 1024;
		FView					View;
		std::vector<FLOAT>		Depth;

		void Make(const FPart* Parts, INT Count, const FVector& Direction, const FVector& Middle, FLOAT Radius)
		{
			FVector Right, Down;
			Direction.FindBestAxisVectors(Right, Down);
			View = { Middle - Direction * Radius * 4, Right, Down, Direction, 0, Size / 2.f, Size / 2.f, Size / (2 * Radius) };
			Depth.assign(Size * Size, 1e9f);
			for (INT Part = 0; Part < Count; ++Part)
				for (size_t i = 0; i < Parts[Part].Corners.size(); i += 3)
					Fill(View, &Parts[Part].Corners[i], Size, Size, Depth, [](INT, INT, const FVector&) {});
		}

		FLOAT Get(const FVector& Place) const
		{
			const FVector P = View.Project(Place);
			INT Lit = 0;
			for (INT i = 0; i < 25; ++i)
			{
				const INT X = (INT)(P.X + (i % 5 - 2) * 1.7f), Y = (INT)(P.Y + (i / 5 - 2) * 1.7f);
				Lit += X < 0 || Y < 0 || X >= Size || Y >= Size || Depth[Y * Size + X] > P.Z - 0.35f;
			}
			return Lit / 25.f;
		}
	};

	struct FSpot
	{
		FPlane	Color;								// W is how much it shines.
		FVector	Place, Normal, Glow;

		FSpot(const FSeen& Seen, const FVector& GlowColor, FLOAT Relief)
			: Place(Seen.GetPlace()), Glow(0, 0, 0)
		{
			const FCorner* const C = Seen.Corners;
			const FLOAT B = Seen.Second, D = Seen.Third, A = 1.f - B - D;
			const FLOAT U = C[0].U * A + C[1].U * B + C[2].U * D, V = C[0].V * A + C[1].V * B + C[2].V * D;
			Color = Seen.Part->Skin.Get(U, V);
			Normal = (C[0].Normal * A + C[1].Normal * B + C[2].Normal * D).SafeNormal();
			if (Seen.Part->Glow.Width)
			{
				const FPlane G = Seen.Part->Glow.Get(U, V);
				Glow = GlowColor * (Max(G.X, Max(G.Y, G.Z)) * 3.f);
			}

			// Where the texture goes along the triangle, to carve what is painted there.
			const FVector Side1 = C[1].Position - C[0].Position, Side2 = C[2].Position - C[0].Position;
			const FLOAT U1 = C[1].U - C[0].U, V1 = C[1].V - C[0].V, U2 = C[2].U - C[0].U, V2 = C[2].V - C[0].V, Turned = U1 * V2 - U2 * V1;
			if (Abs(Turned) < 1e-9f)
				return;
			const FVector AlongU = (Side1 * V2 - Side2 * V1) / Turned, AlongV = (Side2 * U1 - Side1 * U2) / Turned;
			FLOAT SlopeU, SlopeV;
			Seen.Part->Skin.GetSlope(U, V, SlopeU, SlopeV);
			if (AlongU.SizeSquared() > 1e-4f && AlongV.SizeSquared() > 1e-4f)
				Normal = (Normal - (AlongU * (SlopeU / AlongU.SizeSquared()) + AlongV * (SlopeV / AlongV.SizeSquared())) * Relief).SafeNormal();
		}
	};

	// A dark room with a large lamp before it and one of another color at each side behind it.
	FVector Studio(const FPortraitLook& Look, const FVector& R)
	{
		// X to the right, Y down, Z away: where the mirrored look ends.
		const FLOAT Lamp = Smooth(0.72f, 0.97f, R | FVector(-0.50f, -0.62f, -0.60f));
		const FLOAT Strip = Smooth(0.80f, 0.98f, R | FVector(0.93f, -0.20f, 0.30f)) + 0.6f * Smooth(0.84f, 0.98f, R | FVector(-0.95f, 0.05f, 0.30f));
		const FLOAT Sky = 0.10f * Clamp(-R.Y, 0.f, 1.f);
		return Look.Key * (3.0f * Lamp + Sky) + Look.Rim * (4.0f * Strip);
	}

	FVector Times(const FVector& A, const FVector& B)	{ return FVector(A.X * B.X, A.Y * B.Y, A.Z * B.Z); }

	FVector Shade(const FPortraitLook& Look, const FSpot& Spot, const FView& View, FLOAT Lit, FLOAT Open)
	{
		const FVector Look3 = (Spot.Place - View.Eye).SafeNormal();
		FVector N(Spot.Normal | View.Right, Spot.Normal | View.Down, Spot.Normal | View.Forward);
		const FVector I(Look3 | View.Right, Look3 | View.Down, Look3 | View.Forward);
		if ((N | I) > 0)
			N -= I * (N | I);
		N = N.SafeNormal();

		// Stronger colors than in the arena.
		const FLOAT Gray = 0.3f * Spot.Color.X + 0.6f * Spot.Color.Y + 0.1f * Spot.Color.Z;
		FVector Diffuse;
		for (INT i = 0; i < 3; ++i)
			Diffuse[i] = Max(0.f, Gray + ((&Spot.Color.X)[i] - Gray) * 1.35f) * (0.55f + 0.9f * Min(Gray * 2.f, 1.f));

		const FLOAT Key = Max(0.f, N | FVector(-0.48f, -0.62f, -0.62f)) * Lit;
		const FLOAT Fill = 0.5f + 0.5f * (N | FVector(0.35f, 0.25f, -0.90f));
		const FLOAT Facing = Clamp(-(N | I), 0.f, 1.f), Edge = (FLOAT)std::pow(1.f - Facing, 2.5f);
		const FLOAT Side = Smooth(0.30f, 0.90f, N | FVector(0.90f, -0.25f, 0.30f)) + 0.6f * Smooth(0.40f, 0.90f, N | FVector(-0.90f, 0.0f, 0.42f));
		FVector Light = Look.Key * (2.6f * Key) + Mix(Look.Key, Look.Wall, 0.5f) * (0.10f * Fill * Open) + Look.Rim * (5.0f * Side * (0.12f + 1.1f * Edge) * Open);
		FVector Result = Times(Diffuse, Light);

		const FVector R = I - N * (2.f * (N | I));
		const FLOAT Shine = Look.Shine * Spot.Color.W * (0.25f + 0.75f * Edge + 0.25f * Facing);
		Result += Times(Studio(Look, R), Mix(FVector(1, 1, 1), Diffuse * 2.f, 0.6f)) * (Shine * Open * (0.35f + 0.65f * Lit));
		Result += Look.Rim * (1.2f * Edge * Side * Open);
		return Result * Look.Exposure + Spot.Glow;
	}

	// The wall behind: dark above, in the color of the fighter around the shoulders, with the lines of a plan on it.
	FVector Wall(const FPortraitLook& Look, FLOAT X, FLOAT Y)
	{
		const FLOAT Shine = (FLOAT)std::exp(-(Square(X - 0.55f) * 3.2f + Square(Y - 0.62f) * 2.4f));
		FVector Color = Look.Wall * (0.012f + 0.42f * Shine * Shine * Smooth(-0.05f, 0.8f, Y));
		const FLOAT CellX = X * 9.f, CellY = Y * 14.f;
		const FLOAT Line = Max(Smooth(0.035f, 0.0f, Abs(CellX - std::floor(CellX + 0.5f))), Smooth(0.035f, 0.0f, Abs(CellY - std::floor(CellY + 0.5f))));
		return Color * (1.f + 0.35f * Line);
	}

	// Bright parts come near to white without a hard edge.
	BYTE ToScreen(FLOAT Light)
	{
		Light = Max(Light, 0.f);
		Light = Light * (1.f + Light * 0.18f) / (1.f + Light * 0.75f);
		return (BYTE)Clamp(appRound(255.f * appSqrt(Light)), 0, 255);
	}
}

UBOOL FPortraitPainter::Paint(const FPortraitLook& Look, EPortraitFrame Frame, INT Scale, INT& Width, INT& Height, TArray<FColor>& Colors)
{
	guard(FPortraitPainter::Paint);
	const FFrameShape& Place = GetFrame(Frame);
	FPart Parts[2];
	FPortraitSitter Sitter;
	if (!Sitter.Sit(Look, Parts[0], Parts[1]))
		return 0;

	// From the head: where it is and how large.
	FBox Box(0);
	for (const FCorner& Corner : Parts[1].Corners)
		Box += Corner.Position;
	const FVector Middle = Box.GetCenter();
	const FLOAT HeadHeight = Box.Max.Z - Box.Min.Z;

	const INT Samples = 2, W = Place.Width * Scale * Samples, H = Place.LastRow * Scale * Samples;
	const FLOAT Relief = HeadHeight * 0.022f;
	const FLOAT Unit = (FLOAT)Scale * Samples, Distance = 130.f;
	const FRotator Turn(appRound(-Look.Lift * 65536 / 360), appRound((180 + Look.Turn) * 65536 / 360), 0);
	const FVector Forward = Turn.Vector(), Right = (FVector(0, 0, 1) ^ Forward).SafeNormal(), Down = Right ^ Forward;
	const FView View = { Middle - Forward * Distance, Right, Down | FVector(0, 0, 1) ? Down * ((Down.Z > 0) ? -1.f : 1.f) : Down, Forward,
		Place.HeadSize * Look.Size * Unit / HeadHeight * Distance,
		(Place.HeadX + Look.MoveX * Place.HeadSize) * Unit, (Place.HeadY + Look.MoveY * Place.HeadSize) * Unit, 0 };

	// What is seen.
	std::vector<FLOAT> Depth(W * H, 1e9f);
	std::vector<FSeen> Seen(W * H);
	for (const FPart& Part : Parts)
		for (size_t i = 0; i < Part.Corners.size(); i += 3)
			Fill(View, &Part.Corners[i], W, H, Depth, [&](INT X, INT Y, const FVector& P) { Seen[Y * W + X] = { &Part, &Part.Corners[i], P.Y, P.Z }; });

	// Where the large lamp does not reach.
	const FVector ToKey = (Right * -0.48f + View.Down * -0.62f + Forward * -0.62f).SafeNormal();
	FShadow Shadow;
	Shadow.Make(Parts, 2, -ToKey, Middle - FVector(0, 0, HeadHeight), HeadHeight * 3.5f);

	// How much of the room a place sees: what is before it nearby takes light away.
	const FLOAT Near = HeadHeight * 0.35f;
	auto GetOpen = [&](INT X, INT Y, const FSpot& Spot)
	{
		static const INT Steps[][2] = { { 2, 1 }, { -1, 2 }, { -2, -1 }, { 1, -2 }, { 5, -2 }, { 2, 5 }, { -5, 2 }, { -2, -5 }, { 8, 6 }, { -6, 8 }, { -8, -6 }, { 6, -8 } };
		const FLOAT Step = Near * View.Zoom / Distance / 11.f;
		FLOAT Hidden = 0;
		for (const auto& S : Steps)
		{
			const INT X2 = X + appRound(S[0] * Step), Y2 = Y + appRound(S[1] * Step);
			if (X2 < 0 || Y2 < 0 || X2 >= W || Y2 >= H || Depth[Y2 * W + X2] > 1e8f)
				continue;
			const FVector D = Seen[Y2 * W + X2].GetPlace() - Spot.Place;
			const FLOAT Length = D.Size();
			if (Length > 0.01f)
				Hidden += Max(0.f, (D | Spot.Normal) / Length - 0.1f) * Max(0.f, 1.f - Length / (Near * 1.5f));
		}
		return Clamp(1.f - Hidden * 0.33f, 0.15f, 1.f);
	};

	Width = Place.Width * Scale;
	Height = Place.Height * Scale;
	Colors.Empty(Width * Height);
	Colors.AddZeroed(Width * Height);
	auto PaintRow = [&](INT Y)
	{
		for (INT X = 0; X < Width; ++X)
		{
			FVector Sum(0, 0, 0);
			INT Alpha = 0;
			for (INT i = 0; i < Samples * Samples; ++i)
			{
				const INT X2 = X * Samples + i % Samples, Y2 = Y * Samples + i / Samples, Index = Y2 * W + X2;
				const FLOAT PX = (X2 + 0.5f) / Unit, PY = (Y2 + 0.5f) / Unit;
				Alpha += IsInside(Place.Board, PX, PY);
				if (!IsInside(Place.Windows, PX, PY))
					continue;
				FVector Light;
				if (Depth[Index] < 1e8f)
				{
					const FSpot Spot(Seen[Index], Look.Glow, Relief);
					Light = Shade(Look, Spot, View, Shadow.Get(Spot.Place), GetOpen(X2, Y2, Spot));
				}
				else
					Light = Wall(Look, PX / Place.Width, PY / (Place.Width * 1.55f));
				Light *= 1.f - 0.55f * Smooth(0.62f, 1.05f, PY / (Place.Width * 1.55f));
				Sum += FVector(ToScreen(Light.X), ToScreen(Light.Y), ToScreen(Light.Z));
			}
			Sum /= (FLOAT)(Samples * Samples);
			FColor& Color = Colors(Y * Width + X);
			Color = FColor((BYTE)appRound(Sum.X), (BYTE)appRound(Sum.Y), (BYTE)appRound(Sum.Z));
			Color.A = (BYTE)(Alpha * 255 / (Samples * Samples));
		}
	};

	const INT Rows = Place.LastRow * Scale, Hands = (INT)Clamp(std::thread::hardware_concurrency(), 1u, 8u);
	std::vector<std::thread> Helpers;
	for (INT Hand = 0; Hand < Hands; ++Hand)
		Helpers.emplace_back([&, Hand] { for (INT Y = Hand; Y < Rows; Y += Hands) PaintRow(Y); });
	for (std::thread& Helper : Helpers)
		Helper.join();
	return 1;
	unguard;
}

void FPortraitPainter::FitTall(INT& Width, INT& Height, TArray<FColor>& Colors)
{
	guard(FPortraitPainter::FitTall);
	// The window in the frame, and how much of it is shown from where. The heads are near that middle.
	const FFrameShape& Place = GetFrame(PORTRAIT_Tall);
	const FLOAT WindowMiddle = 58, ShownMiddle = 63, Shown = 74.f / 104.f;
	enum { Samples = 4 };

	TArray<FColor> Old;
	Exchange(Old, Colors);
	const FLOAT ScaleX = (FLOAT)Width / Place.Width, ScaleY = (FLOAT)Height / Place.Height;
	Colors.Add(Place.Width * Place.Height);
	for (INT Y = 0; Y < Place.Height; ++Y)
		for (INT X = 0; X < Place.Width; ++X)
		{
			FLOAT Sum[4] = { 0, 0, 0, 0 };
			for (INT i = 0; i < Samples * Samples; ++i)
			{
				FLOAT PX = X + (i % Samples + 0.5f) / Samples;
				const FLOAT PY = Y + (i / Samples + 0.5f) / Samples;
				if (IsInside(Place.Windows, PX, PY))
					PX = ShownMiddle + (PX - WindowMiddle) * Shown;
				// Between the points of a small picture.
				const FLOAT OldX = PX * ScaleX - 0.5f;
				const INT Row = Min((INT)(PY * ScaleY), Height - 1), Left = (INT)std::floor(OldX);
				const FColor& A = Old(Row * Width + Clamp(Left, 0, Width - 1));
				const FColor& B = Old(Row * Width + Clamp(Left + 1, 0, Width - 1));
				const FLOAT Part = OldX - Left;
				Sum[0] += A.R + (B.R - A.R) * Part;
				Sum[1] += A.G + (B.G - A.G) * Part;
				Sum[2] += A.B + (B.B - A.B) * Part;
				Sum[3] += A.A + (B.A - A.A) * Part;
			}
			FColor& Color = Colors(Y * Place.Width + X);
			Color = FColor((BYTE)(Sum[0] / (Samples * Samples)), (BYTE)(Sum[1] / (Samples * Samples)), (BYTE)(Sum[2] / (Samples * Samples)));
			Color.A = (BYTE)(Sum[3] / (Samples * Samples));
		}
	Width = Place.Width;
	Height = Place.Height;
	unguard;
}
