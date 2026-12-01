#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <initguid.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mftransform.h>
#include <mferror.h>
#include <strmif.h>     // ICodecAPI
#include <codecapi.h>
#include <wrl/client.h>
#include "VisitVideo.hpp"
#include "Log.hpp"
#include "Text.hpp"
#include <algorithm>
#include <cstring>
#pragma comment(lib,"mfuuid.lib")   // GUIDs only: no DLL behind it

using Microsoft::WRL::ComPtr;

namespace MikuMikuDesktopPerch::Visit
{
    namespace
    {
        // Windows' own H.264 coders (wmcodecdsp.h's CLSID_CMSH264EncoderMFT, ...DecoderMFT).
        constexpr GUID EncoderClass{0x6CA50344,0x051A,0x4DED,{0x97,0x79,0xA4,0x33,0x05,0x16,0x5E,0x35}};
        constexpr GUID DecoderClass{0x62CE7E72,0x4C71,0x4D20,{0xB1,0x5D,0x45,0x28,0x31,0xA8,0x7D,0x9D}};
        constexpr int W=VideoFrame::Width,H=VideoFrame::Height;   // the coded frame is W x 2H

        // mfplat.dll's few functions, loaded when first wanted.
        struct Functions
        {
            HRESULT(WINAPI* startup)(ULONG,DWORD)=nullptr;
            HRESULT(WINAPI* createMediaType)(IMFMediaType**)=nullptr;
            HRESULT(WINAPI* createSample)(IMFSample**)=nullptr;
            HRESULT(WINAPI* createMemoryBuffer)(DWORD,IMFMediaBuffer**)=nullptr;
            bool ok=false;
        };
        const Functions& Mf()
        {
            static const Functions f=[]{
                Functions m;
                HMODULE dll=LoadLibraryExW(L"mfplat.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
                if(!dll){Log(L"visit video: no mfplat.dll (Media Foundation not on this Windows)");return m;}
                m.startup=reinterpret_cast<decltype(m.startup)>(GetProcAddress(dll,"MFStartup"));
                m.createMediaType=reinterpret_cast<decltype(m.createMediaType)>(GetProcAddress(dll,"MFCreateMediaType"));
                m.createSample=reinterpret_cast<decltype(m.createSample)>(GetProcAddress(dll,"MFCreateSample"));
                m.createMemoryBuffer=reinterpret_cast<decltype(m.createMemoryBuffer)>(GetProcAddress(dll,"MFCreateMemoryBuffer"));
                if(m.startup&&m.createMediaType&&m.createSample&&m.createMemoryBuffer)
                {
                    const HRESULT hr=m.startup(MF_VERSION,MFSTARTUP_LITE);
                    m.ok=SUCCEEDED(hr);
                    if(!m.ok)Log(L"visit video: MFStartup 0x%08X",static_cast<unsigned>(hr));
                }
                return m;
            }();
            return f;
        }

        ComPtr<IMFTransform> Make(const GUID& which)
        {
            ComPtr<IMFTransform> t;
            if(Mf().ok)CoCreateInstance(which,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&t));
            // Each frame out as soon as it can be: without this the decoder held back about
            // 27 frames (its whole picture buffer) before giving the first one.
            if(ComPtr<IMFAttributes> attributes;t&&SUCCEEDED(t->GetAttributes(&attributes))&&attributes)
                attributes->SetUINT32(MF_LOW_LATENCY,TRUE);
            return t;
        }

        void SetCodec(ICodecAPI* codec,const GUID& what,ULONG value)
        {
            if(!codec)return;
            VARIANT v{};
            v.vt=VT_UI4;
            v.ulVal=value;
            codec->SetValue(&what,&v);
        }
        void SetCodecBool(ICodecAPI* codec,const GUID& what,bool value)
        {
            if(!codec)return;
            VARIANT v{};
            v.vt=VT_BOOL;
            v.boolVal=value?VARIANT_TRUE:VARIANT_FALSE;
            codec->SetValue(&what,&v);
        }

        ComPtr<IMFMediaType> VideoType(const GUID& subtype,int fps)
        {
            ComPtr<IMFMediaType> t;
            if(FAILED(Mf().createMediaType(&t)))return nullptr;
            t->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Video);
            t->SetGUID(MF_MT_SUBTYPE,subtype);
            MFSetAttributeSize(t.Get(),MF_MT_FRAME_SIZE,W,2*H);
            if(fps>0)MFSetAttributeRatio(t.Get(),MF_MT_FRAME_RATE,static_cast<UINT32>(fps),1);
            MFSetAttributeRatio(t.Get(),MF_MT_PIXEL_ASPECT_RATIO,1,1);
            t->SetUINT32(MF_MT_INTERLACE_MODE,MFVideoInterlace_Progressive);
            return t;
        }

        ComPtr<IMFSample> SampleOf(const std::uint8_t* data,size_t size)
        {
            ComPtr<IMFMediaBuffer> buffer;
            ComPtr<IMFSample> sample;
            if(FAILED(Mf().createMemoryBuffer(static_cast<DWORD>(size),&buffer))||FAILED(Mf().createSample(&sample)))return nullptr;
            BYTE* to=nullptr;
            if(FAILED(buffer->Lock(&to,nullptr,nullptr)))return nullptr;
            if(data)std::memcpy(to,data,size);
            buffer->Unlock();
            buffer->SetCurrentLength(static_cast<DWORD>(data?size:0));
            sample->AddBuffer(buffer.Get());
            return sample;
        }

        // Premultiplied BGRA (W x H) to NV12 (W x 2H): the colour on top, the alpha below as
        // grey. BT.601, video range, as the coders take it by default.
        void ToNv12(const std::vector<std::uint8_t>& bgra,std::vector<std::uint8_t>& nv12)
        {
            nv12.resize(static_cast<size_t>(W)*2*H*3/2);
            std::uint8_t* y=nv12.data();
            std::uint8_t* uv=nv12.data()+static_cast<size_t>(W)*2*H;
            for(int r=0;r<H;++r)
            {
                const std::uint8_t* p=bgra.data()+static_cast<size_t>(r)*W*4;
                std::uint8_t* row=y+static_cast<size_t>(r)*W;
                std::uint8_t* alpha=y+static_cast<size_t>(r+H)*W;
                for(int c=0;c<W;++c)
                {
                    const int b=p[c*4],g=p[c*4+1],rr=p[c*4+2],a=p[c*4+3];
                    row[c]=static_cast<std::uint8_t>(16+((66*rr+129*g+25*b+128)>>8));
                    alpha[c]=static_cast<std::uint8_t>(16+(a*219+127)/255);
                }
            }
            for(int r=0;r<H/2;++r)
            {
                const std::uint8_t* p0=bgra.data()+static_cast<size_t>(2*r)*W*4;
                const std::uint8_t* p1=p0+static_cast<size_t>(W)*4;
                std::uint8_t* row=uv+static_cast<size_t>(r)*W;
                for(int c=0;c<W/2;++c)
                {
                    int b=0,g=0,rr=0;
                    for(const std::uint8_t* p:{p0+c*8,p0+c*8+4,p1+c*8,p1+c*8+4}){b+=p[0];g+=p[1];rr+=p[2];}
                    b=(b+2)/4;g=(g+2)/4;rr=(rr+2)/4;
                    row[c*2]=static_cast<std::uint8_t>(std::clamp(128+((-38*rr-74*g+112*b+128)>>8),0,255));
                    row[c*2+1]=static_cast<std::uint8_t>(std::clamp(128+((112*rr-94*g-18*b+128)>>8),0,255));
                }
            }
            // The alpha half has no colour.
            std::memset(uv+static_cast<size_t>(H/2)*W,128,static_cast<size_t>(H/2)*W);
        }

        // Back: NV12 rows (pitch bytes apart, the chroma plane at uvPlane) to premultiplied BGRA.
        void FromNv12(const std::uint8_t* y,const std::uint8_t* uv,LONG pitch,VideoFrame& frame)
        {
            frame.pixels.resize(static_cast<size_t>(W)*H*4);
            for(int r=0;r<H;++r)
            {
                const std::uint8_t* row=y+static_cast<size_t>(r)*pitch;
                const std::uint8_t* alphaRow=y+static_cast<size_t>(r+H)*pitch;
                const std::uint8_t* chroma=uv+static_cast<size_t>(r/2)*pitch;
                std::uint8_t* out=frame.pixels.data()+static_cast<size_t>(r)*W*4;
                for(int c=0;c<W;++c)
                {
                    int a=((alphaRow[c]-16)*255+109)/219;
                    a=std::clamp(a,0,255);
                    // Coding noise where nothing is drawn would show as a faint haze.
                    if(a<8){std::memset(out+c*4,0,4);continue;}
                    if(a>247)a=255;
                    const int cy=298*(row[c]-16),d=chroma[(c&~1)]-128,e=chroma[(c&~1)+1]-128;
                    const int rr=(cy+409*e+128)>>8,g=(cy-100*d-208*e+128)>>8,b=(cy+516*d+128)>>8;
                    out[c*4]=static_cast<std::uint8_t>(std::clamp(b,0,a));
                    out[c*4+1]=static_cast<std::uint8_t>(std::clamp(g,0,a));
                    out[c*4+2]=static_cast<std::uint8_t>(std::clamp(rr,0,a));
                    out[c*4+3]=static_cast<std::uint8_t>(a);
                }
            }
        }

        // Every output waiting: as bytes (encoder) or handed to take (decoder). Stream changes
        // (the decoder learning the frame size) call change and go on.
        template<class Take,class Change>
        HRESULT Drain(IMFTransform* t,Take take,Change change)
        {
            for(;;)
            {
                MFT_OUTPUT_STREAM_INFO info{};
                if(HRESULT hr=t->GetOutputStreamInfo(0,&info);FAILED(hr))return hr;
                ComPtr<IMFSample> own;
                const bool provides=(info.dwFlags&(MFT_OUTPUT_STREAM_PROVIDES_SAMPLES|MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES))!=0;
                if(!provides)
                {
                    own=SampleOf(nullptr,info.cbSize?info.cbSize:static_cast<size_t>(W)*2*H*2);
                    if(!own)return E_OUTOFMEMORY;
                }
                MFT_OUTPUT_DATA_BUFFER out{};
                out.dwStreamID=0;
                out.pSample=own.Get();
                DWORD status=0;
                const HRESULT hr=t->ProcessOutput(0,1,&out,&status);
                if(out.pEvents)out.pEvents->Release();
                ComPtr<IMFSample> got;
                if(provides&&out.pSample)got.Attach(out.pSample);
                else got=own;
                if(hr==MF_E_TRANSFORM_NEED_MORE_INPUT)return S_OK;
                if(hr==MF_E_TRANSFORM_STREAM_CHANGE){if(HRESULT c=change();FAILED(c))return c;continue;}
                if(FAILED(hr))return hr;
                if(got)take(got.Get());
            }
        }
    }

    namespace
    {
        // Bits of a sequence header (emulation prevention bytes taken out first).
        struct Bits
        {
            std::vector<std::uint8_t> bytes;
            size_t at=0;
            bool bad=false;
            unsigned Bit()
            {
                if(at>=bytes.size()*8){bad=true;return 0;}
                const unsigned b=bytes[at/8]>>(7-at%8)&1;
                ++at;
                return b;
            }
            unsigned Get(int n){unsigned v=0;while(n--)v=v<<1|Bit();return v;}
            unsigned Golomb()
            {
                int zeros=0;
                while(!Bit()&&!bad)if(++zeros>31){bad=true;return 0;}
                return (1u<<zeros)-1+Get(zeros);
            }
        };

        bool SequenceHeaderRight(const std::uint8_t* nal,size_t size)
        {
            Bits b;
            for(size_t i=1;i<size;++i)   // past the unit's header byte
            {
                if(i+2<size&&nal[i]==0&&nal[i+1]==0&&nal[i+2]==3){b.bytes.push_back(0);b.bytes.push_back(0);i+=2;continue;}
                b.bytes.push_back(nal[i]);
            }
            const unsigned profile=b.Get(8);
            b.Get(8);                               // constraint flags
            const unsigned level=b.Get(8);
            if(profile!=66||level>52||b.Golomb()>31)return false;   // baseline; the set's number
            if(b.Golomb()>12)return false;          // log2 of the frame numbers' range, less 4
            const unsigned order=b.Golomb();
            if(order==0){if(b.Golomb()>12)return false;}
            else if(order!=2)return false;
            if(b.Golomb()>16)return false;          // reference frames
            b.Get(1);
            const unsigned across=b.Golomb()+1,down=b.Golomb()+1;
            const bool frames=b.Bit()==1;
            return !b.bad&&frames&&across*16==static_cast<unsigned>(W)&&down*16==static_cast<unsigned>(2*H);
        }
    }

    bool VideoLooksRight(const std::uint8_t* data,size_t size)
    {
        if(!data||size<5||size>(512u<<10))return false;
        // The units, each after a start code (00 00 01, or 00 00 00 01).
        std::vector<std::pair<size_t,size_t>> units;
        size_t start=std::string::npos;
        for(size_t i=0;i+2<size;++i)
            if(data[i]==0&&data[i+1]==0&&data[i+2]==1)
            {
                if(start!=std::string::npos)
                {
                    size_t end=i;
                    while(end>start&&data[end-1]==0)--end;
                    units.push_back({start,end});
                }
                start=i+3;
                i+=2;
            }
        if(start==std::string::npos||start>=size)return false;
        if(data[0]!=0)return false;   // nothing before the first start code
        units.push_back({start,size});
        if(units.size()>64)return false;
        bool slice=false;
        for(const auto& [from,to]:units)
        {
            if(to<=from)return false;
            const std::uint8_t header=data[from];
            if(header&0x80)return false;              // the forbidden bit
            const int type=header&31;
            switch(type)
            {
            case 1:case 5:slice=true;break;           // slices
            case 6:case 8:case 9:break;               // SEI, picture parameters, delimiter
            case 7:if(!SequenceHeaderRight(data+from,to-from))return false;break;
            default:return false;
            }
        }
        return slice;
    }

    bool VideoAvailable()
    {
        static const bool available=[]{
            const bool ok=Make(EncoderClass)&&Make(DecoderClass);
            Log(L"visit video: H.264 %s",ok?L"available":L"not available");
            return ok;
        }();
        return available;
    }

    // ---- Encoder -----------------------------------------------------------------------

    struct VideoEncoder::State
    {
        ComPtr<IMFTransform> t;
        ComPtr<ICodecAPI> codec;
        LONGLONG time=0,duration=0;
        std::vector<std::uint8_t> nv12;
    };

    VideoEncoder::VideoEncoder()=default;
    VideoEncoder::~VideoEncoder()=default;
    bool VideoEncoder::Started() const {return state!=nullptr;}

    bool VideoEncoder::Start(int fps,int bitsPerSecond,std::wstring& error)
    {
        state.reset();
        auto s=std::make_unique<State>();
        s->t=Make(EncoderClass);
        if(!s->t){error=L"no H.264 encoder";return false;}
        s->t.As(&s->codec);
        SetCodec(s->codec.Get(),CODECAPI_AVEncCommonRateControlMode,eAVEncCommonRateControlMode_CBR);
        SetCodec(s->codec.Get(),CODECAPI_AVEncCommonMeanBitRate,static_cast<ULONG>(bitsPerSecond));
        // Key frames only at the start and when asked for: the line (TCP) loses nothing, and a
        // key frame every few seconds showed as a slight pulse in the picture.
        SetCodec(s->codec.Get(),CODECAPI_AVEncMPVGOPSize,static_cast<ULONG>(fps*600));
        SetCodec(s->codec.Get(),CODECAPI_AVEncMPVDefaultBPictureCount,0);
        SetCodecBool(s->codec.Get(),CODECAPI_AVLowLatencyMode,true);
        auto out=VideoType(MFVideoFormat_H264,fps);
        auto in=VideoType(MFVideoFormat_NV12,fps);
        if(!out||!in){error=L"no media type";return false;}
        out->SetUINT32(MF_MT_AVG_BITRATE,static_cast<UINT32>(bitsPerSecond));
        out->SetUINT32(MF_MT_MPEG2_PROFILE,eAVEncH264VProfile_Base);
        HRESULT hr;
        if(FAILED(hr=s->t->SetOutputType(0,out.Get(),0))){error=L"encoder output type "+std::to_wstring(hr);return false;}
        if(FAILED(hr=s->t->SetInputType(0,in.Get(),0))){error=L"encoder input type "+std::to_wstring(hr);return false;}
        s->t->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING,0);
        s->t->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM,0);
        s->duration=10'000'000/std::max(fps,1);
        state=std::move(s);
        Log(L"visit video: encoder started, %dx%d at %d fps, %d bit/s",W,2*H,fps,bitsPerSecond);
        return true;
    }

    void VideoEncoder::SetBitRate(int bitsPerSecond)
    {
        if(state)SetCodec(state->codec.Get(),CODECAPI_AVEncCommonMeanBitRate,static_cast<ULONG>(bitsPerSecond));
    }

    bool VideoEncoder::Encode(const VideoFrame& frame,bool key,double seconds,std::vector<std::vector<std::uint8_t>>& coded)
    {
        if(!state||frame.pixels.size()<static_cast<size_t>(W)*H*4)return false;
        State& s=*state;
        ToNv12(frame.pixels,s.nv12);
        auto sample=SampleOf(s.nv12.data(),s.nv12.size());
        if(!sample)return false;
        // Its real time, so the rate control spreads the bits over time, not over frames.
        const LONGLONG at=std::max(s.time,static_cast<LONGLONG>(seconds*10'000'000.0));
        sample->SetSampleTime(at);
        sample->SetSampleDuration(s.duration);
        s.time=at+1;
        if(key)SetCodec(s.codec.Get(),CODECAPI_AVEncVideoForceKeyFrame,1);
        auto take=[&coded](IMFSample* got){
            ComPtr<IMFMediaBuffer> buffer;
            if(FAILED(got->ConvertToContiguousBuffer(&buffer)))return;
            BYTE* data=nullptr;
            DWORD length=0;
            if(FAILED(buffer->Lock(&data,nullptr,&length)))return;
            coded.emplace_back(data,data+length);
            buffer->Unlock();
        };
        auto noChange=[]{return E_UNEXPECTED;};
        HRESULT hr=s.t->ProcessInput(0,sample.Get(),0);
        if(hr==MF_E_NOTACCEPTING)
        {
            if(FAILED(Drain(s.t.Get(),take,noChange)))return false;
            hr=s.t->ProcessInput(0,sample.Get(),0);
        }
        if(FAILED(hr)){Log(L"visit video: encoder input 0x%08X",static_cast<unsigned>(hr));return false;}
        if(HRESULT d=Drain(s.t.Get(),take,noChange);FAILED(d)){Log(L"visit video: encoder output 0x%08X",static_cast<unsigned>(d));return false;}
        return true;
    }

    // ---- Decoder -----------------------------------------------------------------------

    struct VideoDecoder::State
    {
        ComPtr<IMFTransform> t;
        LONGLONG time=0;
        UINT32 outWidth=W,outHeight=2*H;
        LONG stride=W;
    };
    namespace
    {
        // Diagnostics: kept across restarts.
        struct DecodeCounts {int inputs=0,samples=0,frames=0,changes=0,tooSmall=0,unlocked=0;HRESULT last=S_OK;UINT32 width=0,height=0;LONG stride=0;} decodeCounts;
    }
    std::wstring VideoDecoder::Describe() const
    {
        const auto& c=decodeCounts;
        wchar_t text[256];
        swprintf_s(text,L"%d in, %d samples out, %d frames, %d stream changes, %d too small, %d not locked, last 0x%08X, output %ux%u stride %ld",
                   c.inputs,c.samples,c.frames,c.changes,c.tooSmall,c.unlocked,static_cast<unsigned>(c.last),c.width,c.height,c.stride);
        return text;
    }

    VideoDecoder::VideoDecoder()=default;
    VideoDecoder::~VideoDecoder()=default;
    bool VideoDecoder::Started() const {return state!=nullptr;}

    namespace
    {
        // The decoder's NV12 output, chosen among what it offers.
        HRESULT ChooseOutput(IMFTransform* t,UINT32& width,UINT32& height,LONG& stride)
        {
            for(DWORD i=0;;++i)
            {
                ComPtr<IMFMediaType> type;
                const HRESULT hr=t->GetOutputAvailableType(0,i,&type);
                if(FAILED(hr))return hr;
                GUID subtype{};
                type->GetGUID(MF_MT_SUBTYPE,&subtype);
                if(subtype!=MFVideoFormat_NV12)continue;
                if(HRESULT set=t->SetOutputType(0,type.Get(),0);FAILED(set))return set;
                MFGetAttributeSize(type.Get(),MF_MT_FRAME_SIZE,&width,&height);
                UINT32 s=0;
                stride=SUCCEEDED(type->GetUINT32(MF_MT_DEFAULT_STRIDE,&s))?static_cast<LONG>(static_cast<INT32>(s)):static_cast<LONG>(width);
                return S_OK;
            }
        }
    }

    bool VideoDecoder::Start(std::wstring& error)
    {
        state.reset();
        auto s=std::make_unique<State>();
        s->t=Make(DecoderClass);
        if(!s->t){error=L"no H.264 decoder";return false;}
        ComPtr<ICodecAPI> codec;
        s->t.As(&codec);
        SetCodecBool(codec.Get(),CODECAPI_AVLowLatencyMode,true);
        auto in=VideoType(MFVideoFormat_H264,0);
        if(!in){error=L"no media type";return false;}
        HRESULT hr;
        if(FAILED(hr=s->t->SetInputType(0,in.Get(),0))){error=L"decoder input type "+std::to_wstring(hr);return false;}
        if(FAILED(hr=ChooseOutput(s->t.Get(),s->outWidth,s->outHeight,s->stride))){error=L"decoder output type "+std::to_wstring(hr);return false;}
        s->t->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING,0);
        s->t->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM,0);
        state=std::move(s);
        return true;
    }

    bool VideoDecoder::Decode(const std::uint8_t* data,size_t size,std::vector<VideoFrame>& frames)
    {
        if(!state||!size)return false;
        State& s=*state;
        auto sample=SampleOf(data,size);
        if(!sample)return false;
        sample->SetSampleTime(s.time);
        sample->SetSampleDuration(500'000);
        s.time+=500'000;
        ++decodeCounts.inputs;
        auto take=[&](IMFSample* got){
            ++decodeCounts.samples;
            decodeCounts.width=s.outWidth;decodeCounts.height=s.outHeight;decodeCounts.stride=s.stride;
            if(s.outWidth<static_cast<UINT32>(W)||s.outHeight<static_cast<UINT32>(2*H)){++decodeCounts.tooSmall;return;}
            ComPtr<IMFMediaBuffer> buffer;
            if(FAILED(got->GetBufferByIndex(0,&buffer)))return;
            ComPtr<IMF2DBuffer> planes;
            BYTE* base=nullptr;
            LONG pitch=0;
            const bool locked2d=SUCCEEDED(buffer.As(&planes))&&SUCCEEDED(planes->Lock2D(&base,&pitch));
            if(!locked2d)
            {
                DWORD length=0;
                if(FAILED(buffer->Lock(&base,nullptr,&length))){++decodeCounts.unlocked;return;}
                pitch=std::abs(s.stride);
            }
            VideoFrame f;
            FromNv12(base,base+static_cast<size_t>(pitch)*s.outHeight,pitch,f);
            if(locked2d)planes->Unlock2D();
            else buffer->Unlock();
            frames.push_back(std::move(f));
            ++decodeCounts.frames;
        };
        auto change=[&]{++decodeCounts.changes;return ChooseOutput(s.t.Get(),s.outWidth,s.outHeight,s.stride);};
        HRESULT hr=s.t->ProcessInput(0,sample.Get(),0);
        if(hr==MF_E_NOTACCEPTING)
        {
            if(FAILED(Drain(s.t.Get(),take,change)))return false;
            hr=s.t->ProcessInput(0,sample.Get(),0);
        }
        if(FAILED(hr)){decodeCounts.last=hr;Log(L"visit video: decoder input 0x%08X",static_cast<unsigned>(hr));return false;}
        if(HRESULT d=Drain(s.t.Get(),take,change);FAILED(d)){decodeCounts.last=d;Log(L"visit video: decoder output 0x%08X",static_cast<unsigned>(d));return false;}
        return true;
    }
}
