#pragma once

#include "MoviePlayer.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

struct AVCodecContext;
struct AVFormatContext;
struct AVFrame;
struct AVIOContext;
struct AVPacket;
struct SwsContext;

class FFMpegMoviePlayer : public FMoviePlayer
{
public:
	FFMpegMoviePlayer() = default;
	~FFMpegMoviePlayer() override;
	FFMpegMoviePlayer(const FFMpegMoviePlayer&) = delete;
	FFMpegMoviePlayer& operator=(const FFMpegMoviePlayer&) = delete;

	bool OpenFile(const char* Filename, bool Loop);
	bool OpenMemory(const void* Data, size_t Size, bool Loop);
	const char* GetError() const { return Error.c_str(); }
	int GetWidth() const override { return Width; }
	int GetHeight() const override { return Height; }
	const void* GetFrameData() const override { return FrameReady || KeepsLastFrame() ? Pixels.data() : nullptr; }
	int GetRevision() const override { return Revision; }
	bool HasFrame() const override { return FrameReady; }
	// The last picture stays when the movie is over.
	bool KeepsLastFrame() const { return Ended && Error.empty() && Revision; }
	bool AdvanceFrame(float TimeSeconds, bool ManualFramerate, bool& Finished) override;
	bool Reset() override;

private:
	AVFormatContext* Format = nullptr;
	AVCodecContext* Codec = nullptr;
	AVIOContext* IO = nullptr;
	AVFrame* NextFrame = nullptr;
	AVPacket* Packet = nullptr;
	SwsContext* Scale = nullptr;
	std::string Filename;
	std::string Error;
	const uint8_t* MemoryData = nullptr;
	size_t MemorySize = 0;
	size_t MemoryOffset = 0;
	std::vector<uint8_t> Pixels;
	int Width = 0;
	int Height = 0;
	int Revision = 0;
	int VideoStream = -1;
	bool Loop = false;
	bool Draining = false;
	bool HasPending = false;
	bool FrameReady = false;
	bool Started = false;
	bool Ended = false;
	bool EndNotified = false;
	double PendingTime = 0.0;
	double LastTime = -1.0;
	double StartTime = 0.0;

	bool OpenInput();
	void Close();
	bool DecodeNext(double TimeSeconds);
	bool StorePending();
	bool Fail(const std::string& Message);
	static int ReadMemory(void* Opaque, uint8_t* Buffer, int Size);
	static int64_t SeekMemory(void* Opaque, int64_t Offset, int Whence);
};

std::string ResolveMoviePath(const std::string& Filename);
