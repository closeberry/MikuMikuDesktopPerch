#pragma once
#include <windows.h>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "GameRemote.hpp"

namespace MikuMikuDesktopPerch
{
    class MascotModel;

    // The chess mini game's window (docs/Chess.md): you against her, she sitting across the
    // table in 3D (the Western parlour), the board between you. Click a man and then where it goes
    // (or the arrow keys and Enter); where it can go is marked. Esc stops. One at a time.
    struct ChessOpponent
    {
        std::wstring name;
        std::vector<std::uint8_t> face;   // premultiplied BGRA, faceSize square (empty: her initial)
        int faceSize=0;
        int bond=0;                       // how close she and the user are (0-4)
        // Her model, drawn sitting at the table (null: 2D only, her face at the top). It must
        // stay loaded while the window is open; TickChessWindow is given it every frame.
        MascotModel* model=nullptr;
        std::wstring toonDir;
        float edgeScale=1;
        int msaa=4;                       // MSAA samples and the textures' largest side
        unsigned maxTexture=1024;
        bool light=false;                 // fewer pixels drawn (the settings' light 3D)
        std::function<void()> onGameOver; // each game played to its end (not one given up)
        // Not asked any more (her lines come from their scenes); kept for the callers, which set it.
        // Her words in her own voice: asks the LLM about situation (a stage direction), the line
        // coming back through ChessHeard. False when it cannot now (a line of her own is shown).
        std::function<bool(const std::wstring& situation)> talk;
        // Something those watching may speak of: what happened, told as to one watching, how
        // much it matters (1-9), and a line to say without the LLM.
        std::function<void(const std::wstring& facts,int weight,const std::wstring& fallback)> onEvent;
        // Her lines in her own words are kept in this file (empty: not kept), under this key
        // (her name and persona: a change asks again).
        std::wstring linesFile,styleKey;
        // The user's own lines (JSON; docs/GameLines.md), when there is such a file.
        std::wstring ownLinesFile;
        // Playing someone else over the visit link instead of her (GameRemote.hpp).
        GameRemote remote;
        // Her line said aloud in her voice (the voice engine), when speaking aloud is on; an empty
        // line stops what she is saying.
        std::function<void(const std::wstring& line)> speak;
        // Her lines (by scene, res/chess/lines.txt) asked for in her own words, one scene at a
        // time: sends ask to the LLM, the answer coming back through ChessLines.
        std::function<bool(const std::wstring& ask)> prefetch;
    };

    // Opens it (or brings it forward when open). onEnd: once, when the window closes.
    void ShowChessWindow(HWND owner,const ChessOpponent& her,std::function<void()> onEnd);
    bool ChessWindowOpen();
    HWND ChessWindowHandle();
    bool ChessWindowRect(RECT& r);

    // Playing someone else (remote): their move (as they packed it, from their side), their
    // "again", and their leaving (why, said on the board).
    void ChessRemoteMove(const std::vector<std::uint8_t>& move);
    void ChessRemoteAgain();
    void ChessRemoteGone(const std::wstring& why);
    // Games played with someone else since the window opened, one each (diagnostics).
    std::wstring ChessRemoteResults();

    // After the window closes: what to say on the game (a stage direction for the LLM, and her
    // own line without it). False when there was none.
    bool ChessAfterword(std::wstring& situation,std::wstring& fallback);
    // The lines asked for through ChessOpponent::prefetch: the LLM's answer, whole (empty: none).
    void ChessLines(const std::wstring& answer);
    // Her line asked for through ChessOpponent::talk, as it grows; done: it is all there.
    void ChessHeard(const std::wstring& line,bool done);

    // Every frame while open: her model, as it is posed now, drawn at the table (she sits), and
    // the men on their way.
    void TickChessWindow(MascotModel& model,double dt);

    // Diagnostics (--snapshot with --chess [moves]): the table's 3D view as last drawn, to a
    // PNG, after moves played for both (the camera then turned by yaw radians, as with
    // --view-yaw; goOn: both sides then go on playing, live); "chess:" lines for the snapshot's
    // report. Frames saved to a folder while the men move; a square pointed at and a man chosen.
    bool SaveChessView(const std::wstring& path);
    std::wstring DescribeChess();
    void PlayChessMoves(int moves,float yaw=0,bool goOn=false);
    bool SetChessPosition(const std::wstring& fen);
    void SaveChessFrames(const std::wstring& folder,double every);
    void PointChess(int square,int chosen);
    void TiltChess(float pitch,float distance,float up);
    // Diagnostics (--chess-shot): a game played for moves moves (yours as she would play
    // them), drawn as the 2D window would be, to a PNG.
    bool SaveChessShot(const std::wstring& path,int moves,std::uint32_t seed);
}
