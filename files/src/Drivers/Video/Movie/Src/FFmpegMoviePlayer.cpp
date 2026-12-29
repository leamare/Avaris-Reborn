#include "FFmpegMoviePlayer.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <limits>

#include "FFmpegLoader.h"

#define avformat_alloc_context FFmpegLibrary().avformat_alloc_context
#define avformat_open_input FFmpegLibrary().avformat_open_input
#define avformat_find_stream_info FFmpegLibrary().avformat_find_stream_info
#define avformat_close_input FFmpegLibrary().avformat_close_input
#define av_find_best_stream FFmpegLibrary().av_find_best_stream
#define avio_alloc_context FFmpegLibrary().avio_alloc_context
#define avio_context_free FFmpegLibrary().avio_context_free
#define avcodec_find_decoder FFmpegLibrary().avcodec_find_decoder
#define avcodec_alloc_context3 FFmpegLibrary().avcodec_alloc_context3
#define avcodec_parameters_to_context FFmpegLibrary().avcodec_parameters_to_context
#define avcodec_open2 FFmpegLibrary().avcodec_open2
#define avcodec_free_context FFmpegLibrary().avcodec_free_context
#define avcodec_send_packet FFmpegLibrary().avcodec_send_packet
#define avcodec_receive_frame FFmpegLibrary().avcodec_receive_frame
#define avcodec_flush_buffers FFmpegLibrary().avcodec_flush_buffers
#define av_frame_alloc FFmpegLibrary().av_frame_alloc
#define av_frame_free FFmpegLibrary().av_frame_free
#define av_frame_unref FFmpegLibrary().av_frame_unref
#define av_packet_alloc FFmpegLibrary().av_packet_alloc
#define av_packet_free FFmpegLibrary().av_packet_free
#define av_packet_unref FFmpegLibrary().av_packet_unref
#define av_read_frame FFmpegLibrary().av_read_frame
#define av_seek_frame FFmpegLibrary().av_seek_frame
#define av_malloc FFmpegLibrary().av_malloc
#define av_free FFmpegLibrary().av_free
#define av_strerror FFmpegLibrary().av_strerror
#define sws_getContext FFmpegLibrary().sws_getContext
#define sws_freeContext FFmpegLibrary().sws_freeContext
#define sws_scale FFmpegLibrary().sws_scale

namespace
{
	std::atomic<uint32_t> NextMovieRevision{1};

	std::string FFmpegError(int Result)
	{
		char Text[AV_ERROR_MAX_STRING_SIZE]{};
		return av_strerror(Result, Text, sizeof(Text)) == 0 ? Text : "FFmpeg error";
	}
}

FFMpegMoviePlayer::~FFMpegMoviePlayer()
{
	Close();
}

void FFMpegMoviePlayer::Close()
{
	if (Scale)
		sws_freeContext(Scale);
	Scale = nullptr;
	if (Codec)
		avcodec_free_context(&Codec);
	if (Format)
		avformat_close_input(&Format);
	if (IO)
	{
		av_free(IO->buffer);
		avio_context_free(&IO);
	}
	if (NextFrame)
		av_frame_free(&NextFrame);
	if (Packet)
		av_packet_free(&Packet);
	VideoStream = -1;
	Width = Height = 0;
	Pixels.clear();
	MemoryOffset = 0;
	Draining = HasPending = FrameReady = Started = Ended = EndNotified = false;
	PendingTime = StartTime = 0.0;
	LastTime = -1.0;
}

bool FFMpegMoviePlayer::Fail(const std::string& Message)
{
	Error = Message;
	FrameReady = false;
	Ended = true;
	return false;
}

bool FFMpegMoviePlayer::OpenFile(const char* InFilename, bool InLoop)
{
	Close();
	Filename = InFilename ? InFilename : "";
	MemoryData = nullptr;
	MemorySize = 0;
	Loop = InLoop;
	Revision = 0;
	return OpenInput();
}

bool FFMpegMoviePlayer::OpenMemory(const void* Data, size_t Size, bool InLoop)
{
	Close();
	MemoryData = static_cast<const uint8_t*>(Data);
	MemorySize = Size;
	Filename.clear();
	Loop = InLoop;
	Revision = 0;
	return OpenInput();
}

int FFMpegMoviePlayer::ReadMemory(void* Opaque, uint8_t* Buffer, int Size)
{
	FFMpegMoviePlayer* Player = static_cast<FFMpegMoviePlayer*>(Opaque);
	if (!Player || !Buffer || Size < 0 || Player->MemoryOffset >= Player->MemorySize)
		return AVERROR_EOF;
	const int Amount = static_cast<int>(std::min(static_cast<size_t>(Size), Player->MemorySize - Player->MemoryOffset));
	memcpy(Buffer, Player->MemoryData + Player->MemoryOffset, Amount);
	Player->MemoryOffset += Amount;
	return Amount;
}

int64_t FFMpegMoviePlayer::SeekMemory(void* Opaque, int64_t Offset, int Whence)
{
	FFMpegMoviePlayer* Player = static_cast<FFMpegMoviePlayer*>(Opaque);
	if (!Player)
		return AVERROR(EINVAL);
	if (Whence == AVSEEK_SIZE)
		return static_cast<int64_t>(Player->MemorySize);
	int64_t Position = 0;
	switch (Whence & ~AVSEEK_FORCE)
	{
	case SEEK_SET: Position = Offset; break;
	case SEEK_CUR: Position = static_cast<int64_t>(Player->MemoryOffset) + Offset; break;
	case SEEK_END: Position = static_cast<int64_t>(Player->MemorySize) + Offset; break;
	default: return AVERROR(EINVAL);
	}
	if (Position < 0 || Position > static_cast<int64_t>(Player->MemorySize))
		return AVERROR(EINVAL);
	Player->MemoryOffset = static_cast<size_t>(Position);
	return Position;
}

bool FFMpegMoviePlayer::OpenInput()
{
	Close();
	Error.clear();
	if (MemoryData && !MemorySize)
		return Fail("Movie memory is empty");
	if (!MemoryData && Filename.empty())
		return Fail("Movie filename is empty");
	if (!FFmpegLibrary().Ready)
		return Fail(FFmpegLibrary().Error);
	Format = avformat_alloc_context();
	if (!Format)
		return Fail("Unable to allocate the movie container");
	if (MemoryData)
	{
		constexpr int BufferSize = 32768;
		uint8_t* Buffer = static_cast<uint8_t*>(av_malloc(BufferSize));
		if (!Buffer)
			return Fail("Unable to allocate movie input buffering");
		IO = avio_alloc_context(Buffer, BufferSize, 0, this, &ReadMemory, nullptr, &SeekMemory);
		if (!IO)
		{
			av_free(Buffer);
			return Fail("Unable to create the memory movie reader");
		}
		Format->pb = IO;
		Format->flags |= AVFMT_FLAG_CUSTOM_IO;
	}
	Format->max_analyze_duration = AV_TIME_BASE;
	int Result = avformat_open_input(&Format, MemoryData ? "" : Filename.c_str(), nullptr, nullptr);
	if (Result < 0)
		return Fail("Unable to open movie: " + FFmpegError(Result));
	Result = avformat_find_stream_info(Format, nullptr);
	if (Result < 0)
		return Fail("Unable to read movie streams: " + FFmpegError(Result));
	VideoStream = av_find_best_stream(Format, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
	if (VideoStream < 0)
		return Fail("Movie has no video stream");
	const AVCodec* Decoder = avcodec_find_decoder(Format->streams[VideoStream]->codecpar->codec_id);
	if (!Decoder)
		return Fail("Movie codec is not supported by this FFmpeg build");
	Codec = avcodec_alloc_context3(Decoder);
	NextFrame = av_frame_alloc();
	Packet = av_packet_alloc();
	if (!Codec || !NextFrame || !Packet)
		return Fail("Unable to allocate the movie decoder");
	Codec->pkt_timebase = Format->streams[VideoStream]->time_base;
	Result = avcodec_parameters_to_context(Codec, Format->streams[VideoStream]->codecpar);
	if (Result < 0)
		return Fail("Unable to read the movie codec parameters: " + FFmpegError(Result));
	Result = avcodec_open2(Codec, Decoder, nullptr);
	if (Result < 0)
		return Fail("Unable to open the movie codec: " + FFmpegError(Result));
	Width = Codec->width;
	Height = Codec->height;
	if (Width <= 0 || Height <= 0 || static_cast<int64_t>(Width) * Height > std::numeric_limits<int>::max() / 4)
		return Fail("Movie frame dimensions are invalid");
	Scale = sws_getContext(Width, Height, Codec->pix_fmt, Width, Height, AV_PIX_FMT_BGRA, SWS_BILINEAR, nullptr, nullptr, nullptr);
	if (!Scale)
		return Fail("Unable to convert movie frames to BGRA");
	Pixels.resize(static_cast<size_t>(Width) * Height * 4);
	return true;
}

bool FFMpegMoviePlayer::Reset()
{
	return OpenInput();
}

bool FFMpegMoviePlayer::DecodeNext(double TimeSeconds)
{
	int Restarts = 0;
	while (true)
	{
		if (!Draining)
		{
			const int ReadResult = av_read_frame(Format, Packet);
			if (ReadResult == AVERROR_EOF)
			{
				Draining = true;
				const int Result = avcodec_send_packet(Codec, nullptr);
				if (Result < 0 && Result != AVERROR_EOF)
					return Fail("Unable to drain the movie decoder: " + FFmpegError(Result));
			}
			else if (ReadResult < 0)
			{
				return Fail("Unable to read the movie: " + FFmpegError(ReadResult));
			}
			else
			{
				if (Packet->stream_index == VideoStream)
				{
					const int SendResult = avcodec_send_packet(Codec, Packet);
					av_packet_unref(Packet);
					if (SendResult < 0 && SendResult != AVERROR(EAGAIN))
						return Fail("Unable to decode a movie packet: " + FFmpegError(SendResult));
					const int ReceiveResult = avcodec_receive_frame(Codec, NextFrame);
					if (ReceiveResult == 0)
					{
						const int64_t Timestamp = NextFrame->best_effort_timestamp;
						if (Timestamp == AV_NOPTS_VALUE)
							PendingTime = LastTime < 0.0 ? 0.0 : LastTime + 1.0 / 30.0;
						else
							PendingTime = Timestamp * av_q2d(Format->streams[VideoStream]->time_base);
						LastTime = PendingTime;
						HasPending = true;
						return true;
					}
					if (ReceiveResult == AVERROR_EOF)
						Draining = true;
					else if (ReceiveResult != AVERROR(EAGAIN))
						return Fail("Unable to receive a movie frame: " + FFmpegError(ReceiveResult));
				}
				else
				{
					av_packet_unref(Packet);
				}
			}
		}
		if (Draining)
		{
			const int ReceiveResult = avcodec_receive_frame(Codec, NextFrame);
			if (ReceiveResult == 0)
			{
				const int64_t Timestamp = NextFrame->best_effort_timestamp;
				PendingTime = Timestamp == AV_NOPTS_VALUE ? (LastTime < 0.0 ? 0.0 : LastTime + 1.0 / 30.0) : Timestamp * av_q2d(Format->streams[VideoStream]->time_base);
				LastTime = PendingTime;
				HasPending = true;
				return true;
			}
			if (ReceiveResult == AVERROR(EAGAIN))
			{
				Draining = false;
				continue;
			}
			if (ReceiveResult != AVERROR_EOF)
				return Fail("Unable to finish the movie: " + FFmpegError(ReceiveResult));
			if (!Loop)
			{
				Ended = true;
				return false;
			}
			if (++Restarts > 1)
				return Fail("Movie has no decodable frames");
			const int SeekResult = av_seek_frame(Format, VideoStream, 0, AVSEEK_FLAG_BACKWARD);
			if (SeekResult < 0)
			{
				// The XMV demuxer cannot seek; reopen the movie from the start instead.
				if (!OpenInput())
					return false;
				Started = true;
			}
			else
				avcodec_flush_buffers(Codec);
			Draining = false;
			LastTime = -1.0;
			StartTime = TimeSeconds;
		}
	}
}

bool FFMpegMoviePlayer::StorePending()
{
	uint8_t* Destination[] = {Pixels.data(), nullptr, nullptr, nullptr};
	int Stride[] = {Width * 4, 0, 0, 0};
	if (sws_scale(Scale, NextFrame->data, NextFrame->linesize, 0, Height, Destination, Stride) != Height)
		return Fail("Unable to convert a movie frame");
	av_frame_unref(NextFrame);
	HasPending = false;
	FrameReady = true;
	Revision = static_cast<int>(NextMovieRevision.fetch_add(1, std::memory_order_relaxed));
	return true;
}

bool FFMpegMoviePlayer::AdvanceFrame(float TimeSeconds, bool ManualFramerate, bool& Finished)
{
	Finished = false;
	if (Ended)
	{
		FrameReady = false;
		if (!EndNotified)
		{
			Finished = Error.empty();
			EndNotified = true;
		}
		return false;
	}
	if (!Started)
	{
		Started = true;
		StartTime = TimeSeconds;
	}
	bool StoredFrame = false;
	while (true)
	{
		if (!HasPending && !DecodeNext(TimeSeconds))
			break;
		if (!ManualFramerate && FrameReady && PendingTime > TimeSeconds - StartTime)
			break;
		if (!StorePending())
			break;
		StoredFrame = true;
		if (ManualFramerate)
			break;
	}
	if (Ended)
	{
		if (StoredFrame && FrameReady && Error.empty())
			return true;
		FrameReady = false;
		if (!EndNotified)
		{
			Finished = Error.empty();
			EndNotified = true;
		}
	}
	return FrameReady;
}

// The textures name some folders in lower case, which the disc of the console did not mind.
static std::filesystem::path FindIgnoringCase(const std::filesystem::path& Path)
{
	namespace fs = std::filesystem;
	std::error_code Error;
	if (fs::exists(Path, Error) || !Path.has_relative_path())
		return Path;
	const auto Lower = [](std::string Text)
	{
		std::transform(Text.begin(), Text.end(), Text.begin(), [](unsigned char Letter) { return Letter >= 'A' && Letter <= 'Z' ? Letter + 32 : Letter; });
		return Text;
	};
	const fs::path Folder = FindIgnoringCase(Path.parent_path());
	const std::string Wanted = Lower(Path.filename().string());
	for (fs::directory_iterator Entry(Folder, Error), End; !Error && Entry != End; Entry.increment(Error))
		if (Lower(Entry->path().filename().string()) == Wanted)
			return Entry->path();
	return Folder / Path.filename();
}

std::string ResolveMoviePath(const std::string& Filename)
{
	namespace fs = std::filesystem;
	if (Filename.empty())
		return {};
	std::string Name = Filename;
	std::replace(Name.begin(), Name.end(), '\\', '/');
	if (Name.size() >= 2 && ((Name[0] >= 'A' && Name[0] <= 'Z') || (Name[0] >= 'a' && Name[0] <= 'z')) && Name[1] == ':')
	{
		Name.erase(0, 2);
		while (!Name.empty() && Name.front() == '/')
			Name.erase(Name.begin());
		Name = "../" + Name;
	}
	std::error_code Error;
	const fs::path Base = fs::current_path(Error);
	if (Error)
		return {};
	const fs::path Root = Base.parent_path();
	const auto IsWithin = [](const fs::path& Parent, const fs::path& Path)
	{
		return !Parent.empty() && std::mismatch(Parent.begin(), Parent.end(), Path.begin(), Path.end()).first == Parent.end();
	};
	fs::path Assets;
	if (const char* Configured = std::getenv("AVARIS_ASSETS_DIR"))
	{
		const fs::path Path(Configured);
		if (Path.is_absolute())
		{
			Assets = fs::canonical(Path, Error);
			if (Error || !fs::is_directory(Assets, Error))
				Assets.clear();
		}
	}
	const fs::path Candidates[] = {Base / Name, Root / Name, Root / "Movies" / Name, Root / "Textures" / "Movies" / Name};
	for (const fs::path& Named : Candidates)
	{
		const fs::path Candidate = FindIgnoringCase(Named.lexically_normal());
		const fs::path Resolved = fs::canonical(Candidate, Error);
		if (Error || !fs::is_regular_file(Resolved, Error) || Error)
			continue;
		if (IsWithin(Root, Resolved))
			return Resolved.string();
		if (!IsWithin(Assets, Resolved))
			continue;
		const fs::path Staged = Candidate.lexically_normal();
		if (Staged == Resolved || (IsWithin(Root, Staged) && Assets / Staged.lexically_relative(Root) == Resolved))
			return Resolved.string();
	}
	return {};
}
