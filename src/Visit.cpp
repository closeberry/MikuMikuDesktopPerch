#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include "Visit.hpp"
#include "VisitCrypto.hpp"
#include "VisitVideo.hpp"
#include "Log.hpp"
#include "Text.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#pragma comment(lib,"ws2_32.lib")
#pragma comment(lib,"iphlpapi.lib")

namespace MikuMikuDesktopPerch::Visit
{
    namespace
    {
        // Each message: its length (u32, what follows), its kind (u8), then its contents.
        enum Kind:std::uint8_t {Hello=1,PictureKind=2,Chat=3,Video=4,KeyPlease=5,Game=6,Presence=7,Face=8};
        constexpr char Magic[6]={'M','M','D','P','V','9'};   // "V" and the protocol's version
        constexpr size_t NameMost=24,ChatMost=200;   // characters
        constexpr int PictureMost=2048;              // a picture's side, pixels
        // The most a message of each kind may carry; more ends the visit.
        size_t MostFor(std::uint8_t kind)
        {
            switch(kind)
            {
            case Hello:return 1+NameMost*4*sizeof(wchar_t);
            case PictureKind:return 8u<<20;
            case Chat:return ChatMost*4*sizeof(wchar_t);
            case Video:return 512u<<10;
            case KeyPlease:return 0;
            case Game:return 48;   // (Three Forts' deck: 34)
            case Presence:return 1;
            case Face:return 2+static_cast<size_t>(Link::FaceMost)*Link::FaceMost*4;
            default:return 0;
            }
        }
        constexpr size_t Largest=(8u<<20)+64;   // a sealed message longer than this ends the visit
        constexpr std::chrono::seconds HandshakeTime{10};

        // Text from the other side: no control characters, nothing that turns text round or
        // hides in it (bidi overrides, zero-width marks), no broken pairs; cut to most.
        std::wstring Clean(const std::wstring& text,size_t most)
        {
            std::wstring out;
            for(size_t i=0;i<text.size()&&out.size()<most;++i)
            {
                const wchar_t c=text[i];
                if(c<0x20||(c>=0x7F&&c<=0x9F)||(c>=0x200B&&c<=0x200F)||(c>=0x202A&&c<=0x202E)||(c>=0x2060&&c<=0x206F)||c==0xFEFF||(c>=0xFFF9&&c<=0xFFFB))
                {
                    if(c==L'\n'||c==L'\t')out+=L' ';
                    continue;
                }
                if(c>=0xD800&&c<=0xDBFF)
                {
                    if(i+1<text.size()&&text[i+1]>=0xDC00&&text[i+1]<=0xDFFF&&out.size()+2<=most){out+=c;out+=text[++i];}
                    continue;
                }
                if(c>=0xDC00&&c<=0xDFFF)continue;
                out+=c;
            }
            while(!out.empty()&&out.back()==L' ')out.pop_back();
            return out;
        }

        // A picture's numbers as they must be: finite, the scale a sane one, the marks inside
        // or near the picture, where she stands within the floor.
        bool Sensible(const Picture& p)
        {
            for(const float f:{p.x,p.floorHalf,p.pixelsPerMetre,p.feetX,p.feetY,p.headX,p.headY})if(!std::isfinite(f))return false;
            if(p.width<=0||p.height<=0||p.width>PictureMost||p.height>PictureMost)return false;
            if(p.pixelsPerMetre<20||p.pixelsPerMetre>4000)return false;
            if(p.floorHalf<=0||p.floorHalf>100||std::abs(p.x)>100)return false;
            const float w=static_cast<float>(p.width),h=static_cast<float>(p.height);
            return p.feetX>-w&&p.feetX<2*w&&p.feetY>-h&&p.feetY<2*h&&p.headX>-w&&p.headX<2*w&&p.headY>-h&&p.headY<2*h;
        }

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
            if(!TakeMarks(data,end,p)||!Sensible(p))return false;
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

        // Finding who waits in the home (Finder, Link::Run): an ask is the magic, '?' and
        // eight random bytes; an answer the magic, '!', the same eight bytes, the TCP port
        // (u16), then the character's and the computer's names (u8 count, UTF-16 each).
        constexpr char FindMagic[6]={'M','M','D','P','F','1'};
        constexpr size_t FindAskSize=6+1+8,FindNameMost=32;

        void PutName(std::vector<std::uint8_t>& out,const std::wstring& name)
        {
            const size_t n=std::min(name.size(),FindNameMost);
            out.push_back(static_cast<std::uint8_t>(n));
            for(size_t i=0;i<n;++i){out.push_back(static_cast<std::uint8_t>(name[i]&0xFF));out.push_back(static_cast<std::uint8_t>(name[i]>>8));}
        }
        bool GetName(const std::uint8_t*& p,const std::uint8_t* end,std::wstring& name)
        {
            if(p>=end)return false;
            const size_t n=*p++;
            if(n>FindNameMost||static_cast<size_t>(end-p)<n*2)return false;
            name.clear();
            for(size_t i=0;i<n;++i)
            {
                const wchar_t c=static_cast<wchar_t>(p[2*i]|(p[2*i+1]<<8));
                name+=c<0x20||c==0x7F||(c>=0x202A&&c<=0x202E)||(c>=0x2066&&c<=0x2069)?L'?':c;   // no controls or direction marks
            }
            p+=n*2;
            return true;
        }

        std::wstring ComputerName()
        {
            wchar_t name[MAX_COMPUTERNAME_LENGTH+1]{};
            DWORD size=MAX_COMPUTERNAME_LENGTH+1;
            return GetComputerNameW(name,&size)?std::wstring(name,size):std::wstring();
        }

        // Every IPv4 network's broadcast address on this computer (up networks only).
        std::vector<in_addr> Broadcasts()
        {
            std::vector<in_addr> found;
            ULONG size=16<<10;
            std::vector<std::uint8_t> buffer;
            ULONG result=ERROR_BUFFER_OVERFLOW;
            for(int tries=0;tries<3&&result==ERROR_BUFFER_OVERFLOW;++tries)
            {
                buffer.resize(size);
                result=GetAdaptersAddresses(AF_INET,GAA_FLAG_SKIP_ANYCAST|GAA_FLAG_SKIP_MULTICAST|GAA_FLAG_SKIP_DNS_SERVER,nullptr,
                                            reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data()),&size);
            }
            if(result!=NO_ERROR)return found;
            for(auto* a=reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());a;a=a->Next)
            {
                if(a->OperStatus!=IfOperStatusUp||a->IfType==IF_TYPE_SOFTWARE_LOOPBACK)continue;
                for(auto* u=a->FirstUnicastAddress;u;u=u->Next)
                {
                    if(u->Address.lpSockaddr->sa_family!=AF_INET||!AtHome(u->Address.lpSockaddr))continue;
                    const ULONG prefix=u->OnLinkPrefixLength;
                    if(prefix==0||prefix>30)continue;
                    in_addr b=reinterpret_cast<sockaddr_in*>(u->Address.lpSockaddr)->sin_addr;
                    b.s_addr|=htonl(0xFFFFFFFFu>>prefix);
                    found.push_back(b);
                }
            }
            return found;
        }

        std::wstring AddressText(const sockaddr_in& a)
        {
            wchar_t text[64]{};
            InetNtopW(AF_INET,&a.sin_addr,text,64);
            return text;
        }
    }

    bool AtHome(const void* any)
    {
        const auto* a=static_cast<const sockaddr*>(any);
        auto v4=[](std::uint32_t h){
            return (h>>24)==10||(h>>24)==127||(h>>20)==(172u<<4|1)||(h>>16)==(192u<<8|168)||(h>>16)==(169u<<8|254);};
        if(a->sa_family==AF_INET)return v4(ntohl(reinterpret_cast<const sockaddr_in*>(a)->sin_addr.s_addr));
        if(a->sa_family==AF_INET6)
        {
            const std::uint8_t* b=reinterpret_cast<const sockaddr_in6*>(a)->sin6_addr.s6_addr;
            static const std::uint8_t loop[16]={0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1};
            if(std::memcmp(b,loop,16)==0)return true;
            if(b[0]==0xFE&&(b[1]&0xC0)==0x80)return true;   // link-local
            if((b[0]&0xFE)==0xFC)return true;                // unique local
            static const std::uint8_t mapped[12]={0,0,0,0,0,0,0,0,0,0,0xFF,0xFF};
            if(std::memcmp(b,mapped,12)==0)return v4(static_cast<std::uint32_t>(b[12])<<24|b[13]<<16|b[14]<<8|b[15]);
        }
        return false;
    }

    Finder::~Finder()
    {
        stop=true;
        if(thread.joinable())thread.join();
    }

    std::vector<Host> Finder::Hosts() const {std::lock_guard guard(lock);return hosts;}

    void Finder::Start(unsigned short port,double seconds)
    {
        stop=true;
        if(thread.joinable())thread.join();
        stop=false;
        {std::lock_guard guard(lock);hosts.clear();}
        std::wstring error;
        if(!StartNetworking(error))return;
        searching=true;
        thread=std::thread([this,port,seconds]{
            const SOCKET s=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
            if(s==INVALID_SOCKET){searching=false;return;}
            BOOL on=TRUE;
            setsockopt(s,SOL_SOCKET,SO_BROADCAST,reinterpret_cast<const char*>(&on),sizeof(on));
            sockaddr_in any{};
            any.sin_family=AF_INET;
            bind(s,reinterpret_cast<sockaddr*>(&any),sizeof(any));
            std::uint8_t ask[FindAskSize]{};
            std::memcpy(ask,FindMagic,6);
            ask[6]='?';
            Crypto::Random(ask+7,8);
            std::vector<in_addr> targets=Broadcasts();
            in_addr all{},self{};
            all.s_addr=htonl(INADDR_BROADCAST);
            self.s_addr=htonl(INADDR_LOOPBACK);
            targets.push_back(all);
            targets.push_back(self);
            const auto started=std::chrono::steady_clock::now();
            int asked=0;
            while(!stop)
            {
                const double now=std::chrono::duration<double>(std::chrono::steady_clock::now()-started).count();
                if(now>=seconds)break;
                // Three asks (0, 0.3, 0.6 s): a broadcast is sometimes lost on Wi-Fi.
                if(asked<3&&now>=asked*0.3)
                {
                    for(const in_addr& t:targets)
                    {
                        sockaddr_in to{};
                        to.sin_family=AF_INET;
                        to.sin_port=htons(port);
                        to.sin_addr=t;
                        sendto(s,reinterpret_cast<const char*>(ask),sizeof(ask),0,reinterpret_cast<sockaddr*>(&to),sizeof(to));
                    }
                    ++asked;
                }
                fd_set r;
                FD_ZERO(&r);FD_SET(s,&r);
                timeval wait{0,50000};
                if(select(0,&r,nullptr,nullptr,&wait)<=0)continue;
                std::uint8_t got[512];
                sockaddr_in from{};
                int fromSize=sizeof(from);
                const int n=recvfrom(s,reinterpret_cast<char*>(got),sizeof(got),0,reinterpret_cast<sockaddr*>(&from),&fromSize);
                if(n<static_cast<int>(FindAskSize)+2||!AtHome(&from))continue;
                if(std::memcmp(got,FindMagic,6)!=0||got[6]!='!'||std::memcmp(got+7,ask+7,8)!=0)continue;
                const std::uint8_t* p=got+FindAskSize;
                const std::uint8_t* end=got+n;
                const unsigned short tcp=static_cast<unsigned short>(p[0]|p[1]<<8);
                p+=2;
                Host h;
                if(tcp==0||!GetName(p,end,h.character)||!GetName(p,end,h.computer))continue;
                sockaddr_in at=from;
                h.address=AddressText(at)+L":"+std::to_wstring(tcp);
                std::lock_guard guard(lock);
                bool known=false;
                for(const Host& k:hosts)known|=k.address==h.address;
                // The same computer answering on its own address and on 127.0.0.1 is one host:
                // keep the network address (the other side can be reached there too).
                for(Host& k:hosts)if(!known&&k.computer==h.computer&&k.character==h.character&&k.address.substr(k.address.rfind(L':'))==h.address.substr(h.address.rfind(L':')))
                {
                    known=true;
                    if(k.address.rfind(L"127.",0)==0)k.address=h.address;
                }
                if(!known&&hosts.size()<16)hosts.push_back(h);
            }
            closesocket(s);
            searching=false;
        });
    }

    void Shrink(Picture& p,int maxHeight)
    {
        if(p.height<=maxHeight||maxHeight<=0)return;
        ShrinkBy(p,static_cast<double>(maxHeight)/p.height);
    }

    namespace
    {
        // Where something is drawn (alpha above 0): x0..x1, y0..y1; false when nothing is.
        bool DrawnBounds(const std::vector<std::uint8_t>& pixels,int width,int height,int& x0,int& y0,int& x1,int& y1)
        {
            x0=width;y0=height;x1=-1;y1=-1;
            for(int y=0;y<height;++y)
            {
                const std::uint8_t* row=pixels.data()+static_cast<size_t>(y)*width*4;
                int first=-1,last=-1;
                for(int x=0;x<width;++x)if(row[x*4+3]){first=x;break;}
                if(first<0)continue;
                for(int x=width-1;x>=first;--x)if(row[x*4+3]){last=x;break;}
                x0=std::min(x0,first);x1=std::max(x1,last);
                if(y0>y)y0=y;
                y1=y;
            }
            return x1>=0;
        }

        // A box filter's taps: for each new pixel, the old ones it covers and how much of each.
        struct Taps {std::vector<int> first,count;std::vector<float> weight;int most=0;};
        Taps BoxTaps(int from,int to,int size,double s)
        {
            Taps t;
            for(int i=from;i<=to;++i)
            {
                const double a=i*s,b=std::min<double>((i+1)*s,size);
                const int f=static_cast<int>(a);
                int n=0;
                for(int k=f;k<b;++k)
                {
                    const double w=std::min<double>(k+1,b)-std::max<double>(k,a);
                    if(w<=0)continue;
                    t.weight.push_back(static_cast<float>(w));
                    ++n;
                }
                t.first.push_back(f);
                t.count.push_back(n);
                t.most=std::max(t.most,n);
            }
            return t;
        }
    }

    void ShrinkBy(Picture& p,double factor)
    {
        if(!(factor>0&&factor<1)||p.width<=0||p.height<=0)return;
        const double s=1/factor;   // source pixels per new one
        const int w=std::max(1,static_cast<int>(std::ceil(p.width*factor))),h=std::max(1,static_cast<int>(std::ceil(p.height*factor)));
        std::vector<std::uint8_t> out(static_cast<size_t>(w)*h*4,0);
        int sx0,sy0,sx1,sy1;
        if(DrawnBounds(p.pixels,p.width,p.height,sx0,sy0,sx1,sy1))
        {
            // Only the new pixels over the drawn part, across then down.
            const int x0=static_cast<int>(sx0*factor),x1=std::min(w-1,static_cast<int>(sx1*factor)+1);
            const int y0=static_cast<int>(sy0*factor),y1=std::min(h-1,static_cast<int>(sy1*factor)+1);
            const Taps across=BoxTaps(x0,x1,p.width,s),down=BoxTaps(y0,y1,p.height,s);
            const int cols=x1-x0+1;
            const int rowFirst=down.first.front(),rowLast=std::min(p.height-1,down.first.back()+down.count.back());
            std::vector<float> rows(static_cast<size_t>(rowLast-rowFirst+1)*cols*4,0.0f);
            for(int sy=std::max(rowFirst,sy0);sy<=std::min(rowLast,sy1);++sy)
            {
                const std::uint8_t* row=p.pixels.data()+static_cast<size_t>(sy)*p.width*4;
                float* to=rows.data()+static_cast<size_t>(sy-rowFirst)*cols*4;
                size_t at=0;
                for(int c=0;c<cols;++c)
                {
                    float acc[4]{};
                    for(int k=0;k<across.count[c];++k,++at)
                    {
                        const std::uint8_t* q=row+static_cast<size_t>(across.first[c]+k)*4;
                        if(!q[3])continue;
                        const float wgt=across.weight[at];
                        acc[0]+=q[0]*wgt;acc[1]+=q[1]*wgt;acc[2]+=q[2]*wgt;acc[3]+=q[3]*wgt;
                    }
                    std::memcpy(to+c*4,acc,sizeof(acc));
                }
            }
            // The full box's area: a box cut off by the picture's edge has nothing (transparent) beyond it.
            const float inverseArea=static_cast<float>(1/(s*s));
            size_t at=0;
            for(int r=0;r<=y1-y0;++r)
            {
                std::uint8_t* to=out.data()+(static_cast<size_t>(y0+r)*w+x0)*4;
                std::vector<float> acc(static_cast<size_t>(cols)*4,0.0f);
                for(int k=0;k<down.count[r];++k,++at)
                {
                    const int sy=down.first[r]+k;
                    if(sy<sy0||sy>sy1)continue;
                    const float wgt=down.weight[at];
                    const float* from=rows.data()+static_cast<size_t>(sy-rowFirst)*cols*4;
                    for(int i=0;i<cols*4;++i)acc[i]+=from[i]*wgt;
                }
                for(int i=0;i<cols*4;++i)to[i]=static_cast<std::uint8_t>(std::min(acc[i]*inverseArea+0.5f,255.0f));
            }
        }
        const float k=static_cast<float>(factor);
        p.pixels.swap(out);
        p.width=w;p.height=h;
        p.feetX*=k;p.feetY*=k;p.headX*=k;p.headY*=k;p.pixelsPerMetre*=k;
    }

    // ---- The connection ------------------------------------------------------------------

    Link::~Link(){Close();}

    std::wstring Link::NormalCode(const std::wstring& typed)
    {
        std::wstring out;
        for(wchar_t c:typed)
        {
            if(c>=L'a'&&c<=L'z')c=static_cast<wchar_t>(c-L'a'+L'A');
            if(c>=0xFF10&&c<=0xFF19)c=static_cast<wchar_t>(c-0xFF10+L'0');            // full-width digits
            if(c>=0xFF21&&c<=0xFF3A)c=static_cast<wchar_t>(c-0xFF21+L'A');            // and letters
            if(c>=0xFF41&&c<=0xFF5A)c=static_cast<wchar_t>(c-0xFF41+L'A');
            if((c>=L'A'&&c<=L'Z')||(c>=L'0'&&c<=L'9'))out+=c;
        }
        return out.size()>=6&&out.size()<=16?out:std::wstring();
    }

    std::wstring Link::Code() const
    {
        std::lock_guard guard(lock);
        std::wstring shown(code.begin(),code.end());
        if(shown.size()==8)shown.insert(4,L"-");
        return shown;
    }

    bool Link::Listen(const std::wstring& spec,const std::wstring& given,const std::wstring& name,std::wstring& error)
    {
        Close();
        // No pairing code within the home: the same fixed one on both sides (HomeCode), unless
        // one is given (tests). Keys are still agreed and everything sealed.
        std::wstring chosen=NormalCode(given);
        if(chosen.empty())chosen=HomeCode;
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
            code.clear();for(const wchar_t c:chosen)code+=static_cast<char>(c);   // (letters and digits only)
            listening=true;
            wrongTries=0;
        }
        stop=false;
        status=Status::Listening;
        thread=std::thread([this,listener]{Run(static_cast<std::uintptr_t>(listener),static_cast<std::uintptr_t>(INVALID_SOCKET));});
        Log(L"visit: listening on %s",Where().c_str());
        return true;
    }

    bool Link::Join(const std::wstring& address,const std::wstring& given,const std::wstring& name,std::wstring& error)
    {
        Close();
        std::wstring chosen=NormalCode(given);
        if(chosen.empty())chosen=HomeCode;
        if(!StartNetworking(error))return false;
        std::wstring host,port;
        SplitAddress(address,host,port);
        if(host.empty()){error=T(L"相手のアドレスを入れてください（例: 192.168.1.10:50505）。",L"Enter the other side's address (e.g. 192.168.1.10:50505).");return false;}
        if(port.empty())port=std::to_wstring(DefaultPort);
        {
            std::lock_guard guard(lock);
            ownName=name;
            where=host+L":"+port;
            code.clear();for(const wchar_t c:chosen)code+=static_cast<char>(c);   // (letters and digits only)
            listening=false;
            wrongTries=0;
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
            bool home=false;
            for(ADDRINFOW* a=found;a&&!stop&&s==INVALID_SOCKET;a=a->ai_next)
            {
                if(!AtHome(a->ai_addr))continue;   // only within the home
                home=true;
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
            if(!home&&!stop)
            {
                Fail(Fmt(T(L"{0} は家の中のアドレスではありません。訪問は同じネットワークの中だけでできます。",L"{0} is not an address in this home: visiting works only within the same network."),{Where()}));
                return;
            }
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
        receivedGame.clear();
        peerFace.clear();
        peerFaceSide=0;
        peerVideo=false;
        keyAsked=false;
        peerAway=false;
        peerHeardAt=0;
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

    void Link::SendFace(const std::vector<std::uint8_t>& pixels,int side)
    {
        if(status!=Status::Connected||side<16||side>FaceMost||pixels.size()!=static_cast<size_t>(side)*side*4)return;
        std::vector<std::uint8_t> body{static_cast<std::uint8_t>(side&255),static_cast<std::uint8_t>(side>>8)};
        body.insert(body.end(),pixels.begin(),pixels.end());
        std::lock_guard guard(lock);
        pendingOther.push_back(Message(Face,body));
    }

    bool Link::PeerFace(std::vector<std::uint8_t>& pixels,int& side) const
    {
        std::lock_guard guard(lock);
        if(peerFaceSide<=0)return false;
        pixels=peerFace;
        side=peerFaceSide;
        return true;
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

    void Link::SendGame(const std::vector<std::uint8_t>& body)
    {
        if(status!=Status::Connected||body.empty())return;
        std::lock_guard guard(lock);
        pendingOther.push_back(Message(Game,body));
    }

    std::vector<std::vector<std::uint8_t>> Link::TakeGame()
    {
        std::lock_guard guard(lock);
        std::vector<std::vector<std::uint8_t>> out;
        out.swap(receivedGame);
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

    bool Link::Rate::Take()
    {
        const auto now=std::chrono::steady_clock::now();
        if(tokens<0){tokens=burst;last=now;}
        tokens=std::min(burst,tokens+std::chrono::duration<double>(now-last).count()*perSecond);
        last=now;
        if(tokens<1)return false;
        tokens-=1;
        return true;
    }

    // One message, already opened and its size checked for its kind.
    bool Link::Handle(std::uint8_t type,const std::uint8_t* data,size_t size,std::wstring& problem)
    {
        const std::wstring unreadable=T(L"相手から正しくないデータが届いたので、切断しました。",L"Something that was not right came from the other side, so the line was closed.");
        switch(type)
        {
        case Hello:
        {
            if(greeted||size<1){problem=unreadable;return false;}
            peerVideo=(data[0]&1)!=0;
            const std::wstring name=Clean(BodyText(data+1,size-1),NameMost);
            std::lock_guard guard(lock);
            peerName=name.empty()?std::wstring(T(L"相手",L"The other")):name;
            greeted=true;
            status=Status::Connected;
            Log(L"visit: %s is here (%s), H.264 there %s, here %s",peerName.c_str(),where.c_str(),peerVideo?L"yes":L"no",ownVideo?L"yes":L"no");
            return true;
        }
        case PictureKind:
        {
            Picture p;
            if(!UnpackPicture(data,size,p)){problem=unreadable;return false;}
            std::lock_guard guard(lock);
            received=std::move(p);
            ++counts.receivedPictures;
            return true;
        }
        case Video:
        {
            Coded c;
            const std::uint8_t* at=data;
            if(!TakeMarks(at,data+size,c.marks)||at==data+size||!Sensible(c.marks)||
               c.marks.width!=VideoFrame::Width||c.marks.height!=VideoFrame::Height){problem=unreadable;return false;}
            c.bytes.assign(at,data+size);
            std::lock_guard guard(lock);
            ++counts.receivedVideo;
            counts.videoBytes+=size;
            // Faster than any sender sends, or more waiting than are ever taken: let go of them
            // all and start afresh from a key frame.
            if(!videoRate.Take()||receivedVideo.size()>=120)
            {
                receivedVideo.clear();
                videoGap=true;
                return true;
            }
            receivedVideo.push_back(std::move(c));
            return true;
        }
        case KeyPlease:
            if(keyRate.Take())keyAsked=true;
            return true;
        case Face:
        {
            // Her face, drawn for the name plate: its side (2 bytes), then premultiplied BGRA.
            if(size<2){problem=unreadable;return false;}
            const int side=data[0]|data[1]<<8;
            if(side<16||side>FaceMost||size!=2+static_cast<size_t>(side)*side*4||!faceRate.Take()){problem=unreadable;return false;}
            std::vector<std::uint8_t> pixels(data+2,data+size);
            // Premultiplied: no colour above its alpha.
            for(size_t i=0;i<pixels.size();i+=4)
                for(int c=0;c<3;++c)pixels[i+c]=std::min(pixels[i+c],pixels[i+3]);
            std::lock_guard guard(lock);
            peerFace=std::move(pixels);
            peerFaceSide=side;
            return true;
        }
        case Presence:
            // Each second from the other side's line, whatever its app is doing (its menu
            // stops its pictures): still there, or away (hidden for a full-screen app).
            if(size!=1||data[0]>1){problem=unreadable;return false;}
            if(presenceRate.Take())
            {
                peerAway=data[0]==0;
                peerHeardAt=std::chrono::steady_clock::now().time_since_epoch().count();
            }
            return true;
        case Game:
        {
            std::lock_guard guard(lock);
            if(!gameRate.Take()||receivedGame.size()>=64){problem=unreadable;return false;}
            receivedGame.emplace_back(data,data+size);
            return true;
        }
        case Chat:
        {
            const std::wstring line=Clean(BodyText(data,size),ChatMost);
            std::lock_guard guard(lock);
            if(line.empty()||!chatRate.Take()||chats.size()>=20)return true;   // too many: not shown
            chats.push_back(line);
            return true;
        }
        default:
            problem=unreadable;   // the same version on both sides knows every kind
            return false;
        }
    }

    void Link::Run(std::uintptr_t listenerHandle,std::uintptr_t joinedHandle)
    {
        SOCKET listener=static_cast<SOCKET>(listenerHandle),s=static_cast<SOCKET>(joinedHandle);
        // Waiting, asks to find us (Finder) are answered on UDP at the same address and port.
        SOCKET beacon=INVALID_SOCKET;
        unsigned short tcpPort=0;
        std::vector<std::uint8_t> answer;
        if(listener!=INVALID_SOCKET)
        {
            sockaddr_in at{};
            int atSize=sizeof(at);
            getsockname(listener,reinterpret_cast<sockaddr*>(&at),&atSize);
            tcpPort=ntohs(at.sin_port);
            beacon=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
            if(beacon!=INVALID_SOCKET&&bind(beacon,reinterpret_cast<sockaddr*>(&at),sizeof(at))!=0)
            {
                Log(L"visit: cannot answer finders on UDP %d (%d)",tcpPort,WSAGetLastError());
                closesocket(beacon);
                beacon=INVALID_SOCKET;
            }
            std::wstring name;
            {std::lock_guard guard(lock);name=ownName;}
            answer.assign(FindMagic,FindMagic+6);
            answer.push_back('!');
            answer.resize(FindAskSize);   // the ask's eight bytes go here
            answer.push_back(static_cast<std::uint8_t>(tcpPort&0xFF));
            answer.push_back(static_cast<std::uint8_t>(tcpPort>>8));
            PutName(answer,name);
            PutName(answer,ComputerName());
        }
        Rate answers{20,40};
        for(;;)
        {
            if(listener!=INVALID_SOCKET)
            {
                while(!stop&&s==INVALID_SOCKET)
                {
                    fd_set r;
                    FD_ZERO(&r);FD_SET(listener,&r);
                    if(beacon!=INVALID_SOCKET)FD_SET(beacon,&r);
                    timeval wait{0,100000};
                    if(select(0,&r,nullptr,nullptr,&wait)<=0)continue;
                    if(beacon!=INVALID_SOCKET&&FD_ISSET(beacon,&r))
                    {
                        std::uint8_t got[64];
                        sockaddr_in from{};
                        int fromSize=sizeof(from);
                        const int n=recvfrom(beacon,reinterpret_cast<char*>(got),sizeof(got),0,reinterpret_cast<sockaddr*>(&from),&fromSize);
                        // Only a right-sized ask from home, never to port 0 or our own TCP port.
                        if(n==static_cast<int>(FindAskSize)&&std::memcmp(got,FindMagic,6)==0&&got[6]=='?'&&AtHome(&from)&&ntohs(from.sin_port)!=0&&answers.Take())
                        {
                            std::memcpy(answer.data()+7,got+7,8);
                            sendto(beacon,reinterpret_cast<const char*>(answer.data()),static_cast<int>(answer.size()),0,reinterpret_cast<sockaddr*>(&from),fromSize);
                        }
                    }
                    if(FD_ISSET(listener,&r))
                    {
                        sockaddr_storage from{};
                        int fromSize=sizeof(from);
                        s=accept(listener,reinterpret_cast<sockaddr*>(&from),&fromSize);
                        if(s!=INVALID_SOCKET&&!AtHome(&from))
                        {
                            // Not from this home (a port opened on the router): closed unread.
                            Log(L"visit: a connection from outside the home turned away");
                            closesocket(s);
                            s=INVALID_SOCKET;
                        }
                    }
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
            // Waiting, a connection that never greeted us (a port check, another program, the
            // wrong code) is not the visitor: wait on, but not for ever if the code is guessed at.
            if(listener!=INVALID_SOCKET&&!greeted)
            {
                Log(L"visit: a connection turned away (%s); waiting on",why.c_str());
                if(wrongTries>=5)
                {
                    Fail(T(L"訪問ではない接続が続いたので、待つのをやめました。",L"Too many connections that were not visits: stopped waiting."));
                    break;
                }
                continue;
            }
            Fail(why);
            break;
        }
        if(listener!=INVALID_SOCKET)closesocket(listener);
        if(beacon!=INVALID_SOCKET)closesocket(beacon);
    }

    namespace
    {
        // Blocking sends and reads on the non-blocking socket, with a deadline.
        using Clock=std::chrono::steady_clock;
        bool SendAll(SOCKET s,const std::vector<std::uint8_t>& bytes,Clock::time_point deadline,const std::atomic<bool>& stop)
        {
            size_t at=0;
            while(at<bytes.size()&&!stop&&Clock::now()<deadline)
            {
                fd_set w;
                FD_ZERO(&w);FD_SET(s,&w);
                timeval wait{0,20000};
                if(select(0,nullptr,&w,nullptr,&wait)<0)return false;
                if(!FD_ISSET(s,&w))continue;
                const int put=send(s,reinterpret_cast<const char*>(bytes.data()+at),static_cast<int>(bytes.size()-at),0);
                if(put<0&&WSAGetLastError()!=WSAEWOULDBLOCK)return false;
                if(put>0)at+=static_cast<size_t>(put);
            }
            return at==bytes.size();
        }
        bool ReadExactly(SOCKET s,std::uint8_t* to,size_t size,Clock::time_point deadline,const std::atomic<bool>& stop)
        {
            size_t at=0;
            while(at<size&&!stop&&Clock::now()<deadline)
            {
                fd_set r;
                FD_ZERO(&r);FD_SET(s,&r);
                timeval wait{0,20000};
                if(select(0,&r,nullptr,nullptr,&wait)<0)return false;
                if(!FD_ISSET(s,&r))continue;
                const int got=recv(s,reinterpret_cast<char*>(to+at),static_cast<int>(size-at),0);
                if(got==0)return false;
                if(got<0&&WSAGetLastError()!=WSAEWOULDBLOCK)return false;
                if(got>0)at+=static_cast<size_t>(got);
            }
            return at==size;
        }
        // A handshake message: its length (u32), then it.
        std::vector<std::uint8_t> Framed(const std::vector<std::uint8_t>& body)
        {
            std::vector<std::uint8_t> out;
            PutValue<std::uint32_t>(out,static_cast<std::uint32_t>(body.size()));
            out.insert(out.end(),body.begin(),body.end());
            return out;
        }
        bool ReadFramed(SOCKET s,std::vector<std::uint8_t>& body,size_t expected,Clock::time_point deadline,const std::atomic<bool>& stop)
        {
            std::uint32_t length=0;
            if(!ReadExactly(s,reinterpret_cast<std::uint8_t*>(&length),4,deadline,stop)||length!=expected)return false;
            body.resize(length);
            return ReadExactly(s,body.data(),length,deadline,stop);
        }
    }

    // One connection, until it ends: why it ended (empty when asked to stop).
    std::wstring Link::Serve(std::uintptr_t handle)
    {
        const SOCKET s=static_cast<SOCKET>(handle);
        BOOL noDelay=TRUE;
        setsockopt(s,IPPROTO_TCP,TCP_NODELAY,reinterpret_cast<const char*>(&noDelay),sizeof(noDelay));
        greeted=false;
        const std::wstring notOurs=T(L"相手が MikuMikuDesktopPerch の訪問ではありませんでした。",L"The other side is not a MikuMikuDesktopPerch visit.");
        const std::wstring lost=T(L"接続が切れました。",L"The connection was lost.");

        // ---- Handshake: keys agreed, the code proved, in the clear (nothing secret in it) ----
        // Each side: Magic, its ECDH public key, 16 random bytes. Then the joining side proves
        // the code first; the waiting side answers only to a right proof, so someone without
        // the code learns nothing to test guesses against at leisure.
        const auto deadline=Clock::now()+HandshakeTime;
        Crypto::KeyPair mine;
        if(!mine.Make())return T(L"暗号の鍵を用意できませんでした。",L"Could not make the keys for the connection.");
        std::vector<std::uint8_t> hello(Magic,Magic+sizeof(Magic));
        hello.insert(hello.end(),mine.Public().begin(),mine.Public().end());
        std::uint8_t nonce[16]{};
        Crypto::Random(nonce,sizeof(nonce));
        hello.insert(hello.end(),nonce,nonce+sizeof(nonce));
        if(!SendAll(s,Framed(hello),deadline,stop))return lost;
        std::vector<std::uint8_t> theirs;
        if(!ReadFramed(s,theirs,hello.size(),deadline,stop))return stop?std::wstring():notOurs;
        if(std::memcmp(theirs.data(),Magic,4)!=0)return notOurs;
        if(std::memcmp(theirs.data(),Magic,sizeof(Magic))!=0)
            return T(L"相手の MikuMikuDesktopPerch の版が違います。同じ版どうしでつないでください。",L"The other side runs another version of MikuMikuDesktopPerch. Both need the same one.");
        Crypto::PublicKey theirKey{};
        std::memcpy(theirKey.data(),theirs.data()+sizeof(Magic),theirKey.size());
        Crypto::Bytes32 shared{};
        if(!mine.Agree(theirKey,shared))return notOurs;
        const std::vector<std::uint8_t>& first=listening?hello:theirs;   // the waiting side's
        const std::vector<std::uint8_t>& second=listening?theirs:hello;  // the joining side's
        std::string secret;
        {
            std::lock_guard guard(lock);
            secret=code;
        }
        static const char Label[]="MikuMikuDesktopPerch visit keys v6";
        const Crypto::Bytes32 master=Crypto::Hmac(shared,{{Label,sizeof(Label)-1},{secret.data(),secret.size()},{first.data(),first.size()},{second.data(),second.size()}});
        const Crypto::Bytes32 joinerProof=Crypto::Hmac(master,{{"joiner proves the code",22}});
        const Crypto::Bytes32 waiterProof=Crypto::Hmac(master,{{"waiter proves the code",22}});
        const std::wstring wrongCode=T(L"相手に断られました（アプリの版が違うかもしれません）。",L"The other side turned you away (its version may differ).");
        if(listening)
        {
            std::vector<std::uint8_t> proof;
            if(!ReadFramed(s,proof,32,deadline,stop))return stop?std::wstring():lost;
            if(!Crypto::Same(proof.data(),joinerProof.data(),32))
            {
                ++wrongTries;
                return T(L"訪問ではない接続でした。",L"A connection that was not a visit.");
            }
            if(!SendAll(s,Framed({waiterProof.begin(),waiterProof.end()}),deadline,stop))return lost;
        }
        else
        {
            if(!SendAll(s,Framed({joinerProof.begin(),joinerProof.end()}),deadline,stop))return lost;
            std::vector<std::uint8_t> proof;
            if(!ReadFramed(s,proof,32,deadline,stop))return stop?std::wstring():wrongCode;
            if(!Crypto::Same(proof.data(),waiterProof.data(),32))return wrongCode;
        }
        Crypto::Cipher sealer,opener;
        const Crypto::Bytes32 toJoiner=Crypto::Hmac(master,{{"waiter to joiner",16}}),toWaiter=Crypto::Hmac(master,{{"joiner to waiter",16}});
        if(!sealer.Set(listening?toJoiner:toWaiter)||!opener.Set(listening?toWaiter:toJoiner))
            return T(L"暗号の鍵を用意できませんでした。",L"Could not make the keys for the connection.");

        // ---- Sealed from here on ----
        {
            std::vector<std::uint8_t> greeting;
            greeting.push_back(ownVideo?1:0);   // what this side can take: 1 H.264
            std::lock_guard guard(lock);
            const auto name=TextBody(ownName.substr(0,NameMost));
            greeting.insert(greeting.end(),name.begin(),name.end());
            pendingOther.clear();
            pendingPicture.clear();
            pendingVideo.clear();
            pendingVideoBytes=0;
            pendingOther.push_back(Message(Hello,greeting));
        }
        Log(L"visit: code proved (%s), greeting",Where().c_str());

        std::vector<std::uint8_t> in,out,sealed,opened;
        size_t outAt=0;
        bool outPicture=false;
        std::vector<std::uint8_t> chunk(1<<16);
        const auto opened_at=Clock::now();
        auto presenceAt=Clock::now();
        while(!stop)
        {
            if(greeted&&Clock::now()-presenceAt>std::chrono::seconds(1))
            {
                presenceAt=Clock::now();
                std::lock_guard guard(lock);
                if(pendingOther.size()<64)pendingOther.push_back(Message(Presence,{static_cast<std::uint8_t>(ownAway?0:1)}));
            }
            if(!greeted&&Clock::now()-opened_at>HandshakeTime)return T(L"相手から挨拶が来ませんでした。",L"The other side never greeted.");
            if(outAt>=out.size())
            {
                out.clear();outAt=0;outPicture=false;
                {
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
                // Sealed: what follows its length (its kind and contents) goes as length, sealed.
                if(!out.empty())
                {
                    if(!sealer.Seal(out.data()+4,out.size()-4,sealed))return lost;
                    out.clear();
                    PutValue<std::uint32_t>(out,static_cast<std::uint32_t>(sealed.size()));
                    out.insert(out.end(),sealed.begin(),sealed.end());
                }
            }
            fd_set r,w;
            FD_ZERO(&r);FD_ZERO(&w);FD_SET(s,&r);
            if(outAt<out.size())FD_SET(s,&w);
            timeval wait{0,10000};
            if(select(0,&r,&w,nullptr,&wait)<0)return lost;
            if(FD_ISSET(s,&r))
            {
                const int got=recv(s,reinterpret_cast<char*>(chunk.data()),static_cast<int>(chunk.size()),0);
                if(got==0)return T(L"相手が帰りました。",L"The other side left.");
                if(got<0&&WSAGetLastError()==WSAECONNRESET)return T(L"相手が帰りました。",L"The other side left.");
                if(got<0&&WSAGetLastError()!=WSAEWOULDBLOCK)return lost;
                if(got>0)
                {
                    in.insert(in.end(),chunk.begin(),chunk.begin()+got);
                    {std::lock_guard guard(lock);counts.receivedBytes+=static_cast<std::uint64_t>(got);}
                    size_t at=0;
                    while(in.size()-at>=4)
                    {
                        std::uint32_t length=0;
                        std::memcpy(&length,in.data()+at,4);
                        if(length<=Crypto::Cipher::Tag||length>Largest)return T(L"相手から読めないものが届きました。",L"Something unreadable came from the other side.");
                        if(in.size()-at-4<length)break;
                        if(!opener.Open(in.data()+at+4,length,opened)||opened.empty())
                            return T(L"届いたデータが壊れているか、書き換えられていたので、切断しました。",L"Something that came was broken or tampered with, so the line was closed.");
                        const std::uint8_t kind=opened[0];
                        if(opened.size()-1>MostFor(kind))return T(L"相手から大きすぎるデータが届いたので、切断しました。",L"Something too large came from the other side, so the line was closed.");
                        if(!greeted&&kind!=Hello)return notOurs;
                        if(std::wstring problem;!Handle(kind,opened.data()+1,opened.size()-1,problem))return problem;
                        at+=4+static_cast<size_t>(length);
                    }
                    in.erase(in.begin(),in.begin()+static_cast<std::ptrdiff_t>(at));
                }
            }
            if(outAt<out.size()&&FD_ISSET(s,&w))
            {
                const int put=send(s,reinterpret_cast<const char*>(out.data()+outAt),static_cast<int>(std::min<size_t>(out.size()-outAt,1<<20)),0);
                if(put<0&&WSAGetLastError()!=WSAEWOULDBLOCK)return lost;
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

    void Shown::Show(const Picture& p,double feetX,double feetY,float scale)
    {
        if(p.width<=0||p.height<=0||!(scale>0))return;
        LARGE_INTEGER t0{},t1{},hz{};
        QueryPerformanceCounter(&t0);
        struct Timed {LARGE_INTEGER& t0;double& seconds;int& shows;~Timed(){LARGE_INTEGER t1{},hz{};QueryPerformanceCounter(&t1);QueryPerformanceFrequency(&hz);seconds+=static_cast<double>(t1.QuadPart-t0.QuadPart)/hz.QuadPart;++shows;}} timed{t0,seconds,shows};
        (void)t1;(void)hz;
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
        // Only the part drawn on is scaled and shown (the frame is mostly empty).
        int dx0,dy0,dx1,dy1;
        if(!DrawnBounds(p.pixels,p.width,p.height,dx0,dy0,dx1,dy1)){Hide();return;}
        dx0=std::max(0,dx0-1);dy0=std::max(0,dy0-1);dx1=std::min(p.width-1,dx1+1);dy1=std::min(p.height-1,dy1+1);
        // That part's corner on the screen, split into whole pixels and the rest, which goes
        // into the resampling.
        const double originX=feetX-p.feetX*scale,originY=feetY-p.feetY*scale;
        const double partX=originX+dx0*scale,partY=originY+dy0*scale;
        const LONG cornerX=static_cast<LONG>(std::floor(partX)),cornerY=static_cast<LONG>(std::floor(partY));
        const float shiftX=static_cast<float>(partX-cornerX),shiftY=static_cast<float>(partY-cornerY);
        const int pw=dx1-dx0+1,ph=dy1-dy0+1;
        const int w=std::max(1,static_cast<int>(std::ceil(pw*scale+shiftX))),h=std::max(1,static_cast<int>(std::ceil(ph*scale+shiftY)));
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
        // Bilinear, premultiplied, in 8-bit fractions: where each column samples, worked out once.
        auto* dst=static_cast<std::uint8_t*>(bits);
        const float inv=1/scale;
        std::vector<int> col0(w),col1(w),colF(w);
        for(int x=0;x<w;++x)
        {
            const float sx=std::clamp((x+0.5f-shiftX)*inv-0.5f,0.0f,static_cast<float>(pw-1));
            const int c0=static_cast<int>(sx);
            col0[x]=(dx0+c0)*4;col1[x]=(dx0+std::min(c0+1,pw-1))*4;colF[x]=static_cast<int>((sx-c0)*256);
        }
        for(int y=0;y<h;++y)
        {
            const float sy=std::clamp((y+0.5f-shiftY)*inv-0.5f,0.0f,static_cast<float>(ph-1));
            const int r=static_cast<int>(sy),fy=static_cast<int>((sy-r)*256);
            const std::uint8_t* r0=p.pixels.data()+static_cast<size_t>(dy0+r)*p.width*4;
            const std::uint8_t* r1=p.pixels.data()+static_cast<size_t>(dy0+std::min(r+1,ph-1))*p.width*4;
            std::uint8_t* out=dst+static_cast<size_t>(y)*bitmapWidth*4;
            for(int x=0;x<w;++x)
            {
                const std::uint8_t *a0=r0+col0[x],*a1=r0+col1[x],*b0=r1+col0[x],*b1=r1+col1[x];
                if(!(a0[3]|a1[3]|b0[3]|b1[3])){std::memset(out+x*4,0,4);continue;}
                const int fx=colF[x];
                for(int c=0;c<4;++c)
                {
                    const int top=a0[c]*256+(a1[c]-a0[c])*fx,bottom=b0[c]*256+(b1[c]-b0[c])*fx;
                    out[x*4+c]=static_cast<std::uint8_t>((top*256+(bottom-top)*fy+32768)>>16);
                }
            }
        }
        rect={cornerX,cornerY,cornerX+w,cornerY+h};
        left=originX;
        head={static_cast<LONG>(std::lround(originX+p.headX*scale)),static_cast<LONG>(std::lround(originY+p.headY*scale))};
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
