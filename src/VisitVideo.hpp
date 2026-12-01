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
        // Each half. Twice her height across: a clip can carry her a metre and more from where
        // she stands, and a long tail swings wide; the empty part costs next to nothing.
        static constexpr int Width=1024,Height=576;   // 576: arms or a leg raised high reach past 512
        std::vector<std::uint8_t> pixels;              // premultiplied BGRA, Width x Height
    };

    bool VideoAvailable();   // both coders can be made here

    // A coded frame from the other side, read before the decoder sees it: only the units the
    // encoder makes (slices, SEI, the parameter sets, delimiters), and a sequence header only
    // for baseline profile at exactly this frame size. The decoder is a big parser of outside
    // data; this keeps what reaches it to the shape our own encoder sends.
    bool VideoLooksRight(const std::uint8_t* data,size_t size);

    class VideoEncoder
    {
    public:
        VideoEncoder();
        ~VideoEncoder();
        bool Start(int fps,int bitsPerSecond,std::wstring& error);
        // One frame in; the coded frames that came out (Annex B bytes), in order. key: start a
        // new run from this frame (the other side has just come, or asked for one). seconds:
        // when it was drawn (frames may come at changing rates).
        bool Encode(const VideoFrame& frame,bool key,double seconds,std::vector<std::vector<std::uint8_t>>& coded);
        void SetBitRate(int bitsPerSecond);   // from the next frame on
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
