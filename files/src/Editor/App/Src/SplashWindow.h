// The picture that is there while the editor starts.
#pragma once

struct SDL_Window;

class FSplashWindow
{
public:
	~FSplashWindow()	{ Close(); }
	void Open();
	void Close();

private:
	SDL_Window*	Window = nullptr;
};
