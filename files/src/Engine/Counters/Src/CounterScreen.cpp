// The pages of the console command STAT.
#include "Engine.h"
#include "UnNet.h"
#include "CounterTable.h"

namespace
{

// Writes lines from top to bottom, and goes on in a new column.
class FPage
{
public:
	FPage(UViewport* InViewport, FColor InColor) : Viewport(InViewport), Canvas(InViewport->Canvas), Color(InColor), X(8.f)
	{
		Canvas->CurY = Top;
	}

	void Line(const FString& Text)
	{
		if (Canvas->CurY + 32.f >= Viewport->SizeY)
		{
			X += 200.f;
			Canvas->CurY = Top;
		}
		Canvas->CurX = X;
		Canvas->Color = Color;
		Canvas->WrappedPrintf(Canvas->TinyFont, 0, TEXT("%s"), *Text);
	}

	void Headline(const TCHAR* Name)
	{
		FString Text = FString::Printf(TEXT("- %s "), Name);
		while (Text.Len() < 17)
			Text += TEXT("-");
		const FColor Before = Color;
		Canvas->CurY += 4.f;
		Color = FColor(255, 0, 0);
		Line(Text);
		Color = Before;
	}

private:
	static constexpr FLOAT Top = 8.f;

	UViewport*	Viewport;
	UCanvas*	Canvas;
	FColor		Color;
	FLOAT		X;
};

FString TimeLine(FLOAT Milliseconds, const TCHAR* Label)
{
	return FString::Printf(TEXT("%2.2f %s ms"), Milliseconds, Label);
}

// The most important ones, with names that need no headline.
const struct { INT Counter; const TCHAR* Label; } Summary[] =
{
	{ FEngineStats::STATS_StaticMesh_Triangles,				TEXT("StaticMesh triangles") },
	{ FEngineStats::STATS_Frame_TotalCycles,				TEXT("Frame") },
	{ FEngineStats::STATS_BSP_Triangles,					TEXT("BSP triangles") },
	{ FEngineStats::STATS_Visibility_TraverseCycles,		TEXT("BSP traverse") },
	{ FEngineStats::STATS_Visibility_VisibleObjects,		TEXT("Visible objects") },
	{ FEngineStats::STATS_HWOcclusion_OcclusionTestCycles,	TEXT("Occlusion tests") },
	{ FEngineStats::STATS_HWOcclusion_OcclusionTests,		TEXT("Occlusion tests") },
	{ FEngineStats::STATS_HWOcclusion_WaitingTests,			TEXT("Waiting occlusion tests") },
	{ FEngineStats::STATS_HWOcclusion_OccludedObjects,		TEXT("Occluded objects") },
};

void DrawFrameRate(UViewport* Viewport, FLOAT FrameTime, FLOAT SmoothTime)
{
	const INT Now = FrameTime > 0.f ? INT(1.f / FrameTime) : 0, Usual = SmoothTime > 0.f ? INT(1.f / SmoothTime) : 0;
	UCanvas* const Canvas = Viewport->Canvas;
	const FString Lines[2] = { FString::Printf(TEXT("%i cur FPS"), Now), FString::Printf(TEXT("%i avg FPS"), Usual) };

	FLOAT Width, Height;
	Canvas->CurX = Canvas->CurY = 0.f;
	Canvas->WrappedStrLenf(Canvas->MedFont, Width, Height, TEXT("%s"), *Lines[1]);
	Canvas->Color = Usual < 20 ? FColor(255, 0, 0) : Usual < 30 ? FColor(255, 0, 255) : Usual < 40 ? FColor(255, 255, 0) : FColor(0, 255, 0);
	Canvas->CurY = 96.f;
	for (INT i = 0; i < 2; ++i)
	{
		Canvas->CurX = Viewport->SizeX - Width - 16.f;
		Canvas->WrappedPrintf(Canvas->MedFont, 0, TEXT("%s"), *Lines[i]);
	}
}

} // namespace

void FStats::CountConnections(const UNetDriver* Driver)
{
	guard(FStats::CountConnections);

	const auto Set = [this](INT Counter, DWORD Count) { Current[Counter] = Count; };
	const auto Count = [this](const UNetConnection* Connection)
	{
		DWORD NumChannels = 0;
		for (INT i = 0; i < UNetConnection::MAX_CHANNELS; ++i)
			NumChannels += Connection->Channels[i] != NULL;
		const struct { INT Counter; FLOAT Value; } Counts[] =
		{
			{ FEngineStats::STATS_Net_Ping,				1000.f * Connection->BestLag },
			{ FEngineStats::STATS_Net_Channels,			FLOAT(NumChannels) },
			{ FEngineStats::STATS_Net_InUnordered,		FLOAT(Connection->InOrder) },
			{ FEngineStats::STATS_Net_OutUnordered,		FLOAT(Connection->OutOrder) },
			{ FEngineStats::STATS_Net_InPacketLoss,		FLOAT(Connection->InLoss) },
			{ FEngineStats::STATS_Net_OutPacketLoss,	FLOAT(Connection->OutLoss) },
			{ FEngineStats::STATS_Net_InPackets,		FLOAT(Connection->InPackets) },
			{ FEngineStats::STATS_Net_OutPackets,		FLOAT(Connection->OutPackets) },
			{ FEngineStats::STATS_Net_InBunches,		FLOAT(Connection->InBunches) },
			{ FEngineStats::STATS_Net_OutBunches,		FLOAT(Connection->OutBunches) },
			{ FEngineStats::STATS_Net_InBytes,			FLOAT(Connection->InRate) },
			{ FEngineStats::STATS_Net_OutBytes,			FLOAT(Connection->OutRate) },
			{ FEngineStats::STATS_Net_Speed,			FLOAT(Connection->CurrentNetSpeed) },
		};
		for (INT i = 0; i < ARRAY_COUNT(Counts); ++i)
			Current[Counts[i].Counter] += appTrunc(Max(Counts[i].Value, 0.f));
		DWORD& Most = Current[FEngineStats::STATS_Net_MaxChannels];
		Most = Max(Most, NumChannels);
	};

	// All connections of a server together. The largest number of channels is that since the page is shown.
	for (INT i = FEngineStats::STATS_Net_Ping; i <= FEngineStats::STATS_Net_Speed; ++i)
		Set(i, 0);
	Set(FEngineStats::STATS_Net_MaxChannels, Last[FEngineStats::STATS_Net_MaxChannels]);
	if (Driver->ServerConnection)
		Count(Driver->ServerConnection);
	else
		for (INT i = 0; i < Driver->ClientConnections.Num(); ++i)
			Count(Driver->ClientConnections(i));
	Current[FEngineStats::STATS_Net_Ping] /= Max(Driver->ClientConnections.Num(), 1);

	unguard;
}

void FStats::Render(UViewport* Viewport, UEngine* Engine)
{
	guard(FStats::Render);

	const FLOAT Time = Last[FEngineStats::STATS_Frame_TotalCycles] * GSecondsPerCycle;
	FrameTime = FrameTime ? FrameTime * 0.98f + Time * 0.02f : Time;
	if (Engine->bShowFrameRate)
		DrawFrameRate(Viewport, Time, FrameTime);

	FPage Page(Viewport, FColor(255, 255, 255));
	const UBOOL Shown[] = { Engine->bShowRenderStats, Engine->bShowGameStats, Engine->bShowCanvasStats, Engine->bShowNetStats };
	const TCHAR* Section = NULL;
	for (INT i = 0; i < FEngineStats::STATS_Count; ++i)
	{
		const FCounterInfo& Info = GCounters[i];
		if (!Shown[Info.Page])
			continue;
		if (!Section || appStrcmp(Section, Info.Section))
			Page.Headline(Section = Info.Section);

		if (Info.Unit == STATUNIT_IN)
		{
			Page.Line(FString::Printf(TEXT("In: %u, Out: %u %s"), Last[i], Last[i + 1], Info.Label));
			++i;
		}
		else if (Info.IsTime())
			Page.Line(TimeLine(Info.Unit == STATUNIT_SMOOTH ? Average[i] * GSecondsPerCycle * 1000.f : ValueOf(i, Last[i]), Info.Label));
		else
			Page.Line(FString::Printf(TEXT("%u %s"), Last[i], Info.Label));

		// How much of the particles the level allows at the moment.
		if (i == FEngineStats::STATS_Particle_RenderCycles && Viewport->Actor && Viewport->Actor->Level)
			Page.Line(FString::Printf(TEXT("(%0.2f) %0.2f Atten%%"), Viewport->Actor->Level->DynamicParticleAtten, Viewport->Actor->Level->SpawnParticleAtten));
	}

	if (Engine->bShowStatsSummary)
	{
		Page.Headline(TEXT("Summary"));
		for (INT i = 0; i < ARRAY_COUNT(Summary); ++i)
		{
			const INT Counter = Summary[i].Counter;
			Page.Line(GCounters[Counter].IsTime() ? TimeLine(ValueOf(Counter, Last[Counter]), Summary[i].Label)
				: FString::Printf(TEXT("%u %s"), Last[Counter], Summary[i].Label));
		}
	}

	// For the next frame.
	if (Engine->bShowNetStats && Viewport->Actor && Viewport->Actor->XLevel && Viewport->Actor->XLevel->NetDriver)
		CountConnections(Viewport->Actor->XLevel->NetDriver);

	unguard;
}

void FStats::RenderSlowest(UViewport* Viewport, FLOAT Milliseconds)
{
	guard(FStats::RenderSlowest);

	FPage Page(Viewport, FColor(255, 255, 0));
	for (INT i = 0; i < FEngineStats::STATS_Count; ++i)
		if (GCounters[i].IsTime() && ValueOf(i, Last[i]) >= Milliseconds)
			Page.Line(TimeLine(ValueOf(i, Last[i]), *NameOf(i)));

	unguard;
}
