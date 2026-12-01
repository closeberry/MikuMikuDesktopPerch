#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include "Visit.hpp"
#include "Log.hpp"
#include "Text.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#pragma comment(lib,"ws2_32.lib")

namespace MikuMikuDesktopPerch::Visit
{
    namespace
    {
        // Each message: its length (u32, what follows), its kind (u8), then its contents.
        enum Kind:std::uint8_t {Hello=1,PictureKind=2,Chat=3,Video=4,KeyPlease=5};
        constexpr char Magic[6]={'M','M','D','P','V','3'};   // "V" and the protocol's version
        constexpr size_t Largest=32u<<20;   // a message longer than this ends the visit

        void Put(std::vector<std::uint8_t>& out,const void* data,size_t size)
        {
            const auto* p=static_cast<const std::uint8_t*>(data);
            out.insert(out.end(),p,p+size);
        }
        template<class T> void PutValue(std::vector<std::uint8_t>& out,T value){Put(out,&value,sizeof(value));}

        std::vector<std::uint8_t> Message(Kind kind,const std::vector<std::uint8_t>& body)
        {
            std::vector<std::uint8_t> out;
            out.reserve(body.size()+5);
            PutValue<std::uint32_t>(out,static_cast<std::uint32_t>(body.size()+1));
            out.push_back(kind);
            out.insert(out.end(),body.begin(),body.end());
            return out;
        }

        std::vector<std::uint8_t> TextBody(const std::wstring& text)
        {
            std::vector<std::uint8_t> body;
            Put(body,text.data(),text.size()*sizeof(wchar_t));
            return body;
        }
        std::wstring BodyText(const std::uint8_t* data,size_t size)
        {
            std::wstring text(size/sizeof(wchar_t),L'\0');
            if(!text.empty())std::memcpy(text.data(),data,text.size()*sizeof(wchar_t));
            return text;
        }

        // The picture: its marks, then each row as runs: transparent pixels skipped (u16), then
        // drawn ones (u16 count, BGRA each). Most of a character's frame is transparent.
        void PutMarks(std::vector<std::uint8_t>& body,const Picture& p)
        {
            PutValue(body,p.number);
            for(const float f:{p.x,p.floorHalf,p.pixelsPerMetre,p.feetX,p.feetY,p.headX,p.headY})PutValue(body,f);
            PutValue(body,static_cast<std::uint16_t>(p.width));
            PutValue(body,static_cast<std::uint16_t>(p.height));
        }
        constexpr size_t MarksSize=4+7*4+2+2;

        bool TakeMarks(const std::uint8_t*& data,const std::uint8_t* end,Picture& p)
        {
            if(static_cast<size_t>(end-data)<MarksSize)return false;
            std::memcpy(&p.number,data,4);data+=4;
            for(float* f:{&p.x,&p.floorHalf,&p.pixelsPerMetre,&p.feetX,&p.feetY,&p.headX,&p.headY}){std::memcpy(f,data,4);data+=4;}
            std::uint16_t w=0,h=0;
            std::memcpy(&w,data,2);data+=2;
            std::memcpy(&h,data,2);data+=2;
            p.width=w;p.height=h;
            return w>0&&h>0&&std::isfinite(p.pixelsPerMetre)&&p.pixelsPerMetre>0&&std::isfinite(p.x)&&std::isfinite(p.floorHalf);
        }

        std::vector<std::uint8_t> PackPicture(const Picture& p)
        {
            std::vector<std::uint8_t> body;
            body.reserve(64+p.pixels.size()/2);
            PutMarks(body,p);
            for(int y=0;y<p.height;++y)
            {
                const std::uint8_t* row=p.pixels.data()+static_cast<size_t>(y)*p.width*4;
                int x=0;
                while(x<p.width)
                {
                    int skip=0;
                    while(x+skip<p.width&&row[(x+skip)*4+3]==0)++skip;
                    int count=0;
                    while(x+skip+count<p.width&&row[(x+skip+count)*4+3]!=0)++count;
                    PutValue(body,static_cast<std::uint16_t>(skip));
                    PutValue(body,static_cast<std::uint16_t>(count));
                    Put(body,row+(x+skip)*4,static_cast<size_t>(count)*4);
                    x+=skip+count;
                }
            }
            return body;
        }

        bool UnpackPicture(const std::uint8_t* data,size_t size,Picture& p)
        {
            const std::uint8_t* end=data+size;
            auto take=[&](void* to,size_t n){if(static_cast<size_t>(end-data)<n)return false;std::memcpy(to,data,n);data+=n;return true;};
            if(!TakeMarks(data,end,p))return false;
            const int w=p.width,h=p.height;
            p.pixels.assign(static_cast<size_t>(w)*h*4,0);
            for(int y=0;y<h;++y)
            {
                std::uint8_t* row=p.pixels.data()+static_cast<size_t>(y)*w*4;
                int x=0;
                while(x<w)
                {
                    std::uint16_t skip=0,count=0;
                    if(!take(&skip,2)||!take(&count,2))return false;
                    if(skip+count==0||x+skip+count>w)return false;
                    x+=skip;
                    if(!take(row+x*4,static_cast<size_t>(count)*4))return false;
                    x+=count;
                }
            }
            return true;
        }

        bool StartNetworking(std::wstring& error)
        {
            static bool started=false;
            if(started)return true;
            WSADATA wsa{};
            if(WSAStartup(MAKEWORD(2,2),&wsa)!=0){error=T(L"ネットワーク機能を初期化できませんでした。",L"Could not start networking.");return false;}
            started=true;
            return true;
        }

        // "host:port", "host" or "port" (the other part as given).
        void SplitAddress(const std::wstring& address,std::wstring& host,std::wstring& port)
        {
            std::wstring a=address;
            while(!a.empty()&&iswspace(a.back()))a.pop_back();
            while(!a.empty()&&iswspace(a.front()))a.erase(a.begin());
            const size_t colon=a.rfind(L':');
            if(colon!=std::wstring::npos&&a.find(L':')==colon){host=a.substr(0,colon);port=a.substr(colon+1);}
            else if(!a.empty()&&std::all_of(a.begin(),a.end(),iswdigit))port=a;
            else host=a;
        }
    }

    void Shrink(Picture& p,int maxHeight)
    {
        if(p.height<=maxHeight||maxHeight<=0)return;
        const double s=static_cast<double>(p.height)/maxHeight;   // source pixels per new one
        const int w=std::max(1,static_cast<int>(std::lround(p.width/s))),h=maxHeight;
        std::vector<std::uint8_t> out(static_cast<size_t>(w)*h*4);
        std::vector<float> sum(static_cast<size_t>(w)*4);
        for(int y=0;y<h;++y)
        {
            std::fill(sum.begin(),sum.end(),0.0f);
            const double y0=y*s,y1=std::min<double>((y+1)*s,p.height);
            float weightY=0;
            for(int sy=static_cast<int>(y0);sy<y1;++sy)
            {
                const float wy=static_cast<float>(std::min<double>(sy+1,y1)-std::max<double>(sy,y0));
                if(wy<=0)continue;
                weightY+=wy;
                const std::uint8_t* row=p.pixels.data()+static_cast<size_t>(sy)*p.width*4;
                for(int x=0;x<w;++x)
                {
                    const double x0=x*s,x1=std::min<double>((x+1)*s,p.width);
                    for(int sx=static_cast<int>(x0);sx<x1;++sx)
                    {
                        const float wx=static_cast<float>(std::min<double>(sx+1,x1)-std::max<double>(sx,x0))*wy;
                        if(wx<=0||row[sx*4+3]==0)continue;
                        for(int c=0;c<4;++c)sum[x*4+c]+=row[sx*4+c]*wx;
                    }
                }
            }
            const float area=static_cast<float>(s)*std::max(weightY,1e-6f);
            for(int x=0;x<w*4;++x)out[static_cast<size_t>(y)*w*4+x]=static_cast<std::uint8_t>(std::clamp(sum[x]/area+0.5f,0.0f,255.0f));
        }
        const float k=static_cast<float>(1/s);
        p.pixels.swap(out);
        p.width=w;p.height=h;
        p.feetX*=k;p.feetY*=k;p.headX*=k;p.headY*=k;p.pixelsPerMetre*=k;
    }

    // ---- The connection ------------------------------------------------------------------

    Link::~Link(){Close();}

    bool Link::Listen(const std::wstring& spec,const std::wstring& name,std::wstring& error)
    {
        Close();
        if(!StartNetworking(error))return false;
        std::wstring host,port;
        SplitAddress(spec,host,port);
        sockaddr_in at{};
        at.sin_family=AF_INET;
        at.sin_port=htons(static_cast<u_short>(port.empty()?DefaultPort:_wtoi(port.c_str())));
        at.sin_addr.s_addr=htonl(INADDR_ANY);
        if(!host.empty()&&InetPtonW(AF_INET,host.c_str(),&at.sin_addr)!=1)
        {
            error=T(L"待ち受けるアドレスが読めません。",L"Could not read the address to listen on.");
            return false;
        }
        const SOCKET listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
        if(listener==INVALID_SOCKET){error=T(L"接続を用意できませんでした。",L"Could not set up the connection.");return false;}
        if(bind(listener,reinterpret_cast<sockaddr*>(&at),sizeof(at))!=0||listen(listener,1)!=0)
        {
            closesocket(listener);
            error=Fmt(T(L"ポート {0} で待ち受けられませんでした（ほかのプログラムが使っているかもしれません）。",L"Could not listen on port {0} (another program may be using it)."),{std::to_wstring(ntohs(at.sin_port))});
            return false;
        }
        {
            std::lock_guard guard(lock);
            ownName=name;
            where=(host.empty()?L"*":host)+L":"+std::to_wstring(ntohs(at.sin_port));
            problem.clear();peerName.clear();counts={};
        }
        stop=false;
        status=Status::Listening;
        thread=std::thread([this,listener]{Run(static_cast<std::uintptr_t>(listener),static_cast<std::uintptr_t>(INVALID_SOCKET));});
        Log(L"visit: listening on %s",Where().c_str());
        return true;
    }

    bool Link::Join(const std::wstring& address,const std::wstring& name,std::wstring& error)
    {
        Close();
        if(!StartNetworking(error))return false;
        std::wstring host,port;
        SplitAddress(address,host,port);
        if(host.empty()){error=T(L"相手のアドレスを入れてください（例: 192.168.1.10:50505）。",L"Enter the other side's address (e.g. 192.168.1.10:50505).");return false;}
        if(port.empty())port=std::to_wstring(DefaultPort);
        {
            std::lock_guard guard(lock);
            ownName=name;
            where=host+L":"+port;
            problem.clear();peerName.clear();counts={};
        }
        stop=false;
        status=Status::Connecting;
        thread=std::thread([this,host,port]{
            ADDRINFOW hints{};
            hints.ai_family=AF_UNSPEC;
            hints.ai_socktype=SOCK_STREAM;
            hints.ai_protocol=IPPROTO_TCP;
            ADDRINFOW* found=nullptr;
            if(GetAddrInfoW(host.c_str(),port.c_str(),&hints,&found)!=0||!found)
            {
                Fail(Fmt(T(L"「{0}」が見つかりませんでした。",L"Could not find {0}."),{host}));
                return;
            }
            SOCKET s=INVALID_SOCKET;
            for(ADDRINFOW* a=found;a&&!stop&&s==INVALID_SOCKET;a=a->ai_next)
            {
                SOCKET t=socket(a->ai_family,a->ai_socktype,a->ai_protocol);
                if(t==INVALID_SOCKET)continue;
                u_long nonBlocking=1;
                ioctlsocket(t,FIONBIO,&nonBlocking);
                connect(t,a->ai_addr,static_cast<int>(a->ai_addrlen));
                // Up to 8 s, a little at a time so Close is not kept waiting.
                for(int tries=0;tries<80&&!stop;++tries)
                {
                    fd_set w,e;
                    FD_ZERO(&w);FD_ZERO(&e);FD_SET(t,&w);FD_SET(t,&e);
                    timeval wait{0,100000};
                    if(select(0,nullptr,&w,&e,&wait)>0)
                    {
                        if(FD_ISSET(t,&w))s=t;
                        break;
                    }
                }
                if(s==INVALID_SOCKET)closesocket(t);
            }
            FreeAddrInfoW(found);
            if(s==INVALID_SOCKET)
            {
                if(!stop)Fail(Fmt(T(L"{0} につながりませんでした。",L"Could not connect to {0}."),{Where()}));
                return;
            }
            Run(static_cast<std::uintptr_t>(INVALID_SOCKET),static_cast<std::uintptr_t>(s));
        });
        Log(L"visit: joining %s",Where().c_str());
        return true;
    }

    void Link::Close()
    {
        stop=true;
        if(thread.joinable())thread.join();
        if(status!=Status::Off)Log(L"visit: closed");
        status=Status::Off;
        std::lock_guard guard(lock);
        pendingPicture.clear();
        pendingOther.clear();
        pendingVideo.clear();
        pendingVideoBytes=0;
        receivedVideo.clear();
        peerVideo=false;
        keyAsked=false;
        received.reset();
        chats.clear();
    }

    void Link::Fail(const std::wstring& why)
    {
        {
            std::lock_guard guard(lock);
            if(problem.empty())problem=why;
        }
        Log(L"visit: %s",why.c_str());
        status=Status::Closed;
    }

    std::wstring Link::Problem() const {std::lock_guard guard(lock);return problem;}
    std::wstring Link::PeerName() const {std::lock_guard guard(lock);return peerName;}
    std::wstring Link::Where() const {std::lock_guard guard(lock);return where;}
    Link::Counts Link::Totals() const {std::lock_guard guard(lock);return counts;}

    void Link::SendPicture(const Picture& picture)
    {
        if(status!=Status::Connected)return;
        auto message=Message(PictureKind,PackPicture(picture));
        std::lock_guard guard(lock);
        if(!pendingPicture.empty())++counts.droppedPictures;
        pendingPicture.swap(message);
    }

    void Link::SendChat(const std::wstring& text)
    {
        if(status!=Status::Connected||text.empty())return;
        std::lock_guard guard(lock);
        pendingOther.push_back(Message(Chat,TextBody(text.substr(0,500))));
    }

    void Link::SendVideo(const Picture& marks,const std::vector<std::uint8_t>& coded)
    {
        if(status!=Status::Connected||coded.empty())return;
        std::vector<std::uint8_t> body;
        body.reserve(MarksSize+coded.size());
        PutMarks(body,marks);
        body.insert(body.end(),coded.begin(),coded.end());
        auto message=Message(Video,body);
        std::lock_guard guard(lock);
        pendingVideoBytes+=message.size();
        pendingVideo.push_back(std::move(message));
    }

    size_t Link::VideoBacklog() const {std::lock_guard guard(lock);return pendingVideoBytes;}

    std::vector<Link::Coded> Link::TakeVideo()
    {
        std::lock_guard guard(lock);
        std::vector<Coded> out;
        out.swap(receivedVideo);
        return out;
    }

    void Link::AskForKey()
    {
        if(status!=Status::Connected)return;
        std::lock_guard guard(lock);
        ++counts.keysAsked;
        pendingOther.push_back(Message(KeyPlease,{}));
    }

    bool Link::TakePicture(Picture& picture)
    {
        std::lock_guard guard(lock);
        if(!received)return false;
        picture=std::move(*received);
        received.reset();
        return true;
    }

    std::vector<std::wstring> Link::TakeChats()
    {
        std::lock_guard guard(lock);
        std::vector<std::wstring> out;
        out.swap(chats);
        return out;
    }

    bool Link::Handle(std::uint8_t type,const std::uint8_t* data,size_t size,std::wstring& problem)
    {
        switch(type)
        {
        case Hello:
        {
            if(size<sizeof(Magic)||std::memcmp(data,Magic,4)!=0)
            {
                problem=T(L"相手が MikuMikuDesktopPerch の訪問ではありませんでした。",L"The other side is not a MikuMikuDesktopPerch visit.");
                return false;
            }
            if(std::memcmp(data,Magic,sizeof(Magic))!=0)
            {
                problem=T(L"相手の MikuMikuDesktopPerch の版が違います。同じ版どうしでつないでください。",L"The other side runs another version of MikuMikuDesktopPerch. Both need the same one.");
                return false;
            }
            if(size<sizeof(Magic)+1)
            {
                problem=T(L"相手の挨拶が読めませんでした。",L"The other side's greeting could not be read.");
                return false;
            }
            peerVideo=(data[sizeof(Magic)]&1)!=0;
            const std::wstring name=BodyText(data+sizeof(Magic)+1,size-sizeof(Magic)-1).substr(0,40);
            std::lock_guard guard(lock);
            peerName=name;
            greeted=true;
            status=Status::Connected;
            Log(L"visit: %s is here (%s), H.264 there %s, here %s",name.c_str(),where.c_str(),peerVideo?L"yes":L"no",ownVideo?L"yes":L"no");
            return true;
        }
        case PictureKind:
        {
            Picture p;
            if(!UnpackPicture(data,size,p))
            {
                problem=T(L"相手から届いた絵が読めませんでした。",L"A picture from the other side could not be read.");
                return false;
            }
            std::lock_guard guard(lock);
            received=std::move(p);
            ++counts.receivedPictures;
            return true;
        }
        case Video:
        {
            Coded c;
            const std::uint8_t* at=data;
            if(!TakeMarks(at,data+size,c.marks)||at==data+size)
            {
                problem=T(L"相手から届いた映像が読めませんでした。",L"Video from the other side could not be read.");
                return false;
            }
            c.bytes.assign(at,data+size);
            std::lock_guard guard(lock);
            ++counts.receivedVideo;
            counts.videoBytes+=size;
            receivedVideo.push_back(std::move(c));
            return true;
        }
        case KeyPlease:
            keyAsked=true;
            return true;
        case Chat:
        {
            std::lock_guard guard(lock);
            chats.push_back(BodyText(data,size).substr(0,500));
            return true;
        }
        default:
            return true;   // a newer side's message: passed over
        }
    }

    void Link::Run(std::uintptr_t listenerHandle,std::uintptr_t joinedHandle)
    {
        SOCKET listener=static_cast<SOCKET>(listenerHandle),s=static_cast<SOCKET>(joinedHandle);
        for(;;)
        {
            if(listener!=INVALID_SOCKET)
            {
                while(!stop&&s==INVALID_SOCKET)
                {
                    fd_set r;
                    FD_ZERO(&r);FD_SET(listener,&r);
                    timeval wait{0,100000};
                    if(select(0,&r,nullptr,nullptr,&wait)>0)s=accept(listener,nullptr,nullptr);
                }
                if(s==INVALID_SOCKET)break;
                u_long nonBlocking=1;
                ioctlsocket(s,FIONBIO,&nonBlocking);
            }
            const std::wstring why=Serve(static_cast<std::uintptr_t>(s));
            shutdown(s,SD_BOTH);
            closesocket(s);
            s=INVALID_SOCKET;
            if(stop)break;
            // Waiting, a connection that never greeted us (a port check, another program) is
            // not the visitor: wait on.
            if(listener!=INVALID_SOCKET&&!greeted)
            {
                Log(L"visit: a connection without a greeting (%s); waiting on",why.c_str());
                continue;
            }
            Fail(why);
            break;
        }
        if(listener!=INVALID_SOCKET)closesocket(listener);
    }

    // One connection, until it ends: why it ended (empty when asked to stop).
    std::wstring Link::Serve(std::uintptr_t handle)
    {
        const SOCKET s=static_cast<SOCKET>(handle);
        BOOL noDelay=TRUE;
        setsockopt(s,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&noDelay),sizeof(noDelay));
        greeted=false;
        {
            std::vector<std::uint8_t> hello(Magic,Magic+sizeof(Magic));
            hello.push_back(ownVideo?1:0);   // what this side can take: 1 H.264
            std::lock_guard guard(lock);
            const auto name=TextBody(ownName);
            hello.insert(hello.end(),name.begin(),name.end());
            pendingOther.clear();
            pendingPicture.clear();
            pendingVideo.clear();
            pendingVideoBytes=0;
            pendingOther.push_back(Message(Hello,hello));
        }
        Log(L"visit: connection open (%s), greeting",Where().c_str());

        std::vector<std::uint8_t> in,out;
        size_t outAt=0;
        bool outPicture=false;
        std::vector<std::uint8_t> chunk(1<<16);
        const auto opened=std::chrono::steady_clock::now();
        while(!stop)
        {
            if(!greeted&&std::chrono::steady_clock::now()-opened>std::chrono::seconds(10))
                return T(L"相手から挨拶が来ませんでした。",L"The other side never greeted.");
            if(outAt>=out.size())
            {
                out.clear();outAt=0;outPicture=false;
                std::lock_guard guard(lock);
                if(!pendingOther.empty()){out.swap(pendingOther.front());pendingOther.pop_front();}
                else if(!pendingVideo.empty())
                {
                    out.swap(pendingVideo.front());
                    pendingVideo.pop_front();
                    pendingVideoBytes-=std::min(pendingVideoBytes,out.size());
                    ++counts.sentVideo;
                }
                else if(!pendingPicture.empty()){out.swap(pendingPicture);pendingPicture.clear();outPicture=true;}
            }
            fd_set r,w;
            FD_ZERO(&r);FD_ZERO(&w);FD_SET(s,&r);
            if(outAt<out.size())FD_SET(s,&w);
            timeval wait{0,10000};
            if(select(0,&r,&w,nullptr,&wait)<0)return T(L"接続が切れました。",L"The connection was lost.");
            if(FD_ISSET(s,&r))
            {
                const int got=recv(s,reinterpret_cast<char*>(chunk.data()),static_cast<int>(chunk.size()),0);
                if(got==0)return T(L"相手が帰りました。",L"The other side left.");
                if(got<0&&WSAGetLastError()==WSAECONNRESET)return T(L"相手が帰りました。",L"The other side left.");
                if(got<0&&WSAGetLastError()!=WSAEWOULDBLOCK)return T(L"接続が切れました。",L"The connection was lost.");
                if(got>0)
                {
                    in.insert(in.end(),chunk.begin(),chunk.begin()+got);
                    {std::lock_guard guard(lock);counts.receivedBytes+=static_cast<std::uint64_t>(got);}
                    size_t at=0;
                    while(in.size()-at>=5)
                    {
                        std::uint32_t length=0;
                        std::memcpy(&length,in.data()+at,4);
                        if(length==0||length>Largest)return T(L"相手から読めないものが届きました。",L"Something unreadable came from the other side.");
                        if(in.size()-at-4<length)break;
                        // Before the greeting, only a greeting.
                        if(!greeted&&in[at+4]!=Hello)return T(L"相手が MikuMikuDesktopPerch の訪問ではありませんでした。",L"The other side is not a MikuMikuDesktopPerch visit.");
                        if(std::wstring problem;!Handle(in[at+4],in.data()+at+5,length-1,problem))return problem;
                        at+=4+static_cast<size_t>(length);
                    }
                    in.erase(in.begin(),in.begin()+static_cast<std::ptrdiff_t>(at));
                }
            }
            if(outAt<out.size()&&FD_ISSET(s,&w))
            {
                const int put=send(s,reinterpret_cast<const char*>(out.data()+outAt),static_cast<int>(std::min<size_t>(out.size()-outAt,1<<20)),0);
                if(put<0&&WSAGetLastError()!=WSAEWOULDBLOCK)return T(L"接続が切れました。",L"The connection was lost.");
                if(put>0)
                {
                    outAt+=static_cast<size_t>(put);
                    std::lock_guard guard(lock);
                    counts.sentBytes+=static_cast<std::uint64_t>(put);
                    if(outPicture&&outAt>=out.size())++counts.sentPictures;
                }
            }
        }
        return {};
    }

    // ---- The other character on this desktop ------------------------------------------

    namespace
    {
        constexpr wchar_t ShownClass[]=L"MikuMikuDesktopPerchVisitor";
    }

    Shown::~Shown()
    {
        if(window)DestroyWindow(window);
        if(memory)DeleteDC(memory);
        if(bitmap)DeleteObject(bitmap);
    }

    void Shown::Show(const Picture& p,POINT feet,float scale)
    {
        if(p.width<=0||p.height<=0||!(scale>0))return;
        if(!window)
        {
            static bool registered=false;
            if(!registered)
            {
                WNDCLASSEXW wc{sizeof(wc)};
                wc.lpfnWndProc=DefWindowProcW;
                wc.hInstance=GetModuleHandleW(nullptr);
                wc.lpszClassName=ShownClass;
                RegisterClassExW(&wc);
                registered=true;
            }
            window=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|WS_EX_TOPMOST,ShownClass,L"",WS_POPUP,
                                   0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            if(!window)return;
        }
        const int w=std::max(1,static_cast<int>(std::lround(p.width*scale))),h=std::max(1,static_cast<int>(std::lround(p.height*scale)));
        if(w>bitmapWidth||h>bitmapHeight||!bitmap)
        {
            if(memory)DeleteDC(memory);
            if(bitmap)DeleteObject(bitmap);
            bitmapWidth=std::max(w,bitmapWidth);bitmapHeight=std::max(h,bitmapHeight);
            BITMAPINFO info{};
            info.bmiHeader={sizeof(BITMAPINFOHEADER),bitmapWidth,-bitmapHeight,1,32,BI_RGB};
            HDC screen=GetDC(nullptr);
            bitmap=CreateDIBSection(screen,&info,DIB_RGB_COLORS,&bits,nullptr,0);
            memory=CreateCompatibleDC(screen);
            ReleaseDC(nullptr,screen);
            if(!bitmap||!memory)return;
            SelectObject(memory,bitmap);
        }
        // Bilinear, premultiplied, into the top left w x h of the bitmap.
        auto* dst=static_cast<std::uint8_t*>(bits);
        const float inv=1/scale;
        for(int y=0;y<h;++y)
        {
            const float sy=std::clamp((y+0.5f)*inv-0.5f,0.0f,static_cast<float>(p.height-1));
            const int y0=static_cast<int>(sy),y1=std::min(y0+1,p.height-1);
            const float fy=sy-y0;
            const std::uint8_t* r0=p.pixels.data()+static_cast<size_t>(y0)*p.width*4;
            const std::uint8_t* r1=p.pixels.data()+static_cast<size_t>(y1)*p.width*4;
            std::uint8_t* out=dst+static_cast<size_t>(y)*bitmapWidth*4;
            for(int x=0;x<w;++x)
            {
                const float sx=std::clamp((x+0.5f)*inv-0.5f,0.0f,static_cast<float>(p.width-1));
                const int x0=static_cast<int>(sx),x1=std::min(x0+1,p.width-1);
                const float fx=sx-x0;
                for(int c=0;c<4;++c)
                {
                    const float top=r0[x0*4+c]+(r0[x1*4+c]-r0[x0*4+c])*fx;
                    const float bottom=r1[x0*4+c]+(r1[x1*4+c]-r1[x0*4+c])*fx;
                    out[x*4+c]=static_cast<std::uint8_t>(top+(bottom-top)*fy+0.5f);
                }
            }
        }
        rect={feet.x-static_cast<LONG>(std::lround(p.feetX*scale)),feet.y-static_cast<LONG>(std::lround(p.feetY*scale)),0,0};
        rect.right=rect.left+w;rect.bottom=rect.top+h;
        head={rect.left+static_cast<LONG>(std::lround(p.headX*scale)),rect.top+static_cast<LONG>(std::lround(p.headY*scale))};
        POINT from{0,0},to{rect.left,rect.top};
        SIZE size{w,h};
        BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        UpdateLayeredWindow(window,nullptr,&to,&size,memory,&from,0,&blend,ULW_ALPHA);
        if(!visible)
        {
            ShowWindow(window,SW_SHOWNOACTIVATE);
            visible=true;
        }
    }

    void Shown::KeepOnTop()
    {
        if(window&&visible)SetWindowPos(window,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
    }

    void Shown::Hide()
    {
        if(window&&visible)ShowWindow(window,SW_HIDE);
        visible=false;
    }
}
