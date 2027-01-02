// Commands that change the selected actors, for the menus and the log.
#include "MapTools.h"

namespace
{

// One step that can be undone.
class FStep
{
public:
	FStep(const TCHAR* Name)	{ GUnrealEd->Trans->Begin(Name); }
	~FStep()
	{
		GUnrealEd->Trans->End();
		GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
	}
};

template<class Function> void ForEachActor(ULevel* Level, Function Change, UBOOL bSelected = 1)
{
	for (INT Index = 0; Index < Level->Actors.Num(); ++Index)
		if (AActor* const Actor = Level->Actors(Index))
			if (Actor->bSelected || !bSelected)
				Change(Actor);
}

// The level itself, the builder brush and what the editor made for itself stay.
UBOOL CanBeDeleted(const ULevel* Level, AActor* Actor)
{
	return Actor != Level->Actors(0) && Actor != Level->Actors(1) && (Actor->GetFlags() & RF_Transactional);
}

void Hide(ULevel* Level, UBOOL bSelected)
{
	const FStep Step(bSelected ? TEXT("Hide Selected") : TEXT("Hide Unselected"));
	ForEachActor(Level, [&](AActor* Actor)
	{
		if (!Actor->bSelected != !bSelected || Actor == Level->Actors(0) || Actor == Level->Actors(1) || Actor->IsA(ACamera::StaticClass()))
			return;
		Actor->Modify();
		Actor->bHiddenEd = 1;
	}, 0);
	if (bSelected)
		GUnrealEd->SelectNone(Level, 1, 0);
}

// With -1 for an axis that is turned around.
void Mirror(ULevel* Level, const FVector& Factors)
{
	const FStep Step(TEXT("Mirror Actors"));
	const FVector Middle = GTools.Pivot.Snapped;
	const auto MirrorPlace = [&](const FVector& Place) { return Middle + (Place - Middle) * Factors; };
	ForEachActor(Level, [&](AActor* Actor)
	{
		Actor->Modify();
		if (Actor->IsBrush() && Actor->Brush)
		{
			// Around its own middle, and then the whole brush.
			TTransArray<FPoly>& Polys = Actor->Brush->Polys->Element;
			Polys.ModifyAllItems();
			for (INT Index = 0; Index < Polys.Num(); ++Index)
			{
				FPoly& Poly = Polys(Index);
				const auto MirrorCorner = [&](FVector& Corner) { Corner = Actor->PrePivot + (Corner - Actor->PrePivot) * Factors; };
				MirrorCorner(Poly.Base);
				for (INT Corner = 0; Corner < Poly.NumVertices; ++Corner)
					MirrorCorner(Poly.Vertex[Corner]);
				Poly.TextureU *= Factors;
				Poly.TextureV *= Factors;
				if (Factors.X * Factors.Y * Factors.Z < 0.f)
					Poly.Reverse();
				Poly.CalcNormal();
			}
			Actor->Brush->BuildBound();
		}
		else
		{
			FVector Ahead = Actor->Rotation.Vector() * Factors;
			FRotator Turned = Ahead.Rotation();
			Turned.Roll = Factors.X * Factors.Y * Factors.Z < 0.f ? -Actor->Rotation.Roll : Actor->Rotation.Roll;
			Actor->Rotation = Turned;
		}
		Actor->Location = MirrorPlace(Actor->Location);
		Actor->bLightChanged = 1;
		Actor->PostEditMove();
	});
}

// What turned and scaled the selected brushes goes into their polygons.
void ApplyTransform(ULevel* Level)
{
	const FStep Step(TEXT("Transform Permanently"));
	ForEachActor(Level, [&](AActor* Actor)
	{
		if (!Actor->IsBrush() || !Actor->Brush)
			return;
		const FMatrix ToWorld = Actor->LocalToWorld(), ToLocal = ToWorld.Inverse();
		const auto Move = [&](FVector& Place) { Place = ToWorld.TransformFVector(Place) - Actor->Location + Actor->PrePivot; };
		// The texture stays where it is on the polygon.
		const auto TurnAxis = [&](FVector& Axis)
		{
			const FVector Old = Axis;
			for (INT Index = 0; Index < 3; ++Index)
				Axis.Component(Index) = ToLocal.M[Index][0] * Old.X + ToLocal.M[Index][1] * Old.Y + ToLocal.M[Index][2] * Old.Z;
		};
		const FVector Scale = Actor->DrawScale3D * Actor->DrawScale;
		Actor->Modify();
		TTransArray<FPoly>& Polys = Actor->Brush->Polys->Element;
		Polys.ModifyAllItems();
		for (INT Index = 0; Index < Polys.Num(); ++Index)
		{
			FPoly& Poly = Polys(Index);
			Move(Poly.Base);
			for (INT Corner = 0; Corner < Poly.NumVertices; ++Corner)
				Move(Poly.Vertex[Corner]);
			TurnAxis(Poly.TextureU);
			TurnAxis(Poly.TextureV);
			if (Scale.X * Scale.Y * Scale.Z < 0.f)
				Poly.Reverse();
			Poly.CalcNormal();
		}
		Actor->Rotation = FRotator(0, 0, 0);
		Actor->DrawScale = 1.f;
		Actor->DrawScale3D = FVector(1, 1, 1);
		Actor->Brush->BuildBound();
		Actor->PostEditMove();
	});
}

void ShowMoverKey(ULevel* Level, INT Key)
{
	const FStep Step(TEXT("Mover Key"));
	ForEachActor(Level, [&](AActor* Actor)
	{
		AMover* const Mover = Cast<AMover>(Actor);
		if (!Mover)
			return;
		Mover->Modify();
		Mover->KeyNum = Clamp<INT>(Key, 0, ARRAY_COUNT(Mover->KeyPos) - 1);
		Mover->PostEditChange();
		GUnrealEd->SetPivot(Mover->Location, 0, 0, 1);
	});
}

void Reset(ULevel* Level, UBOOL bLocation, UBOOL bRotation, UBOOL bScale, UBOOL bPivot)
{
	const FStep Step(TEXT("Reset Actors"));
	ForEachActor(Level, [&](AActor* Actor)
	{
		Actor->Modify();
		if (bPivot && Actor->IsBrush())
			Actor->Location -= Actor->PrePivot;
		if (bPivot || bLocation)
			Actor->PrePivot = FVector(0, 0, 0);
		if (bLocation)
			Actor->Location = FVector(0, 0, 0);
		if (bRotation)
			Actor->Rotation = FRotator(0, 0, 0);
		if (bScale)
		{
			Actor->DrawScale = 1.f;
			Actor->DrawScale3D = FVector(1, 1, 1);
		}
		Actor->PostEditChange();
		Actor->PostEditMove();
	});
	GUnrealEd->NoteSelectionChange(Level);
}

// Onto the lines of the grid: the place of actors, the corners of brushes.
void AlignToGrid(ULevel* Level)
{
	const FStep Step(TEXT("Align to Grid"));
	ForEachActor(Level, [&](AActor* Actor)
	{
		Actor->Modify();
		GUnrealEd->Constraints.Snap(Actor->Location, FVector(0, 0, 0));
		if (Actor->IsBrush() && Actor->Brush)
		{
			TTransArray<FPoly>& Polys = Actor->Brush->Polys->Element;
			Polys.ModifyAllItems();
			const FVector Offset = Actor->Location - Actor->PrePivot;
			for (INT Index = 0; Index < Polys.Num(); ++Index)
			{
				for (INT Corner = 0; Corner < Polys(Index).NumVertices; ++Corner)
				{
					FVector Place = Polys(Index).Vertex[Corner] + Offset;
					GUnrealEd->Constraints.Snap(Place, FVector(0, 0, 0));
					Polys(Index).Vertex[Corner] = Place - Offset;
				}
				Polys(Index).CalcNormal();
			}
			Actor->Brush->BuildBound();
		}
		Actor->PostEditMove();
	});
	GUnrealEd->NoteSelectionChange(Level);
}

}

void UUnrealEdEngine::DeleteSelected()
{
	guard(UUnrealEdEngine::DeleteSelected);
	{
		const FStep Step(TEXT("Delete Actors"));
		Level->Modify();
		ForEachActor(Level, [&](AActor* Actor)
		{
			if (CanBeDeleted(Level, Actor))
				Level->EditorDestroyActor(Actor);
		});
	}
	NoteSelectionChange(Level);
	unguard;
}

void UUnrealEdEngine::CopySelected()
{
	guard(UUnrealEdEngine::CopySelected);
	FStringOutputDevice Text;
	UExporter::ExportToOutputDevice(Level, NULL, Text, TEXT("copy"), 0);
	appClipboardCopy(*Text);
	unguard;
}

void UUnrealEdEngine::Paste(const TCHAR* StepName, const FVector& Aside)
{
	guard(UUnrealEdEngine::Paste);
	const FString Text = appClipboardPaste();
	{
		const FStep Step(StepName);
		SelectNone(Level, 0);
		Level->Modify();
		Level->RememberActors();
		ULevelFactory* const Factory = new ULevelFactory;
		const TCHAR* Start = *Text;
		Factory->FactoryCreateText(Level, ULevel::StaticClass(), Level->GetOuter(), Level->GetFName(), RF_Transactional, NULL, TEXT("paste"), Start, Start + Text.Len(), GWarn);
		delete Factory;
		GCache.Flush();
		Level->ReconcileActors();
		ForEachActor(Level, [&](AActor* Actor)
		{
			Actor->Location += Aside;
			Actor->PostEditMove();
		});
	}
	ResetSound();
	NoteSelectionChange(Level);
	EdCallback(EDC_RefreshEditor, 0, ERefreshEditor_ActorBrowser | ERefreshEditor_GroupBrowser);
	unguard;
}

// What the user has copied stays there.
void UUnrealEdEngine::DuplicateSelected(const TCHAR* StepName, const FVector& Aside)
{
	guard(UUnrealEdEngine::DuplicateSelected);
	const FString Kept = appClipboardPaste();
	CopySelected();
	Paste(StepName, Aside);
	appClipboardCopy(*Kept);
	unguard;
}

void DuplicateInSteps(INT Count, const FVector& Move, const FRotator& Turn, const FVector& Scale)
{
	guard(DuplicateInSteps);
	const TCHAR* const Name = TEXT("Array of Actors");
	ULevel* const Level = GUnrealEd->Level;
	TArray<AActor*> Copies;
	{
		const FStep Step(Name);
		for (INT Index = 0; Index < Count; ++Index)
		{
			GUnrealEd->DuplicateSelected(Name, Move);
			ForEachActor(Level, [&](AActor* Actor)
			{
				Actor->Rotation += Turn;
				Actor->DrawScale3D *= Scale;
				Actor->PostEditChange();
				Actor->PostEditMove();
				Copies.AddItem(Actor);
			});
		}
		for (INT Index = 0; Index < Copies.Num(); ++Index)
			GUnrealEd->SelectActor(Level, Copies(Index), 1, 0);
	}
	GUnrealEd->NoteSelectionChange(Level);
	unguard;
}

void ScaleLights(FLOAT Value, UBOOL bPercent)
{
	guard(ScaleLights);
	const FStep Step(TEXT("Scale Lights"));
	ForEachActor(GUnrealEd->Level, [&](AActor* Actor)
	{
		if (Actor->LightType == LT_None)
			return;
		Actor->Modify();
		Actor->LightBrightness = Max(Actor->LightBrightness + (bPercent ? Actor->LightBrightness * Value / 100.f : Value), 0.f);
		Actor->bLightChanged = 1;
		Actor->PostEditChange();
	});
	unguard;
}

void RestartParticles()
{
	guard(RestartParticles);
	ForEachActor(GUnrealEd->Level, [](AActor* Actor)
	{
		AEmitter* const Emitter = Cast<AEmitter>(Actor);
		for (INT Index = 0; Emitter && Index < Emitter->Emitters.Num(); ++Index)
			if (UParticleEmitter* const Part = Emitter->Emitters(Index))
			{
				Part->ActiveParticles = Part->ParticleIndex = 0;
				Part->PostEditChange();
			}
	});
	GUnrealEd->EdCallback(EDC_RedrawAllViewports, 0, 0);
	unguard;
}

UBOOL UUnrealEdEngine::ExecEdit(const TCHAR* Command, FOutputDevice& Ar)
{
	guard(UUnrealEdEngine::ExecEdit);
	if (ParseCommand(&Command, TEXT("COPY")))
		CopySelected();
	else if (ParseCommand(&Command, TEXT("CUT")))
	{
		CopySelected();
		DeleteSelected();
	}
	else if (ParseCommand(&Command, TEXT("PASTE")))
	{
		// Without a place a bit beside the old ones, so that both can be seen.
		FString To;
		Parse(Command, TEXT("TO="), To);
		const UBOOL bHere = To == TEXT("HERE");
		if (!bHere && To != TEXT("ORIGIN"))
			Paste(TEXT("Paste Actors"), To.Len() ? FVector(0, 0, 0) : FVector(32, 32, 32));
		else
		{
			const FStep Step(TEXT("Paste Actors"));
			const FVector Place = bHere ? ClickLocation : FVector(0, 0, 0);
			Paste(TEXT("Paste Actors"), FVector(0, 0, 0));
			FBox Box(0);
			ForEachActor(Level, [&](AActor* Actor) { Box += Actor->Location; });
			if (Box.IsValid())
				ForEachActor(Level, [&](AActor* Actor)
				{
					Actor->Location += Place - Box.GetCenter();
					Actor->PostEditMove();
				});
			NoteSelectionChange(Level);
		}
	}
	else
		return 0;
	return 1;
	unguard;
}

UBOOL UUnrealEdEngine::ExecActor(const TCHAR* Command, FOutputDevice& Ar)
{
	guard(UUnrealEdEngine::ExecActor);
	if (ParseCommand(&Command, TEXT("ADD")))
	{
		UClass* Class = NULL;
		if (!ParseObject<UClass>(Command, TEXT("CLASS="), Class, ANY_PACKAGE) || !Class->IsChildOf(AActor::StaticClass()))
			return 0;
		INT bSnap = 0;
		Parse(Command, TEXT("SNAP="), bSnap);
		FVector Place = ClickLocation;
		if (bSnap)
			Constraints.Snap(Place, FVector(0, 0, 0));
		const FVector Normal = ClickPlane;
		Place += Normal * (FBoxPushOut(Normal, Class->GetDefaultActor()->GetCylinderExtent()) + 0.1f);
		AddActor(Level, Class, Place);
	}
	else if (ParseCommand(&Command, TEXT("DELETE")))
		DeleteSelected();
	else if (ParseCommand(&Command, TEXT("DUPLICATE")))
		DuplicateSelected(TEXT("Duplicate Actors"), FVector(Constraints.GridSize.X, Constraints.GridSize.Y, 0));
	else if (ParseCommand(&Command, TEXT("MIRROR")))
	{
		FVector Factors(1, 1, 1);
		GetFVECTOR(Command, Factors);
		Mirror(Level, Factors);
	}
	else if (ParseCommand(&Command, TEXT("HIDE")))
	{
		if (ParseCommand(&Command, TEXT("SELECTED")))
			Hide(Level, 1);
		else if (ParseCommand(&Command, TEXT("UNSELECTED")))
			Hide(Level, 0);
		else
			return 0;
	}
	else if (ParseCommand(&Command, TEXT("UNHIDE")))
	{
		const FStep Step(TEXT("Show All Actors"));
		ForEachActor(Level, [](AActor* Actor)
		{
			if (!Actor->bHiddenEd || Actor->GetClass()->GetDefaultActor()->bHiddenEd)
				return;
			Actor->Modify();
			Actor->bHiddenEd = 0;
		}, 0);
	}
	else if (ParseCommand(&Command, TEXT("RESET")))
	{
		const UBOOL bAll = ParseCommand(&Command, TEXT("ALL"));
		const UBOOL bLocation = bAll || ParseCommand(&Command, TEXT("LOCATION"));
		const UBOOL bRotation = bAll || ParseCommand(&Command, TEXT("ROTATION"));
		const UBOOL bScale = bAll || ParseCommand(&Command, TEXT("SCALE"));
		const UBOOL bPivot = ParseCommand(&Command, TEXT("PIVOT"));
		Reset(Level, bLocation, bRotation, bScale, bPivot);
	}
	else if (ParseCommand(&Command, TEXT("ALIGN")))
	{
		if (!ParseCommand(&Command, TEXT("SNAPTOFLOOR")))
			AlignToGrid(Level);
		else
		{
			INT bUpright = 0;
			Parse(Command, TEXT("ALIGN="), bUpright);
			const FStep Step(TEXT("Snap to Floor"));
			ForEachActor(Level, [&](AActor* Actor)
			{
				Actor->Modify();
				Level->ToFloor(Actor, bUpright, NULL);
				Actor->PostEditMove();
			});
		}
	}
	else if (ParseCommand(&Command, TEXT("APPLYTRANSFORM")))
		ApplyTransform(Level);
	else if (ParseCommand(&Command, TEXT("KEYFRAME")))
	{
		INT Key = 0;
		Parse(Command, TEXT("NUM="), Key);
		ShowMoverKey(Level, Key);
	}
	else if (ParseCommand(&Command, TEXT("SET")))
	{
		// Where the camera is, and looking the same way.
		const UViewport* const View = GetCurrentViewport();
		if (!View || !View->Actor)
			return 0;
		const FStep Step(TEXT("Move to Camera"));
		ForEachActor(Level, [&](AActor* Actor)
		{
			Actor->Modify();
			Actor->Location = View->Actor->Location;
			Actor->Rotation = FRotator(View->Actor->Rotation.Pitch, View->Actor->Rotation.Yaw, Actor->Rotation.Roll);
			Actor->PostEditMove();
		});
	}
	else if (ParseCommand(&Command, TEXT("UPDATE")))
		ForEachActor(Level, [](AActor* Actor) { Actor->PostEditChange(); });
	else if (ParseCommand(&Command, TEXT("TOGGLE")))
	{
		const UBOOL bLock = ParseCommand(&Command, TEXT("LOCKMOVEMENT"));
		if (!bLock && !ParseCommand(&Command, TEXT("AUTOALIGNTERRAIN")))
			return 0;
		const FStep Step(bLock ? TEXT("Lock Movement") : TEXT("Align to Terrain"));
		ForEachActor(Level, [&](AActor* Actor)
		{
			Actor->Modify();
			if (bLock)
				Actor->bLockLocation = !Actor->bLockLocation;
			else
				Actor->bAutoAlignToTerrain = !Actor->bAutoAlignToTerrain;
		});
	}
	else if (ParseCommand(&Command, TEXT("ROTATERANGE")))
	{
		// Each one by another angle between two limits.
		FRotator Low(0, 0, 0), High(0, 0, 0);
		Parse(Command, TEXT("PITCHMIN="), Low.Pitch);
		Parse(Command, TEXT("PITCHMAX="), High.Pitch);
		Parse(Command, TEXT("YAWMIN="), Low.Yaw);
		Parse(Command, TEXT("YAWMAX="), High.Yaw);
		Parse(Command, TEXT("ROLLMIN="), Low.Roll);
		Parse(Command, TEXT("ROLLMAX="), High.Roll);
		const auto Between = [](INT From, INT To) { return From + appRound(appFrand() * (To - From)); };
		const FStep Step(TEXT("Rotate Actors"));
		ForEachActor(Level, [&](AActor* Actor)
		{
			Actor->Modify();
			Actor->Rotation += FRotator(Between(Low.Pitch, High.Pitch), Between(Low.Yaw, High.Yaw), Between(Low.Roll, High.Roll));
			Actor->PostEditMove();
		});
	}
	else if (ParseCommand(&Command, TEXT("SELECT")))
		return ExecSelect(Command, Ar);
	else
		return 0;
	return 1;
	unguard;
}

// Everything that fits is selected and nothing else, or with "ACTOR SELECT INVERT" the other way round.
UBOOL UUnrealEdEngine::ExecSelect(const TCHAR* Command, FOutputDevice& Ar)
{
	guard(UUnrealEdEngine::ExecSelect);
	const TCHAR* const Whole = Command;
	if (ParseCommand(&Command, TEXT("NONE")))
	{
		const FStep Step(TEXT("Select None"));
		SelectNone(Level, 1);
		return 1;
	}
	const auto SelectBy = [&](auto Fits)
	{
		const FStep Step(TEXT("Select Actors"));
		ForEachActor(Level, [&](AActor* Actor)
		{
			const UBOOL bMay = Actor != Level->Actors(0) && Actor != Level->Actors(1) && !Actor->IsHiddenEd() && !Actor->IsA(ACamera::StaticClass());
			SelectActor(Level, Actor, bMay && Fits(Actor), 0);
		}, 0);
		NoteSelectionChange(Level);
	};
	TArray<AActor*> Before;
	ForEachActor(Level, [&](AActor* Actor) { Before.AddItem(Actor); });
	const auto IsLikeBefore = [&](auto Same)
	{
		for (INT Index = 0; Index < Before.Num(); ++Index)
			if (Same(Before(Index)))
				return 1;
		return 0;
	};

	if (ParseCommand(&Command, TEXT("ALL")))
		SelectBy([](AActor*) { return 1; });
	else if (ParseCommand(&Command, TEXT("INVERT")))
		SelectBy([](AActor* Actor) { return !Actor->bSelected; });
	else if (ParseCommand(&Command, TEXT("OFCLASS")) || ParseCommand(&Command, TEXT("MATCHINGCLASS")))
	{
		UClass* Class = NULL;
		ParseObject<UClass>(Command, TEXT("CLASS="), Class, ANY_PACKAGE);
		SelectBy([&](AActor* Actor)
		{
			return Class ? Actor->GetClass() == Class : IsLikeBefore([&](AActor* Other) { return Other->GetClass() == Actor->GetClass(); });
		});
	}
	else if (ParseCommand(&Command, TEXT("OFSUBCLASS")))
	{
		UClass* Class = NULL;
		if (!ParseObject<UClass>(Command, TEXT("CLASS="), Class, ANY_PACKAGE))
			return 0;
		SelectBy([&](AActor* Actor) { return Actor->IsA(Class); });
	}
	else if (ParseCommand(&Command, TEXT("MATCHINGSTATICMESH")))
		SelectBy([&](AActor* Actor)
		{
			return Actor->DrawType == DT_StaticMesh && Actor->StaticMesh && IsLikeBefore([&](AActor* Other) { return Other->StaticMesh == Actor->StaticMesh; });
		});
	else if (ParseCommand(&Command, TEXT("MATCHINGZONE")))
		SelectBy([&](AActor* Actor) { return IsLikeBefore([&](AActor* Other) { return Other->Region.Zone == Actor->Region.Zone; }); });
	else if (ParseCommand(&Command, TEXT("INSIDE")))
	{
		// What is inside of the builder brush.
		FBox Box(0);
		const FCoords ToWorld = Level->Brush()->ToWorld();
		const TTransArray<FPoly>& Polys = Level->Brush()->Brush->Polys->Element;
		for (INT Index = 0; Index < Polys.Num(); ++Index)
			for (INT Corner = 0; Corner < Polys(Index).NumVertices; ++Corner)
				Box += Polys(Index).Vertex[Corner].TransformPointBy(ToWorld);
		SelectBy([&](AActor* Actor)
		{
			for (INT Index = 0; Index < Polys.Num(); ++Index)
				if ((Polys(Index).Normal.TransformVectorBy(ToWorld) | (Actor->Location - Polys(Index).Vertex[0].TransformPointBy(ToWorld))) > 0.f)
					return 0;
			return (INT)(Polys.Num() > 0);
		});
	}
	else
	{
		Command = Whole;
		return 0;
	}
	return 1;
	unguard;
}

UBOOL UUnrealEdEngine::ExecPivot(const TCHAR* Command, FOutputDevice& Ar)
{
	guard(UUnrealEdEngine::ExecPivot);
	if (ParseCommand(&Command, TEXT("HERE")))
		SetPivot(ClickLocation, 0, 0, 0);
	else if (ParseCommand(&Command, TEXT("SNAPPED")))
		SetPivot(ClickLocation, 1, 0, 0);
	else
		return 0;
	EdCallback(EDC_RedrawAllViewports, 0, 0);
	return 1;
	unguard;
}

UBOOL UUnrealEdEngine::ExecMode(const TCHAR* Command, FOutputDevice& Ar)
{
	guard(UUnrealEdEngine::ExecMode);
	// Settings, several at once.
	UBOOL bSetting = 0, bValue = 0;
	INT Number = 0;
	const auto Found = [&](UBOOL bFound) { bSetting |= bFound; return bFound; };
	if (Found(ParseUBOOL(Command, TEXT("GRID="), bValue)))
		Constraints.GridEnabled = bValue;
	if (Found(ParseUBOOL(Command, TEXT("ROTGRID="), bValue)))
		Constraints.RotGridEnabled = bValue;
	if (Found(ParseUBOOL(Command, TEXT("SNAPVERTEX="), bValue)))
		Constraints.SnapVertices = bValue;
	if (Found(ParseUBOOL(Command, TEXT("SELECTIONLOCK="), bValue)))
		GTools.bSelectionLocked = bValue;
	Found(Parse(Command, TEXT("SNAPDIST="), Constraints.SnapDistance));
	Found(Parse(Command, TEXT("SPEED="), MovementSpeed));
	if (bSetting)
	{
		SaveConfig();
		EdCallback(EDC_CamModeChange, 0, Mode);
	}

	static const struct { const TCHAR* Word; INT Mode; } Modes[] =
	{
		{ TEXT("CAMERAMOVE"),	EM_ViewportMove },
		{ TEXT("CAMERAZOOM"),	EM_ViewportZoom },
		{ TEXT("ACTORROTATE"),	EM_ActorRotate },
		{ TEXT("ACTORSCALE"),	EM_ActorSnapScale },
		{ TEXT("ACTORSNAP"),	EM_ActorSnapScale },
		{ TEXT("TEXTUREPAN"),	EM_TexturePan },
		{ TEXT("TEXTUREROTATE"),	EM_TextureRotate },
		{ TEXT("BRUSHCLIP"),	EM_BrushClip },
		{ TEXT("VERTEXEDIT"),	EM_VertexEdit },
		{ TEXT("FACEDRAG"),		EM_FaceDrag },
		{ TEXT("POLYGON"),		EM_Polygon },
		{ TEXT("TERRAINEDIT"),	EM_TerrainEdit },
	};
	for (const auto& Entry : Modes)
		if (ParseCommand(&Command, Entry.Word))
		{
			SetMode(Entry.Mode);
			return 1;
		}
	return bSetting;
	unguard;
}

// Brings the selected actors into all views.
UBOOL UUnrealEdEngine::ExecCamera(const TCHAR* Command, FOutputDevice& Ar)
{
	guard(UUnrealEdEngine::ExecCamera);
	if (!ParseCommand(&Command, TEXT("ALIGN")))
		return 0;
	FName Name = NAME_None;
	Parse(Command, TEXT("NAME="), Name);
	FBox Box(0);
	ForEachActor(Level, [&](AActor* Actor)
	{
		if (Name != NAME_None && Actor->GetFName() != Name)
			return;
		if (UPrimitive* const Primitive = Actor->GetPrimitive())
		{
			const FBox Bounds = Primitive->GetCollisionBoundingBox(Actor);
			if (Bounds.IsValid())
				Box += Bounds;
		}
		Box += Actor->Location;
	}, Name == NAME_None);
	if (!Box.IsValid())
		return 1;
	const FVector Middle = Box.GetCenter();
	const FLOAT Distance = Max(Box.GetExtent().Size() * 2.f, 128.f);
	for (INT Index = 0; Index < Client->Viewports.Num(); ++Index)
	{
		UViewport* const View = Client->Viewports(Index);
		if (!View->Actor)
			continue;
		View->Actor->Location = View->IsOrtho() ? Middle : Middle - View->Actor->Rotation.Vector() * Distance;
		View->DirtyViewport = 1;
	}
	return 1;
	unguard;
}
