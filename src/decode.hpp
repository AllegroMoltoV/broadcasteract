// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "session.hpp"
#include <wincodec.h>
#include <wrl/client.h>
#include <mmsystem.h>
namespace act {
template<class Storage>
inline bool png(std::string &src, Asset &a, Storage &b, ImageError &error)
{
	auto failed = [&](ImageStep step, HRESULT hr) {
		if (FAILED(hr))
			error = {step, hr};
		return FAILED(hr);
	};
	using Microsoft::WRL::ComPtr;
	ComPtr<IWICImagingFactory> factory;
	ComPtr<IWICStream> stream;
	ComPtr<IWICBitmapDecoder> decoder;
	ComPtr<IWICBitmapFrameDecode> frame;
	ComPtr<IWICFormatConverter> pixels;
	if (failed(ImageStep::Factory, CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory))) ||
	    failed(ImageStep::Stream, factory->CreateStream(&stream)) ||
	    failed(ImageStep::Memory, stream->InitializeFromMemory(reinterpret_cast<BYTE *>(src.data()), DWORD(src.size()))) ||
	    failed(ImageStep::Decoder, CoCreateInstance(CLSID_WICPngDecoder, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&decoder))) ||
	    failed(ImageStep::Initialize, decoder->Initialize(stream.Get(), WICDecodeMetadataCacheOnDemand)) ||
	    failed(ImageStep::Frame, decoder->GetFrame(0, &frame)) || failed(ImageStep::Size, frame->GetSize(&a.w, &a.h)) || !a.w || !a.h ||
	    a.w > maxDimension || a.h > maxDimension || 4ull * a.w * a.h > mediaBytes - b.used)
		return false;
	a.kind = Kind::Image;
	a.size = 4 * a.w * a.h;
	return !failed(ImageStep::Converter, factory->CreateFormatConverter(&pixels)) &&
	       !failed(ImageStep::Format, pixels->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
					    nullptr, 0, WICBitmapPaletteTypeCustom)) &&
	       !failed(ImageStep::Copy, pixels->CopyPixels(nullptr, 4 * a.w, a.size, b.destination(a.size)));
}
template<class Storage>
inline bool wav(std::string &src, Asset &a, Storage &b)
{
	MMIOINFO info{};
	info.fccIOProc = FOURCC_MEM;
	info.pchBuffer = src.data();
	info.cchBuffer = LONG(src.size());
	auto file = mmioOpenW(nullptr, &info, MMIO_READ);
	if (!file)
		return false;
	struct Close {
		HMMIO f;
		~Close() { mmioClose(f, 0); }
	} close{file};
	MMCKINFO riff{}, fmt{}, pcm{};
	riff.fccType = mmioFOURCC('W', 'A', 'V', 'E');
	fmt.ckid = mmioFOURCC('f', 'm', 't', ' ');
	pcm.ckid = mmioFOURCC('d', 'a', 't', 'a');
	PCMWAVEFORMAT w{};
	if (mmioDescend(file, &riff, nullptr, MMIO_FINDRIFF) || mmioDescend(file, &fmt, &riff, MMIO_FINDCHUNK) ||
	    fmt.cksize < sizeof w || mmioRead(file, reinterpret_cast<char *>(&w), sizeof w) != sizeof w ||
	    w.wf.wFormatTag != WAVE_FORMAT_PCM || w.wBitsPerSample != 16 || mmioAscend(file, &fmt, 0) ||
	    mmioDescend(file, &pcm, &riff, MMIO_FINDCHUNK) || !pcm.cksize || pcm.cksize > pcmCapacity || pcm.cksize > mediaBytes - b.used)
		return false;
	a.kind = Kind::Sound;
	a.w = w.wf.nSamplesPerSec;
	a.h = w.wf.nChannels;
	a.size = pcm.cksize;
	return mmioRead(file, reinterpret_cast<char *>(b.destination(a.size)), LONG(a.size)) == LONG(a.size);
}
} // namespace act
