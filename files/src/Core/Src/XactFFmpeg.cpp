#include "XactAudio.h"
#include "FFmpegLoader.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <limits>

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
#define av_frame_alloc FFmpegLibrary().av_frame_alloc
#define av_frame_free FFmpegLibrary().av_frame_free
#define av_packet_alloc FFmpegLibrary().av_packet_alloc
#define av_packet_free FFmpegLibrary().av_packet_free
#define av_packet_unref FFmpegLibrary().av_packet_unref
#define av_read_frame FFmpegLibrary().av_read_frame
#define av_malloc FFmpegLibrary().av_malloc
#define av_free FFmpegLibrary().av_free
#define av_strerror FFmpegLibrary().av_strerror

namespace
{
	struct FAudioInput
	{
		const uint8_t* Data;
		size_t Size;
		size_t Offset = 0;
	};

	int ReadAudio(void* Opaque, uint8_t* Buffer, int Size)
	{
		FAudioInput* Input = static_cast<FAudioInput*>(Opaque);
		if (!Input || Size < 0 || Input->Offset >= Input->Size)
			return AVERROR_EOF;
		const int Amount = int(std::min(size_t(Size), Input->Size - Input->Offset));
		memcpy(Buffer, Input->Data + Input->Offset, Amount);
		Input->Offset += Amount;
		return Amount;
	}

	int64_t SeekAudio(void* Opaque, int64_t Offset, int Whence)
	{
		FAudioInput* Input = static_cast<FAudioInput*>(Opaque);
		if (!Input)
			return AVERROR(EINVAL);
		if (Whence == AVSEEK_SIZE)
			return int64_t(Input->Size);
		int64_t Position = 0;
		switch (Whence & ~AVSEEK_FORCE)
		{
		case SEEK_SET: Position = Offset; break;
		case SEEK_CUR: Position = int64_t(Input->Offset) + Offset; break;
		case SEEK_END: Position = int64_t(Input->Size) + Offset; break;
		default: return AVERROR(EINVAL);
		}
		if (Position < 0 || Position > int64_t(Input->Size))
			return AVERROR(EINVAL);
		Input->Offset = size_t(Position);
		return Position;
	}

	std::string AudioError(int Result)
	{
		char Text[AV_ERROR_MAX_STRING_SIZE]{};
		return av_strerror(Result, Text, sizeof(Text)) == 0 ? Text : "FFmpeg error";
	}
}

bool DecodeFFmpegAudio(const void* Data, size_t Size, FXactMusic& Output, std::string& Error)
{
	Output = FXactMusic();
	Error.clear();
	if (!Data || !Size || !FFmpegLibrary().Ready)
	{
		Error = Data && Size ? FFmpegLibrary().Error : "Empty FFmpeg audio input";
		return false;
	}
	FAudioInput Input{static_cast<const uint8_t*>(Data), Size};
	AVFormatContext* Format = avformat_alloc_context();
	AVIOContext* IO = nullptr;
	AVCodecContext* Codec = nullptr;
	AVPacket* Packet = av_packet_alloc();
	AVFrame* Frame = av_frame_alloc();
	constexpr int BufferSize = 32768;
	uint8_t* Buffer = static_cast<uint8_t*>(av_malloc(BufferSize));
	if (Buffer)
		IO = avio_alloc_context(Buffer, BufferSize, 0, &Input, &ReadAudio, nullptr, &SeekAudio);
	if (!Format || !IO || !Packet || !Frame)
	{
		Error = "Unable to allocate FFmpeg audio decoding state";
		if (IO) avio_context_free(&IO); else if (Buffer) av_free(Buffer);
		if (Format) avformat_close_input(&Format);
		if (Packet) av_packet_free(&Packet);
		if (Frame) av_frame_free(&Frame);
		return false;
	}
	Format->pb = IO;
	Format->flags |= AVFMT_FLAG_CUSTOM_IO;
	Format->max_analyze_duration = AV_TIME_BASE;
	auto Finish = [&](bool Success, const std::string& Message)
	{
		Error = Success ? std::string() : Message;
		if (Codec) avcodec_free_context(&Codec);
		avformat_close_input(&Format);
		avio_context_free(&IO);
		av_packet_free(&Packet);
		av_frame_free(&Frame);
		return Success;
	};
	int Result = avformat_open_input(&Format, "", nullptr, nullptr);
	if (Result < 0)
		return Finish(false, "Unable to open audio: " + AudioError(Result));
	Result = avformat_find_stream_info(Format, nullptr);
	if (Result < 0)
		return Finish(false, "Unable to inspect audio: " + AudioError(Result));
	// The first one: the other sound tracks of a movie are those of other languages.
	int Stream = -1;
	for (unsigned Index = 0; Index < Format->nb_streams && Stream < 0; ++Index)
		if (Format->streams[Index]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO)
			Stream = int(Index);
	if (Stream < 0)
		return Finish(false, "Audio stream not found");
	const AVCodec* Decoder = avcodec_find_decoder(Format->streams[Stream]->codecpar->codec_id);
	Codec = avcodec_alloc_context3(Decoder);
	if (!Decoder || !Codec)
		return Finish(false, "Audio decoder not found");
	Result = avcodec_parameters_to_context(Codec, Format->streams[Stream]->codecpar);
	if (Result < 0 || avcodec_open2(Codec, Decoder, nullptr) < 0)
		return Finish(false, "Unable to initialize audio decoder");
	Output.Channels = Codec->ch_layout.nb_channels;
	Output.SampleRate = Codec->sample_rate;
	if (Output.Channels <= 0 || Output.Channels > 8 || Output.SampleRate <= 0)
		return Finish(false, "Invalid decoded audio format");
	constexpr size_t MaxSamples = 512 * 1024 * 1024 / sizeof(int16_t);
	auto Receive = [&]() -> int
	{
		while (true)
		{
			const int Status = avcodec_receive_frame(Codec, Frame);
			if (Status < 0)
				return Status;
			const int Samples = Frame->nb_samples;
			const int Channels = Output.Channels;
			if (Samples < 0 || Output.Samples.size() > MaxSamples - size_t(Samples) * Channels)
			{
				Error = "Decoded audio exceeds the memory limit";
				return AVERROR(ENOMEM);
			}
			if (Codec->sample_fmt != AV_SAMPLE_FMT_FLT && Codec->sample_fmt != AV_SAMPLE_FMT_FLTP &&
				Codec->sample_fmt != AV_SAMPLE_FMT_S16 && Codec->sample_fmt != AV_SAMPLE_FMT_S16P)
			{
				Error = "Unsupported decoded sample format";
				return AVERROR(ENOTSUP);
			}
			for (int Sample = 0; Sample < Samples; ++Sample)
				for (int Channel = 0; Channel < Channels; ++Channel)
				{
					const bool Planar = Codec->sample_fmt == AV_SAMPLE_FMT_FLTP || Codec->sample_fmt == AV_SAMPLE_FMT_S16P;
					const size_t Index = Planar ? Sample : Sample * Channels + Channel;
					if (Codec->sample_fmt == AV_SAMPLE_FMT_FLTP || Codec->sample_fmt == AV_SAMPLE_FMT_FLT)
					{
						const float Value = reinterpret_cast<const float*>(Frame->data[Planar ? Channel : 0])[Index];
						Output.Samples.push_back(int16_t(std::clamp(Value, -1.f, 1.f) * 32767.f));
					}
					else
						Output.Samples.push_back(reinterpret_cast<const int16_t*>(Frame->data[Planar ? Channel : 0])[Index]);
				}
		}
	};
	while ((Result = av_read_frame(Format, Packet)) >= 0)
	{
		if (Packet->stream_index == Stream)
		{
			Result = avcodec_send_packet(Codec, Packet);
			av_packet_unref(Packet);
			if (Result < 0 && Result != AVERROR(EAGAIN))
				return Finish(false, "Unable to decode audio packet: " + AudioError(Result));
			Result = Receive();
			if (Result != AVERROR(EAGAIN) && Result != 0)
				return Finish(false, Error.empty() ? "Unable to receive decoded audio: " + AudioError(Result) : Error);
		}
		else
			av_packet_unref(Packet);
	}
	Result = avcodec_send_packet(Codec, nullptr);
	if (Result >= 0 || Result == AVERROR_EOF)
		Result = Receive();
	if (Result != AVERROR_EOF && Result != 0 && Result != AVERROR(EAGAIN))
		return Finish(false, "Unable to drain audio decoder");
	return Finish(!Output.Samples.empty(), "Audio decoding produced no samples");
}
