#include "Engine.h"
#include "UnMovieScreen.h"

// The cinematics are wide pictures inside of frames of 640x480. The subtitles are in the black part below.
static const FLOAT FrameWidth = 640.f, FrameHeight = 480.f;
static const FLOAT PictureTop = 96.f, PictureBottom = 384.f, SubtitleBottom = 456.f;

static UMovieMaterial* LoadingMovie = NULL;
static UFont* LoadingFont = NULL;
static DOUBLE LoadingSince = 0.;
static FString RequestedMovie;

UMovieMaterial* FMovieScreen::CreateMovie( const TCHAR* Filename )
{
	guard(FMovieScreen::CreateMovie);
	UMovieMaterial* Movie = ConstructObject<UMovieMaterial>( UMovieMaterial::StaticClass() );
	Movie->MovieFileName = Filename;
	Movie->LoadingFallback = Movie->DefaultMaterial;
	Movie->AddToRoot();
	return Movie;
	unguard;
}

// Movies have the whole window, also if the players share it.
struct FWholeWindow
{
	FWholeWindow( UViewport* InViewport )
	:	Viewport(InViewport), OffsetX(InViewport->OffsetX), OffsetY(InViewport->OffsetY), SizeX(InViewport->SizeX), SizeY(InViewport->SizeY)
	{
		USplitScreenMgr* const SplitScreen = Viewport->GetOuterUClient()->GetSplitScreenMgr();
		if( SplitScreen && SplitScreen->NumActiveSplitViews() > 1 )
		{
			Viewport->OffsetX = Viewport->OffsetY = 0;
			Viewport->GetOuterUClient()->GetInitScreenSize( Viewport->SizeX, Viewport->SizeY );
		}
	}
	~FWholeWindow()
	{
		Viewport->OffsetX = OffsetX;
		Viewport->OffsetY = OffsetY;
		Viewport->SizeX = SizeX;
		Viewport->SizeY = SizeY;
	}
	UViewport* Viewport;
	INT OffsetX, OffsetY, SizeX, SizeY;
};

// Shows the part of the movie between these lines as large as it fits. Returns 0 if there is no picture any more.
UBOOL FMovieScreen::Draw( UViewport* Viewport, UMovieMaterial* Movie, FLOAT Time, FLOAT Top, FLOAT Bottom, const TCHAR* Text )
{
	guard(FMovieScreen::Draw);
	if( Viewport->PendingFrame )
		Viewport->Present();
	const FWholeWindow WholeWindow( Viewport );
	if( !Viewport->Lock() )
		return 1;

	Viewport->MovieTime = Time;
	Viewport->RI->Clear( 1, FColor(0,0,0), 1, 1.f );
	const FLOAT Scale = Min( Viewport->SizeX / FrameWidth, Viewport->SizeY / (Bottom - Top) );
	const FLOAT Width = FrameWidth * Scale, Height = (Bottom - Top) * Scale;
	const FLOAT X = appRound( (Viewport->SizeX - Width) * 0.5f ), Y = appRound( (Viewport->SizeY - Height) * 0.5f );
	FCanvasUtil Tile( &Viewport->RenderTarget, Viewport->RI );
	// The first look at the movie opens it, its size is only known after that.
	Viewport->RI->SetMaterial( Movie );
	const UBOOL Shown = Movie->LastD3DTexture != 0 && !Movie->bHasError;
	if( Shown )
	{
		const FLOAT Lines = Movie->MaterialVSize() / FrameHeight;
		Tile.DrawTile( X, Y, X + Width, Y + Height, 0.f, Top * Lines, Movie->MaterialUSize(), Bottom * Lines, 1.f / FAR_CLIPPING_PLANE, Movie, FColor(255,255,255) );
		Tile.Flush();
	}
	if( Text && LoadingFont )
	{
		// It ends where that of the original does.
		FLOAT TextWidth = 0.f, TextHeight = 0.f;
		LoadingFont->StrLen( Text, TextWidth, TextHeight );
		const FLOAT TextScale = Scale * 20.f / Max( TextHeight, 1.f );
		Tile.CanvasToScreen = FScaleMatrix( FVector(TextScale,TextScale,1.f) ) *
			FTranslationMatrix( FVector(X + 598.f * Scale - TextWidth * TextScale, Y + 425.f * Scale, 0.f) ) * Tile.CanvasToScreen;
		Tile.DrawString( 0, 0, Text, LoadingFont, FColor(150,150,150) );
		Tile.Flush();
	}
	Viewport->MovieTime = -1.f;
	Viewport->Unlock();
	Viewport->Present();
	return Shown;
	unguard;
}

void FMovieScreen::PlayCinematic( UViewport* Viewport, UAudioSubsystem* Audio, const FURL& URL, const TCHAR* Option )
{
	guard(FMovieScreen::PlayCinematic);
	const TCHAR* Name = URL.GetOption( Option, NULL );
	if( !Name )
		return;
	if( *Name == '=' )
		Name++;
	if( !*Name || ParseParam( appCmdLine(), TEXT("novid") ) )
		return;

	FString Filename = FString::Printf( TEXT("../Movies/%s"), Name );
	if( Filename.InStr( TEXT(".xmv") ) == INDEX_NONE )
		Filename += TEXT(".xmv");
	Play( Viewport, Audio, *Filename );
	unguard;
}

void FMovieScreen::Request( const TCHAR* Filename )
{
	RequestedMovie = Filename;
}

void FMovieScreen::PlayRequested( UViewport* Viewport, UAudioSubsystem* Audio )
{
	guard(FMovieScreen::PlayRequested);
	if( !RequestedMovie.Len() )
		return;
	const FString Filename = RequestedMovie;
	RequestedMovie = TEXT("");
	Play( Viewport, Audio, *Filename );
	unguard;
}

void FMovieScreen::Play( UViewport* Viewport, UAudioSubsystem* Audio, const TCHAR* Filename )
{
	guard(FMovieScreen::Play);
	if( !Viewport || !Viewport->Actor )
		return;
	debugf( TEXT("Playing movie %s"), Filename );

	// Credits, trailers and logos fill their frame.
	const UBOOL Cinematic = FString(Filename).Caps().InStr( TEXT("_ASC") ) != INDEX_NONE;
	const UBOOL Subtitles = !Viewport->Profile || Viewport->Profile->bCinematicCaptions;
	const FLOAT Top = Cinematic ? PictureTop : 0.f, Bottom = !Cinematic ? FrameHeight : Subtitles ? SubtitleBottom : PictureBottom;

	if( Audio )
		Audio->NotifyPauseChange( 1 );
	UMovieMaterial* Movie = CreateMovie( Filename );
	Movie->bEnableAudio = 1;
	// The first look opens the movie and starts its sound, the time counts from there.
	UBOOL Shown = Draw( Viewport, Movie, 0.f, Top, Bottom, NULL );
	const DOUBLE Start = appSeconds();
	while( Shown && !Viewport->SkipsMovie() && !GIsRequestingExit )
	{
		appSleep( 0.004f );
		Shown = Draw( Viewport, Movie, appSeconds() - Start, Top, Bottom, NULL );
	}
	Movie->Dispose();
	Movie->RemoveFromRoot();
	if( Audio )
		Audio->NotifyPauseChange( 0 );
	unguard;
}

void FMovieScreen::ForgetCinematics( FURL& URL )
{
	guard(FMovieScreen::ForgetCinematics);
	for( INT i=URL.Op.Num()-1; i>=0; i-- )
		if( appStrnicmp( *URL.Op(i), TEXT("StartCinematic="), 15 ) == 0 || appStrnicmp( *URL.Op(i), TEXT("EndCinematic="), 13 ) == 0 )
			URL.Op.Remove( i );
	unguard;
}

void FMovieScreen::DrawLoading( UViewport* Viewport )
{
	guard(FMovieScreen::DrawLoading);
	FString Text = FString::Printf( LocalizeProgress(TEXT("Loading"),TEXT("Core")), TEXT("") ).Caps();
	while( Text.Len() && Text.Right(1) == TEXT(" ") )
		Text = Text.Left( Text.Len() - 1 );
	Draw( Viewport, LoadingMovie, appSeconds() - LoadingSince, 0.f, FrameHeight, *(Text + TEXT("...")) );
	unguard;
}

void FMovieScreen::BeginLoading( UViewport* Viewport )
{
	guard(FMovieScreen::BeginLoading);
	if( !Viewport || !Viewport->Actor || !Viewport->RenDev )
		return;
	if( !LoadingMovie )
	{
		LoadingMovie = CreateMovie( TEXT("../Textures/Movies/UI_LoadingMovie.xmv") );
		LoadingMovie->bPlayLooping = 1;
		LoadingFont = LoadObject<UFont>( NULL, TEXT("T_Fonts2.SuiGeneris_20pt"), NULL, LOAD_NoWarn | LOAD_Quiet, NULL );
		if( LoadingFont )
			LoadingFont->AddToRoot();
	}
	LoadingMovie->bReset = 1;
	LoadingSince = appSeconds();
	DrawLoading( Viewport );
	unguard;
}

void FMovieScreen::EndLoading( UViewport* Viewport, UBOOL Wait )
{
	guard(FMovieScreen::EndLoading);
	if( !LoadingMovie || !LoadingSince )
		return;
	FLOAT Seconds = 1.f;
	GConfig->GetFloat( TEXT("Engine.GameEngine"), TEXT("LoadingScreenSeconds"), Seconds );
	while( Wait && Viewport && Viewport->Actor && !GIsRequestingExit && appSeconds() - LoadingSince < Seconds && !Viewport->SkipsMovie() )
	{
		DrawLoading( Viewport );
		appSleep( 0.004f );
	}
	LoadingMovie->Dispose();
	LoadingSince = 0.;
	unguard;
}
