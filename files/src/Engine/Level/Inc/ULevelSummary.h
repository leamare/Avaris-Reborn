// ULevelSummary: what the menus show about a map without loading all of it.

	ULevelSummary() {}

	// UObject interface.
	void PostLoad()
	{
		Super::PostLoad();
		const TCHAR* const Translated = Localize(TEXT("LevelInfo0"), TEXT("Title"), GetOuter()->GetName(), UObject::GetLanguage(), 1);
		if (*Translated)
			Title = Translated;
	}
