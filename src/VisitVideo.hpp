#pragma once
#include <windows.h>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace MikuMikuDesktopPerch::Visit
{
    // H.264 for visiting, through Windows' own Media Foundation coders (the software ones, so
    // every GPU gives the same stream). mfplat.dll is loaded when first wanted, so the app still
    // starts on Windows editions without Media Foundation (N editions): Available() is then
    // false and pictures go the old way.
    //
    // A frame carries a character with her transparency: the colour (premultiplied, black where
    // nothing is drawn) in the top half, the alpha as grey in the bottom half.
    struct VideoFrame
    {
        static constexpr int Width=512,Height=512;   // each half
        std::vector<std::uint8_t> pixels;              // premultiplied BGRA, Width x Height
    };

    bool VideoAvailable();   // both coders can be made here

    class VideoEncoder
    {
    public:
        VideoEncoder();
        ~VideoEncoder();
        bool Start(int fps,int bitsPerSecond,std::wstring& error);
        // One frame in; the coded frames that came out (Annex B bytes), in order. key: start a
        // new run from this frame (the other side has just come, or asked for one).
        bool Encode(const VideoFrame& frame,bool key,std::vector<std::vector<std::uint8_t>>& coded);
        bool Started() const;
    private:
        struct State;
        std::unique_ptr<State> state;
    };

    class VideoDecoder
    {
    public:
        VideoDecoder();
        ~VideoDecoder();
        bool Start(std::wstring& error);
        // One coded frame in; the frames that came out, in order. False when the stream could
        // not be read (ask the other side for a key frame).
        bool Decode(const std::uint8_t* data,size_t size,std::vector<VideoFrame>& frames);
        bool Started() const;
        std::wstring Describe() const;   // what it has done (diagnostics)
    private:
        struct State;
        std::unique_ptr<State> state;
    };
}
