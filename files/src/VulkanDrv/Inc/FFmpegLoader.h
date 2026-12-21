#pragma once

#include <mutex>
#include <string>

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libswscale/swscale.h>
}

struct FFMpegLibraries
{
	bool Ready = false;
	std::string Error;
	decltype(&::avformat_alloc_context) avformat_alloc_context = nullptr;
	decltype(&::avformat_open_input) avformat_open_input = nullptr;
	decltype(&::avformat_find_stream_info) avformat_find_stream_info = nullptr;
	decltype(&::avformat_close_input) avformat_close_input = nullptr;
	decltype(&::av_find_best_stream) av_find_best_stream = nullptr;
	decltype(&::avio_alloc_context) avio_alloc_context = nullptr;
	decltype(&::avio_context_free) avio_context_free = nullptr;
	decltype(&::avcodec_find_decoder) avcodec_find_decoder = nullptr;
	decltype(&::avcodec_alloc_context3) avcodec_alloc_context3 = nullptr;
	decltype(&::avcodec_parameters_to_context) avcodec_parameters_to_context = nullptr;
	decltype(&::avcodec_open2) avcodec_open2 = nullptr;
	decltype(&::avcodec_free_context) avcodec_free_context = nullptr;
	decltype(&::avcodec_send_packet) avcodec_send_packet = nullptr;
	decltype(&::avcodec_receive_frame) avcodec_receive_frame = nullptr;
	decltype(&::avcodec_flush_buffers) avcodec_flush_buffers = nullptr;
	decltype(&::av_frame_alloc) av_frame_alloc = nullptr;
	decltype(&::av_frame_free) av_frame_free = nullptr;
	decltype(&::av_frame_unref) av_frame_unref = nullptr;
	decltype(&::av_packet_alloc) av_packet_alloc = nullptr;
	decltype(&::av_packet_free) av_packet_free = nullptr;
	decltype(&::av_packet_unref) av_packet_unref = nullptr;
	decltype(&::av_read_frame) av_read_frame = nullptr;
	decltype(&::av_seek_frame) av_seek_frame = nullptr;
	decltype(&::av_malloc) av_malloc = nullptr;
	decltype(&::av_free) av_free = nullptr;
	decltype(&::av_strerror) av_strerror = nullptr;
	decltype(&::sws_getContext) sws_getContext = nullptr;
	decltype(&::sws_freeContext) sws_freeContext = nullptr;
	decltype(&::sws_scale) sws_scale = nullptr;

	void Load();
};

FFMpegLibraries& FFmpegLibrary();
