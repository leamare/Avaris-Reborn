#include "Engine.h"
#include "UnMovieScreen.h"

// The cinematics are wide pictures inside of frames of 640x480. The subtitles are in the black part below.
static const FLOAT FrameWidth = 640.f, FrameHeight = 480.f;
static const FLOAT PictureTop = 96.f, PictureBottom = 384.f, SubtitleBottom = 456.f;

static UMovieMaterial* LoadingMovie = NULL;
static DOUBLE LoadingSince = 0.;
static FString RequestedMovie;

static UFont* GetMovieFont()
{
	static UFont* Font = NULL;
	if( !Font )
	{
		Font = LoadObject<UFont>( NULL, TEXT("T_Fonts2.SuiGeneris_20pt"), NULL, LOAD_NoWarn | LOAD_Quiet, NULL );
		if( Font )
			Font->AddToRoot();
	}
	return Font;
}

// The movies have English subtitles in their pictures. Those of other languages are in Subtitles.<language>, a section
// for each movie: 1=3.67 7.97 Text. A star before the text is for voices of a screen in the background, | begins a new line.
struct FSubtitle
{
	FLOAT Start, End;
	UBOOL Background;
	FString Text;
};
static TArray<FSubtitle> Subtitles;

static void LoadSubtitles( const TCHAR* Filename )
{
	guard(LoadSubtitles);
	Subtitles.Empty();
	FString Name = Filename;
	Name = Name.Mid( Max(Name.InStr(TEXT("/"),1),Name.InStr(TEXT("\\"),1)) + 1 );
	if( Name.InStr(TEXT("."),1) != INDEX_NONE )
		Name = Name.Left( Name.InStr(TEXT("."),1) );
	for( INT i=1; ; i++ )
	{
		const FString Line = Localize( *Name, *FString::Printf(TEXT("%i"),i), TEXT("Subtitles"), UObject::GetLanguage(), 1 );
		FString Start, Rest, End, Text;
		if( !Line.Split(TEXT(" "),&Start,&Rest) || !Rest.Split(TEXT(" "),&End,&Text) )
			break;
		FSubtitle& Subtitle = Subtitles( Subtitles.AddZeroed() );
		Subtitle.Start = appAtof( *Start );
		Subtitle.End = appAtof( *End );
		Subtitle.Background = Text.Left(1) == TEXT("*");
		Subtitle.Text = Subtitle.Background ? Text.Mid(1) : Text;
	}
	unguard;
}

// New profiles have the subtitles off. A player whose language is not spoken needs them.
void FMovieScreen::ChooseSubtitles()
{
	guard(FMovieScreen::ChooseSubtitles);
	const TCHAR* const Language = UObject::GetLanguage();
	UPlayerProfile::StaticClass()->GetDefaultObject<UPlayerProfile>()->bCinematicCaptions =
		GFileManager->FileSize( *FString::Printf(TEXT("%sSubtitles.%s"),UObject::GetLocalizationFolder(),Language) ) > 0 &&
		GFileManager->FileSize( *FString::Printf(TEXT("../Sounds/A_Announcer_%s.xwb"),Language) ) <= 0;
	unguard;
}

// Breaks a text that is too long into lines of about the same length.
static void BreakLines( UFont* Font, const FString& Text, FLOAT MaxWidth, TArray<FString>& Lines )
{
	guard(BreakLines);
	FString Line, Rest = Text;
	if( Text.Split(TEXT("|"),&Line,&Rest) )
	{
		BreakLines( Font, Line, MaxWidth, Lines );
		BreakLines( Font, Rest, MaxWidth, Lines );
		return;
	}
	TArray<FString> Words;
	while( Rest.Split(TEXT(" "),&Line,&Rest) )
		Words.AddItem( Line );
	Words.AddItem( Rest );

	FLOAT Width, Height;
	Font->StrLen( *Text, Width, Height );
	const INT Wanted = appCeil( Width / MaxWidth );
	const INT First = Lines.Num();
	for( FLOAT Limit = Width / Max(Wanted,1); ; Limit += MaxWidth * 0.02f )
	{
		const UBOOL Last = Limit >= MaxWidth;
		Lines.Remove( First, Lines.Num() - First );
		Line = Words(0);
		for( INT i=1; i<Words.Num(); i++ )
		{
			const FString Longer = Line + TEXT(" ") + Words(i);
			Font->StrLen( *Longer, Width, Height );
			if( Width > Min(Limit,MaxWidth) )
			{
				Lines.AddItem( Line );
				Line = Words(i);
			}
			else Line = Longer;
		}
		Lines.AddItem( Line );
		if( Last || Lines.Num() - First <= Wanted )
			return;
	}
	unguard;
}

static void Print( UCanvas* Canvas, UFont* Font, const TCHAR* Text, FLOAT X, FLOAT Y, FLOAT Scale, FColor Color )
{
	Canvas->Style = STY_Alpha;
	Canvas->Color = Color;
	Canvas->CurX = X;
	Canvas->CurY = Y;
	Canvas->ClippedPrint( Font, Scale, Scale, Text );
	Canvas->Flush();
}

// X, Y and Scale are of the frame of 640x480.
static void DrawSubtitles( UCanvas* Canvas, FLOAT Time, FLOAT X, FLOAT Y, FLOAT Scale )
{
	guard(DrawSubtitles);
	UFont* const Font = GetMovieFont();
	if( !Font )
		return;
	FLOAT Width, Height;
	Font->StrLen( TEXT("A"), Width, Height );
	for( INT Background=0; Background<2; Background++ )
		for( INT i=0; i<Subtitles.Num(); i++ )
		{
			const FSubtitle& Subtitle = Subtitles(i);
			if( Subtitle.Background != Background || Time < Subtitle.Start || Time >= Subtitle.End )
				continue;
			const FLOAT LineHeight = Background ? 14.f : 17.f, TextScale = LineHeight / Max( Height, 1.f );
			TArray<FString> Lines;
			BreakLines( Font, Subtitle.Text, 560.f / TextScale, Lines );
			for( INT j=0; j<Lines.Num(); j++, Y += LineHeight * Scale )
			{
				FLOAT LineWidth, Unused;
				Font->StrLen( *Lines(j), LineWidth, Unused );
				Print( Canvas, Font, *Lines(j), X + (FrameWidth - LineWidth*TextScale) * 0.5f * Scale, Y, TextScale * Scale,
					Background ? FColor(150,150,150) : FColor(235,235,235) );
			}
		}
	unguard;
}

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
	Viewport->Canvas->Update();
	// The first look at the movie opens it, its size is only known after that.
	Viewport->RI->SetMaterial( Movie );
	const UBOOL Shown = Movie->LastD3DTexture != 0 && !Movie->bHasError;
	if( Shown )
	{
		const FLOAT Lines = Movie->MaterialVSize() / FrameHeight;
		// Our own subtitles cover those in the picture.
		const FLOAT End = Subtitles.Num() ? Min( Bottom, PictureBottom ) : Bottom;
		Tile.DrawTile( X, Y, X + Width, Y + (End - Top) * Scale, 0.f, Top * Lines, Movie->MaterialUSize(), End * Lines, 1.f / FAR_CLIPPING_PLANE, Movie, FColor(255,255,255) );
		Tile.Flush();
		if( Bottom > End )
			DrawSubtitles( Viewport->Canvas, Time, X, Y + (End + 4.f - Top) * Scale, Scale );
	}
	UFont* const LoadingFont = Text ? GetMovieFont() : NULL;
	if( LoadingFont )
	{
		// It ends where that of the original does.
		FLOAT TextWidth = 0.f, TextHeight = 0.f;
		LoadingFont->StrLen( Text, TextWidth, TextHeight );
		const FLOAT TextScale = Scale * 20.f / Max( TextHeight, 1.f );
		Print( Viewport->Canvas, LoadingFont, Text, X + 598.f * Scale - TextWidth * TextScale, Y + 425.f * Scale, TextScale, FColor(150,150,150) );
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
	const UBOOL Captions = !Viewport->Profile || Viewport->Profile->bCinematicCaptions;
	const FLOAT Top = Cinematic ? PictureTop : 0.f, Bottom = !Cinematic ? FrameHeight : Captions ? SubtitleBottom : PictureBottom;
	if( Cinematic && Captions )
		LoadSubtitles( Filename );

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
	Subtitles.Empty();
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
