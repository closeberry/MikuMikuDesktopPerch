#pragma once
#include <windows.h>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace MikuMikuDesktopPerch::Visit
{
    // Visiting (a prototype): two people's characters stand on both desktops' floor lines,
    // each drawn by its own owner. Only finished pictures travel, never the model: each side
    // sends its character's frame with where her feet and head are in it, how many pixels a
    // metre is in it, and where she stands on the floor (metres from the middle of the screen).
    // The other side draws the picture at its own pixels a metre, feet on its floor line, so
    // both screens keep the same distance between the two and the same heights.

    // One picture of a character, as sent.
    struct Picture
    {
        std::vector<std::uint8_t> pixels;   // premultiplied BGRA rows, width*4 bytes each
        int width=0,height=0;
        float feetX=0,feetY=0;    // the ground point under her, in the picture's pixels
        float headX=0,headY=0;    // just above her head (where a bubble's tail points)
        float pixelsPerMetre=1;   // in the picture
        float x=0;                // the feet's place on the floor, metres from the middle of the screen
        float floorHalf=0;        // half the sender's floor (its screen's width), metres
        std::uint32_t number=0;
    };

    // Shrinks a picture so it is at most maxHeight pixels high (its marks and scale with it).
    void Shrink(Picture& p,int maxHeight);
    // By exactly this factor (under 1): the same factor every frame gives the same pixels for
    // the same pose (a factor following the window's height made the outline shimmer).
    void ShrinkBy(Picture& p,double factor);

    enum class Status {Off,Listening,Connecting,Connected,Closed};

    // Visiting is for one home: only addresses that never reach the internet are let in or
    // joined (192.168/16, 10/8, 172.16/12, 169.254/16, this computer; IPv6 link-local and
    // fc00::/7). A port opened to the internet on the router still lets no one in.
    bool AtHome(const void* sockaddrAny);

    // One waiting in the home, as found by Finder.
    struct Host
    {
        std::wstring character;   // the character's name
        std::wstring computer;    // the computer's name
        std::wstring address;     // ip:port, as Link::Join takes it
    };

    // Finds who waits in the home: asks on UDP (to every IPv4 network's broadcast address
    // and this computer) and gathers the answers for a second or so, on a thread of its own.
    // Those waiting answer only asks from home addresses, and only while waiting.
    class Finder
    {
    public:
        ~Finder();
        void Start(unsigned short port,double seconds=1.2);
        bool Searching() const {return searching.load();}
        std::vector<Host> Hosts() const;
    private:
        std::thread thread;
        std::atomic<bool> searching{false},stop{false};
        mutable std::mutex lock;
        std::vector<Host> hosts;
    };

    // The connection: TCP for now (one side listens, the other joins it), on a thread of its
    // own. Pictures are sent newest first: one not yet on its way is replaced by a newer one,
    // so a slow line drops frames rather than falling behind.
    //
    // The other side is not trusted. The two first agree keys (ECDH P-256) and prove to each
    // other that they know the pairing code the waiting side shows (HMAC-SHA256 over both
    // keys): without it the joining side is turned away before anything else is read, and
    // five such tries end the waiting. Everything after is sealed (AES-256-GCM, numbered, so
    // nothing can be read, changed, replayed or reordered on the way). Every message is then
    // checked before use: its size for its kind, its numbers, its text; chats, key requests
    // and game messages are limited in rate, and what waits to be taken is bounded.
    class Link
    {
    public:
        Link()=default;
        ~Link();
        Link(const Link&)=delete;
        Link& operator=(const Link&)=delete;

        // where: a port (every network of this computer) or 127.0.0.1:port (this computer only).
        // code: the pairing code the joining side must give (empty: a new one, see Code).
        bool Listen(const std::wstring& where,const std::wstring& code,const std::wstring& name,std::wstring& error);
        // address: host or host:port (DefaultPort when none); code: the one the other side shows.
        bool Join(const std::wstring& address,const std::wstring& code,const std::wstring& name,std::wstring& error);
        std::wstring Code() const;        // the pairing code, as shown (XXXX-XXXX)
        // A pairing code as typed: letters and digits only, upper case (empty: not one).
        static std::wstring NormalCode(const std::wstring& typed);
        static constexpr const wchar_t* HomeCode=L"MMDPHOME";   // the code when none is given
        void Close();

        Status State() const {return status.load();}
        std::wstring Problem() const;     // why it closed, if it did not close by itself
        std::wstring PeerName() const;    // the other character's name, once said
        std::wstring Where() const;       // the address listened on or joined

        void SendPicture(const Picture& picture);
        void SendChat(const std::wstring& text);
        bool TakePicture(Picture& picture);           // the newest received since last asked
        std::vector<std::wstring> TakeChats();        // lines said since last asked

        // H.264 (VisitVideo.hpp), used when both sides can: said in the greeting. Coded frames
        // depend on the ones before, so all go, in order (VideoBacklog: bytes still waiting,
        // so the sender codes fewer instead). marks: the picture's marks, without its pixels.
        void SetVideo(bool canDecode){ownVideo=canDecode;}
        bool PeerVideo() const {return peerVideo;}
        void SendVideo(const Picture& marks,const std::vector<std::uint8_t>& coded);
        struct Coded {Picture marks;std::vector<std::uint8_t> bytes;};
        std::vector<Coded> TakeVideo();
        size_t VideoBacklog() const;
        void AskForKey();                             // the stream could not be read: start a new run
        bool TakeKeyRequest(){return keyAsked.exchange(false);}
        // Coded frames were let go (too many, too fast): the stream has a gap, decode afresh.
        bool TakeVideoGap(){return videoGap.exchange(false);}

        // Said each second by the line itself, so the other side knows she is still there while
        // this app's own loop is held (a menu open): away while hidden for a full-screen app.
        void SetAway(bool away){ownAway=away;}
        // The other side said within 3 s that she is there (not away).
        bool PeerHere() const
        {
            const auto said=std::chrono::steady_clock::duration(peerHeardAt.load());
            return !peerAway&&said.count()!=0&&std::chrono::steady_clock::now().time_since_epoch()-said<std::chrono::seconds(3);
        }

        // Her face for the other's name plates, drawn sharp for it (premultiplied BGRA, side
        // square, 16 to FaceMost): sent once; the other's, once it has come.
        static constexpr int FaceMost=256;
        void SendFace(const std::vector<std::uint8_t>& pixels,int side);
        bool PeerFace(std::vector<std::uint8_t>& pixels,int& side) const;

        // Games played together (main.cpp says what the bytes mean), in order.
        void SendGame(const std::vector<std::uint8_t>& body);
        std::vector<std::vector<std::uint8_t>> TakeGame();

        struct Counts {std::uint64_t sentBytes=0,receivedBytes=0,videoBytes=0;std::uint32_t sentPictures=0,receivedPictures=0,droppedPictures=0,sentVideo=0,receivedVideo=0,keysAsked=0;};
        Counts Totals() const;

        static constexpr unsigned short DefaultPort=50505;

    private:
        void Run(std::uintptr_t listener,std::uintptr_t joined);   // SOCKETs (winsock2.h stays out of here)
        void Fail(const std::wstring& why);
        std::wstring Serve(std::uintptr_t socket);
        bool Handle(std::uint8_t type,const std::uint8_t* data,size_t size,std::wstring& problem);
        // So many of a kind a second, a few more at once.
        struct Rate
        {
            double perSecond=1,burst=1,tokens=-1;
            std::chrono::steady_clock::time_point last{};
            bool Take();
        };

        std::thread thread;
        std::atomic<Status> status{Status::Off};
        std::atomic<bool> stop{false};
        std::atomic<bool> greeted{false};   // the other side has said hello on this connection
        mutable std::mutex lock;
        std::wstring problem,peerName,ownName,where;
        std::vector<std::uint8_t> pendingPicture;          // packed, not yet started
        std::deque<std::vector<std::uint8_t>> pendingOther;   // chats and the like, in order
        std::deque<std::vector<std::uint8_t>> pendingVideo;   // coded frames, in order
        size_t pendingVideoBytes=0;
        std::vector<Coded> receivedVideo;
        std::vector<std::vector<std::uint8_t>> receivedGame;
        std::vector<std::uint8_t> peerFace;
        int peerFaceSide=0;
        std::atomic<bool> ownVideo{false},peerVideo{false},keyAsked{false},videoGap{false},ownAway{false},peerAway{false};
        std::atomic<std::chrono::steady_clock::rep> peerHeardAt{0};
        std::string code;                   // the pairing code, normal form (NormalCode)
        bool listening=false;               // this side waits (the other joins)
        int wrongTries=0;                   // connections that did not prove the code
        Rate chatRate{0.5,5},keyRate{0.5,2},gameRate{20,40},videoRate{75,150},presenceRate{3,6},faceRate{0.2,3};
        std::optional<Picture> received;
        std::vector<std::wstring> chats;
        Counts counts;
    };

    // The other character on this desktop: a layered window that clicks pass through, showing
    // her picture scaled, its feet at a screen point.
    class Shown
    {
    public:
        ~Shown();
        // scale: this screen's pixels a metre over the picture's. feet: where its feet go, to
        // the sub-pixel (the picture is resampled there, not snapped to whole pixels).
        void Show(const Picture& picture,double feetX,double feetY,float scale);
        void Hide();
        bool Visible() const {return visible;}
        HWND Handle() const {return window;}
        RECT Rect() const {return rect;}       // where it was last drawn (screen)
        double Left() const {return left;}     // where the picture's left edge fell, to the sub-pixel
        double Seconds() const {return seconds;}   // spent in Show so far (diagnostics)
        int Shows() const {return shows;}
        POINT Head() const {return head;}      // above her head, screen
        void KeepOnTop();

    private:
        HWND window=nullptr;
        bool visible=false;
        RECT rect{};
        double left=0,seconds=0;
        int shows=0;
        POINT head{};
        HBITMAP bitmap=nullptr;
        HDC memory=nullptr;
        void* bits=nullptr;
        int bitmapWidth=0,bitmapHeight=0;
    };
}
