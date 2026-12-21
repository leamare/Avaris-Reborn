#pragma once

class FMoviePlayer
{
public:
	FMoviePlayer() {}
	virtual ~FMoviePlayer() {}
	virtual int GetWidth() const { return 0; }
	virtual int GetHeight() const { return 0; }
	virtual const void* GetFrameData() const { return 0; }
	virtual int GetRevision() const { return 0; }
	virtual bool HasFrame() const { return false; }
	virtual bool AdvanceFrame(float, bool, bool&) { return false; }
	virtual bool Reset() { return false; }
};
