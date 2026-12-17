#define NOMINMAX
#include "ApiServer.hpp"
#include "Visit.hpp"
#include "VisitVideo.hpp"
#include "AudioDecode.hpp"
#include "ChatWindows.hpp"
#include "HttpJson.hpp"
#include "LocalChat.hpp"
#include "Memory.hpp"
#include "Bond.hpp"
#include "Album.hpp"
#include "BubbleText.hpp"
#include "DungeonWindow.hpp"
#include "Dungeon.hpp"
#include "Mahjong.hpp"
#include "MahjongSound.hpp"
#include "MahjongWindow.hpp"
#include "AirHockeyWindow.hpp"
#include "TableTennis.hpp"
#include "TableTennisWindow.hpp"
#include "Bowling.hpp"
#include "BowlingWindow.hpp"
#include "Hanafuda.hpp"
#include "HanafudaWindow.hpp"
#include "Othello.hpp"
#include "OthelloWindow.hpp"
#include "Gomoku.hpp"
#include "GomokuWindow.hpp"
#include "Solitaire.hpp"
#include "SolitaireWindow.hpp"
#include "ShogiWindow.hpp"
#include "HexWarWindow.hpp"
#include "HexWarSound.hpp"
#include "HexWar.hpp"
#include "Shogi.hpp"
#include "Blackjack.hpp"
#include "BlackjackWindow.hpp"
#include "Poker.hpp"
#include "PokerWindow.hpp"
#include "GinRummy.hpp"
#include "GinRummyWindow.hpp"
#include "PageOne.hpp"
#include "PageOneWindow.hpp"
#include "BlockTower.hpp"
#include "BlockTowerWindow.hpp"
#include "Forts.hpp"
#include "FortsWindow.hpp"
#include "GolfWindow.hpp"
#include "Golf.hpp"
#include "Chess.hpp"
#include "ChessWindow.hpp"
#include "OldMaid.hpp"
#include "OldMaidWindow.hpp"
#include "RuinsWindow.hpp"
#include "TreasureArt.hpp"
#include <commctrl.h>
#include "Voice.hpp"
#include "MascotModel.hpp"
#include "MascotRenderer.hpp"
#include "Settings.hpp"
#include "Speech.hpp"
#include "SettingsWindow.hpp"
#include "Surfaces.hpp"
#include "Calendar.hpp"
#include "Planner.hpp"
#include "PlannerWindow.hpp"
#include "Updater.hpp"
#include "Text.hpp"
#include "Log.hpp"
#include <windows.h>
#include <windowsx.h>
#include <mmsystem.h>
#include <shellapi.h>
#include <commdlg.h>
#include <filesystem>
#include <algorithm>
#include <climits>
#include <crtdbg.h>
#include <dbghelp.h>
#pragma comment(lib,"dbghelp.lib")
#include <dwmapi.h>
#pragma comment(lib,"dwmapi.lib")
#include <cstdlib>
#include <cmath>
#include <cstdarg>
#include <cwctype>
#include <fstream>
#include <cstring>
#include <optional>
#include <set>
#include <sstream>
#include <string_view>
#include <tuple>

using namespace MikuMikuDesktopPerch;

namespace
{
    constexpr wchar_t WindowClass[]=L"MikuMikuDesktopPerchWindow";
    constexpr wchar_t ControlClass[]=L"MikuMikuDesktopPerchControl";
    constexpr UINT TrayMessage=WM_APP+1;
    enum MenuId:UINT {IdOpenModel=100,IdOpenMotion,IdCloseMotion,IdOpenIdleMotion,IdAddIdleMotion,IdCloseIdleMotion,
                      IdOpenClickMotion,IdCloseClickMotion,IdWindowMode,IdStayPut,IdWalkLeft,IdWalkRight,IdSettings,IdExit,IdTalk,
                      IdOpenWalkMotion,IdOpenRunMotion,IdCloseGaitMotion,IdOpenFaceMotion,IdCloseFaceMotion,IdAddCharacter,IdRemoveCharacter,IdPlanner,IdCancelTimers,IdFocus,
                      IdOpenWindowMotion,IdAddWindowMotion,IdCloseWindowMotion,IdResetPose,IdResetPoseAll,IdAlbumShot,IdOpenAlbum,IdDungeon,IdMahjong,IdAirHockey,IdTableTennis,IdBowling,IdRuins,IdHanafuda,IdOthello,IdGomoku,IdShogi,IdHexWar,IdBlackjack,IdOldMaid,IdPoker,IdGinRummy,IdPageOne,IdBlockTower,IdChess,IdSolitaire,IdForts,IdGolf,IdGolf3,IdGolf3Random,IdGolf6,
                      IdVisitListen,IdVisitJoin,IdVisitLeave,IdVisitWave,IdVisitNod,IdVisitClap,IdVisitPeace,IdVisitSurprised,IdVisitThumbsUp,IdVisitOthello,IdVisitGomoku,IdVisitShogi,IdVisitChess,IdVisitCards};   // IdVisitCards + n: the card games (VisitCardGames)
    constexpr UINT IdTimerMinutes=300;      // + minutes: the menu's quick timers
    constexpr UINT IdTreasure=600;          // + the treasure's place in Dungeon::TreasureBook: look at it
    constexpr double LookIdleSeconds=8.0;   // stop following a cursor that has not moved for this long
    constexpr int DragThreshold=4;          // pixels the cursor must move before a press becomes a grab
    constexpr float Gravity=98.0f;          // world units/s², the same as the physics world
    // Jumps and falls move the window at real gravity: 9.8 m/s² with 1 MMD unit = 8 cm.
    constexpr float FlightGravity=122.5f;

    // Where the mascot is: standing on a surface (the ground line or a window's top edge),
    // held by the mouse, falling, in the air on a planned jump, or warping to a window.
    enum class Place { Ground, Held, Falling, Jumping, Warping };

    // Active-window mode: crouching before a short hop to the target surface.
    enum class Travel { None, Crouching };

    // Warp: spin and shrink into a swirl of sparkles, then reappear at the destination the
    // same way in reverse. Only the drawing is spun and scaled; the pose is untouched.
    constexpr double WarpOutSeconds=0.5,WarpInSeconds=0.55;

    // One warp sparkle, moving on a spiral around the model's vertical axis: angle, radius and
    // height go from their start to their end values over its life (world units, relative to
    // the model centre and the ground).
    struct Spark
    {
        float angle0=0,turn=0,radius0=0,radius1=0,y0=0,y1=0;
        float age=0,life=1,size=0.1f,spin=0,spinRate=0;
        float twinkle=0,twinkleRate=0;   // phase and speed of the shimmer
        bool arriving=false;   // converging (ease in-out) rather than flying off (ease out)
        std::array<float,3> color{1,1,1};
    };

    // World region the window shows, relative to the model centre (x) and the ground (y=0).
    struct Extent {float halfWidth=1,top=1,bottom=0;};

    // One character on the desktop. Each has a window of its own: a transparent stage over the
    // work area, so its clicks, its place in the z-order (hanging behind a window) and its
    // click-through are its own, and characters overlap as windows do.
    struct Mascot
    {
        size_t slot=0;   // its settings: app.settings.characters[slot] (see Own)
        std::wstring modelPath;   // the model it was made with (its persona, memory and pending notes)
        MascotModel model;
        MascotRenderer renderer;
        HWND hwnd=nullptr;
        bool clickThrough=false;
        double lookAtViewerUntil=-1;   // while talking (and a moment after) she looks at the viewer
        std::uint32_t lastPhysicsResets=0;

        // The window is a fixed transparent stage over the work area (stage). The drawn frame
        // ("window" below: windowX/Y, windowSize) moves inside it as a composition offset;
        // moving the real window could never be in step with the frame drawn for it.
        RECT stage{};
        // Frame placement in screen pixels, kept in doubles so slow walking accumulates.
        double windowX=0,windowY=0;
        SIZE windowSize{};
        float pixelsPerUnit=40;   // screen pixels per world unit at the model's depth

        Place place=Place::Ground;
        bool pressed=false;           // left button down, not yet a grab
        POINT pressCursor{},dragOffset{};
        int wheelDelta=0;                           // mouse wheel travel not yet turned into a size step

        // Talking through a local LLM: the conversation so far (the last few turns), the reply
        // streaming in (raw, as received) and the request it belongs to.
        std::unique_ptr<LocalChat> chat;
        SpeechBubble bubble;
        ChatInput chatInput;
        CharacterProfile character;
        std::vector<ChatMessage> conversation;
        // Long-term memory: notes about the user, picked out of finished exchanges by a second
        // request to the LLM once the conversation pauses.
        CharacterMemory memory;
        Bond bond;   // how close she and the user have become (docs/Bond.md)
        // A day or a stage reached is being told: its picture is taken once she has said it all.
        std::wstring albumLabel;
        double albumSince=0;
        // Away in the dungeon (docs/Dungeon.md): hidden here, her model drawn in its window.
        bool inDungeon=false;
        // At the mahjong table (docs/Mahjong.md): the same, her model drawn in its window.
        bool inMahjong=false;
        bool inAirHockey=false;   // at the hover hockey table (off the desktop meanwhile)
        bool inBowling=false;    // at the bowling alley (docs/Bowling.md), her model drawn in its window
        bool inTableTennis=false; // at the table tennis table (docs/TableTennis.md), her model drawn in its window
        bool inOldMaid=false;     // at the Old Maid table (docs/OldMaid.md), her model drawn in its window
        bool inForts=false;       // at the Three Forts table (docs/Forts.md), her model drawn in its window
        bool inGinRummy=false;    // at the gin rummy table (docs/GinRummy.md), her model drawn in its window
        bool inBlockTower=false;  // at the block tower (docs/BlockTower.md), her model drawn in its window
        bool inPageOne=false;     // at the Page One table (docs/PageOne.md), her model drawn in its window
        bool inChess=false;       // at the chess table (docs/Chess.md), her model drawn in its window
        bool inPoker=false;       // at the poker table (docs/Poker.md), her model drawn in its window
        bool inBlackjack=false;   // at the blackjack table (docs/Blackjack.md), her model drawn in its window
        bool inSolitaire=false;   // at mahjong solitaire (docs/MahjongSolitaire.md), her model drawn in its window
        bool inGomoku=false;      // at the gomoku table (docs/Gomoku.md), her model drawn in its window
        bool inShogi=false;       // at the shogi table (docs/Shogi.md), her model drawn in its window
        bool inHexWar=false;      // at the hex war game (docs/HexWar.md), her model drawn in its window
        bool inOthello=false;     // at the Othello table (docs/Reversi.md), her model drawn in its window
        bool inHanafuda=false;    // at the hanafuda table (docs/Hanafuda.md), her model drawn in its window
        bool inGolf=false;      // on the golf course (docs/Golf.md), her model drawn in its window
        bool inRuins=false;     // in the ruins (docs/Ruins.md; off the desktop meanwhile)
        // Watching the game while another one plays (see UpdateWatching): when she next thinks
        // or nods, and next checks she is clear of its window.
        bool watchingMahjong=false;
        double nextWatchGesture=0,watchCheckAt=0;
        std::unique_ptr<VoiceEngine> voice;   // while speaking aloud is on
        std::unique_ptr<LocalChat> memoryChat;
        std::vector<ChatMessage> unmemorized;   // exchanges not yet looked through for notes
        double lastReplyAt=0;
        int memoryRequest=0;
        std::wstring memoryReply;
        bool dozing=false;               // she has dozed off (the user has been away a while)
        bool forcedDoze=false;           // diagnostics (--doze): asleep whatever the input
        // The feeling the reply is said with (its tag), and when the face goes back to normal.
        bool replyFeelingSet=false;
        double feelingUntil=-1;
        std::wstring reply;
        size_t replyShown=0;      // characters of the cleaned reply already in the bubble
        Speech speech;            // the reply's syllables on a timeline, for the mouth
        // A click waits a double-click's time: a double-click opens the chat instead.
        std::optional<POINT> pendingClick;
        double pendingClickAt=0;
        int chatRequest=0;
        DirectX::XMFLOAT2 carryVelocity{},carryAcceleration{};   // window motion, px/s and px/s²
        double previousWindowX=0,previousWindowY=0;
        double fallSpeed=0;           // px/s, downward

        Extent extent;
        double extentCheck=0,extentCalm=0;
        double offscreenFor=0;        // seconds standing off the screen (see ReturnOnScreen)
        double drawnCheck=0;          // seconds on the ground until the drawn-model check is logged; -1 once done

        // The surface under the feet: a window's top edge, or the ground line when null.
        HWND surfaceWindow=nullptr;
        RECT surfaceRect{};

        // Active-window mode.
        HWND foreground=nullptr;      // last foreground window seen, debounced before acting
        double foregroundSince=0;
        HWND servedForeground=nullptr;   // foreground window already acted on
        HWND destinationWindow=nullptr;
        double destinationX=0,destinationLine=0;   // screen x of the model centre, y of the feet
        Travel travel=Travel::None;
        double travelTimer=0;
        struct Warp {double time=0;bool arrived=false;} warp;
        std::vector<Spark> sparks;
        struct Jump {double startX,startLine,vx,vy,duration,time;} jump{};
        Activity restPose=Activity::Idle; // pose to (re)take on the window once settled
        int restClip=-1;                  // the window motion it is played with (-1: generated)
        // Moving along the window with a window motion (see UpdateWindowMove), and when to next.
        bool windowMoving=false;
        double nextWindowMove=-1;
        double restPoseAt=-1;             // clock time to take it, -1 for none
        double avoidCooldown=0;

        // The opened (one-shot) motion: requested right after opening, then now and then.
        bool motionRequested=false,motionWasPlaying=false,motionClosePending=false;
        bool apiMotion=false;   // the motion is one another program asked for: once, then hers comes back
        // Another program holds the conversation (see UserSaid): waiting for its answer until
        // then (-1: not waiting). talking: she was saying a line last frame (for "spoke").
        double externalWaitUntil=-1;
        bool talking=false;
        double nextMotionAt=0,motionStartAt=0;   // motionStartAt: standing up before it plays
        bool behindSurface=false;     // hanging: the window sits just behind the surface window
        double hangEndedAt=-1;
        int diagnosticWalk=0;                     // --walk <px>: walk that far 3 s after start
        int diagnosticShove=0;                    // --shove <px>: moved that far 2 s after start (off the screen too)
        int diagnosticClick=0;                    // --click head|body: 1 head, 2 body, 1.5 s after start

        // Ground behaviour.
        double walkTargetX=0;         // screen x for the window centre
        int walkDirection=0;          // the way she set off toward it (1: screen right)
        double nextDecision=8;
        double roomCheckAt=0;         // next look at whether she stands on top of another character
        // Talking with another character: the request now running is a line of that conversation.
        bool banterLine=false;
        // In the dungeon or at the mahjong table: the request now running is a word of hers there
        // (for its bubble), or (gameChat too) her answer by a campfire, taken whole.
        bool gameLine=false,gameChat=false;
        // Watching a game (mahjong): the request now running is a word on it, in her own bubble.
        bool commentLine=false;
        std::wstring commentFallback;   // said when no word comes
        // A timer, reminder or to-do request the words alone did not make clear, being read by
        // the LLM (planSaid: what the user said).
        std::unique_ptr<LocalChat> planChat;
        int planRequest=0;
        // Little lines asked for ahead by the mahjong table (MahjongOpponent::prefetch), on a
        // request of their own (her words there go on meanwhile).
        std::unique_ptr<LocalChat> linesChat;
        int linesRequest=0;
        std::wstring linesReply;
        std::wstring planReply,planSaid;
        // What she says instead if the LLM cannot put it in her own words (a request done, an
        // alarm): the news must reach the user either way.
        std::wstring fallbackLine;
    };

    // A character to bring on (added, or its model changed) or to take off, done between
    // frames: never while the characters are being updated, nor from inside one's own window.
    struct Change
    {
        enum Kind {Load,Remove} kind=Load;
        size_t slot=0;
        std::wstring previousModel;   // Load of a new model: what to go back to if it fails
    };

    // What the characters share: the settings, the tray icon (on a hidden window of its own),
    // the clock, and the timing of speaking first (one of them at a time).
    struct App
    {
        Settings settings;
        std::wstring settingsPath;
        HWND hwnd=nullptr;            // the hidden control window: tray icon, quitting
        NOTIFYICONDATAW tray{};
        bool paused=false;
        bool restart=false;
        POINT lastCursor{LONG_MIN,LONG_MIN};
        double cursorIdle=0;
        float viewYaw=0;          // --view-yaw: camera orbit for diagnostic snapshots
        // Speaking first: when the next word of her own is due, and whether the user is away.
        double nextChatterAt=-1;   // set from the chosen interval at start
        double awaySince=-1;
        Activity forcedRestPose=Activity::Idle;   // --rest-pose sit|hang (diagnostics)
        int forcedRestClip=-1;                    // --rest-pose window<n> (diagnostics)
        std::vector<std::unique_ptr<Mascot>> mascots;   // in the order of settings.characters
        std::vector<Change> changes;
        // Two characters talking with each other (see UpdateBanter): the second comes over to
        // the first, then they take turns, one line each, the first starting.
        struct Banter
        {
            enum class Stage {None,Gathering,Talking} stage=Stage::None;
            Mascot* first=nullptr;
            Mascot* second=nullptr;
            Mascot* speaker=nullptr;   // whose line is being said, or comes next
            bool lineStarted=false;
            int linesLeft=0;
            std::wstring topic,opener;
            int topicIndex=-1,openerIndex=-1;   // in BanterTopics, BanterOpeners
            std::vector<std::pair<std::wstring,std::wstring>> lines;   // who said it, the line
            double since=0,nextLineAt=0;
        } banter;
        double nextBanterAt=-1;       // set from the chosen interval at start
        bool banterRequested=false;   // --banter: one a few seconds after start (diagnostics)
        std::wstring perchWindowTitle;   // --perch-window <title>|test: the first character goes to that window (tests)
        // Updates (with UpdateCheck on): a newer release found and not yet answered, the one
        // asking the user about it (she stays put until answered), and the answer box.
        std::unique_ptr<Updater> updater;
        double nextUpdateCheck=20;
        std::optional<Release> update;
        std::wstring declinedVersion;   // answered いいえ: not asked again this run
        Mascot* asker=nullptr;
        ChoiceBox updateChoice;
        bool updating=false;
        bool manualCheck=false;        // "Check now" in the settings: tell the result either way
        // Installed: the restart waits for the asker to finish her line (since when, and since
        // when she has been quiet).
        double installedAt=-1,quietSince=-1;
        std::wstring updatedFrom;      // started on the new exe after an update: said once, then cleared
        // Timers, reminders and to-dos: those come due and not yet told, the one telling them
        // (she stays put until answered) with わかった／5分後に under her.
        Planner planner;
        std::vector<Alarm> ringing,told;
        double ringingSince=-1,nextPlannerCheck=0;
        Mascot* alarmTeller=nullptr;
        ChoiceBox alarmChoice;
        // Focus mode: work and breaks in turn (rounds: works finished; phaseEnd in Now() time).
        struct Focus {bool on=false,resting=false;std::int64_t phaseEnd=0;int rounds=0;} focus;
        // What a character has to tell that is not an alarm (focus mode's turns, a break due):
        // told like one, without the answer box.
        // model: only the character with that model tells it (dropped if she is gone);
        // album: a picture is taken of her telling it, under this name (docs/Album.md).
        // eventTitle/eventStart: a calendar event's notice, told with わかった／5分後に.
        struct Notice {std::wstring line,facts,model,album,eventTitle;std::int64_t eventStart=0;};
        std::vector<Notice> notices;
        Notice askedEvent;                 // the event notice being answered (eventTitle empty: none)
        struct Snoozed {double at;std::wstring title;std::int64_t start;};
        std::vector<Snoozed> snoozedEvents;   // events to tell again (at: app clock)
        double noticesSince=-1;
        // Using the computer without a break (five minutes away counts as one).
        double activeSince=-1,nextRestAt=-1;
        // Google Calendar (with its address set): today's and the next two days' events, read
        // every half hour, and those already told about before they start.
        std::unique_ptr<CalendarFeed> calendar;
        std::vector<CalendarEvent> events;
        std::set<std::wstring> eventsTold;
        double nextCalendarFetch=15;
        std::unique_ptr<ApiServer> api;   // other programs driving the characters (with Settings::api)
        // The models in the settings as they were at start-up, and the day the settings were first
        // written: a character there with no closeness yet was had before it was counted.
        std::set<std::wstring> modelsBefore;
        std::wstring usingSince;
        double lastShotAt=-10;      // the album's last picture taken by hand (one a second)
        // A treasure from the dungeon shown on a character's palm (docs/Treasures.md): whose
        // (model path; empty when none), which, which hand, how she turned, when it began, when
        // she went quiet and when it is put away (-1: not yet), and its picture.
        struct Showing {std::wstring model,id;int side=0;float turn=0;double since=0,quietSince=-1,endAt=-1;bool peeked=false;POINT at{};} showing;
        TreasurePicture picture;
        bool diagnostic=false;    // --snapshot: no dialogs, settings not saved over the user's
        std::wstring ownLines;    // --own-lines: the user's lines file to use in its place (diagnostics)
        std::wstring fortsStrength;   // --forts-strength: Three Forts' strength file to use (diagnostics)
        std::wstring fortsCollection; // --forts-collection: its collected cards' file to use (diagnostics)
        std::wstring golfProgress;    // --golf-progress: golf's progress file to use (diagnostics)
        bool deviceLostTold=false;   // the GPU stopped and the user was told
        double clock=0,topmostCheck=0;
        std::uint32_t random=0x2545F491u;
        float Random01(){random^=random<<13;random^=random>>17;random^=random<<5;return (random&0xFFFFFF)/16777216.0f;}
    } app;

    // Visiting (a prototype, see Visit.hpp): the first character's picture goes to the other
    // side, and the other side's character stands on this desktop's floor line.
    void EndVisit();
    // The board games played with them (the games section, by EndVisit).
    constexpr std::uint8_t GameOthello=1,GameGomoku=2,GameShogi=3,GameChess=4;
    // The card games (dealt alike on both sides from a seed each gives half of), in the menu's order.
    constexpr std::uint8_t GamePoker=5;
    constexpr std::uint8_t GameGinRummy=6;
    constexpr std::uint8_t GamePageOne=7;
    constexpr std::uint8_t GameOldMaid=8;
    constexpr std::uint8_t GameHanafuda=9;
    constexpr std::uint8_t GameForts=10;
    constexpr std::uint8_t GameMahjong=11;
    constexpr std::uint8_t VisitCardGames[]={GamePoker,GameGinRummy,GamePageOne,GameOldMaid,GameHanafuda,GameForts,GameMahjong};
    std::wstring GameTitle(std::uint8_t game);
    bool GameBusy();
    struct VisitState
    {
        bool menu=false;                       // --visit: the menu offers it
        std::unique_ptr<Visit::Link> link;
        Visit::Shown shown;                    // the other character here
        SpeechBubble bubble;                   // her lines
        Visit::Picture last;                   // her newest picture
        bool fresh=false;
        double lastAt=-1;                      // when it came (app clock)
        double sendAt=0;                       // when ours next goes
        std::uint32_t number=0;
        double feetX=0;                        // where her feet are on this screen
        float turn=0;                          // ours turned toward her (UpdateFacing)
        double faceUntil=-1;                   // after a line, facing her a while
        Visit::Status told=Visit::Status::Off; // the state last told
        int linesSent=0,linesHeard=0;
        float shift=0;                         // --visit ... shift <m>: hers shown this far over (tests on one computer)
        // Games together (the board only; the two watch from the desktop): an invitation of
        // ours waiting for its answer, one of theirs being answered (the box under ours).
        bool invited=false,inviterBlack=false;   // inviterBlack: we start first
        std::uint32_t seedHalf=0;              // our half of a card game's seed (the inviter's)
        std::uint8_t game=0;                   // the game invited to, or open (GameOthello...)
        ChoiceBox answer;
        bool answering=false;
        std::wstring autoGame;                 // --visit ... game othello|gomoku|shogi|chess: invite as soon as connected (tests)
        bool autoPlay=false;                   // --visit ... auto: accept and play by themselves (tests)
        bool gameOpen=false;                   // our board for a game with them is open
        bool logging=false;                    // --visit ... log: measure and record each picture (costs time)
        int refused=0;                         // her pictures passed over (too large, too far off)
        int hiddenFrames=0;                    // frames she was taken down while the line was up
        double holdAt=0,holdFor=0;             // --visit ... hold <at> <s>: our loop held that long then (as a menu does; tests)
        // Going visiting: who waits in the home is looked for, then chosen from a list.
        Visit::Finder finder;
        bool finding=false;
        int findAuto=0;                        // --visit find <port>: join the first found (tests); the port
        std::vector<Visit::Host> found;        // the last list (also for the report)
        std::wstring findCode;                 // --visit find ... code X
        // Ours as measured each frame drawn: a picture comes back from the GPU a frame or two
        // late, and goes out with its own frame's marks (the window moves and resizes meanwhile).
        struct Marks {std::uint64_t frame=0;float feetX=0,feetY=0,headX=0,headY=0,pixelsPerMetre=1,x=0,floorHalf=0;};
        // The floor both share: half its width, metres from the middle of each screen (the
        // narrower screen's; 0 until hers is known). Ours keeps to it, walking back onto it.
        float floorHalf=0;
        float floorLimit=0;                    // --visit ... floor <m>: our floor taken as at most this half (tests)
        double backAt=0;
        int walkedBack=0;
        std::deque<Marks> marks;
        int unmatched=0;                       // pictures whose frame's marks were gone
        bool lateMarks=false;                  // --visit ... latemarks: the newest marks instead (to compare)
        // Hers on this screen, picture to picture: the largest step, and steps against the way
        // she was going (a jerk back while walking).
        double previousFeetX=0,previousStep=0,largestStep=0;
        int steps=0,backSteps=0;
        // Her body (the middle of what is drawn) on this screen, picture to picture, and when
        // each picture was shown: what the eye follows.
        double bodyX=0,previousBodyStep=0;
        int bodyBack=0;
        // Jitter while she walks: the body's second difference over three pictures shown at
        // even spacing (0 for steady walking), px.
        double bodyX0=0,bodyAt0=-1;
        std::vector<double> jitter;
        // Each picture of hers shown (diagnostics: written beside the snapshot): when, its
        // number, where she stands (m), its feet and the drawn part's middle in it (px), its
        // pixels a metre, and where that middle fell on this screen.
        struct Shown {double at;std::uint32_t number;float x,feetX,middle,ppm;double screen;};
        std::vector<Shown> shownLog;
        // Ours as sent (the same measures, before coding), and as drawn before any cutting.
        struct Sent {double at;std::uint32_t number;float x,feetX,middle,ppm,rawFeetX,rawMiddle;};
        std::vector<Sent> sentLog;
        std::vector<double> bodySteps,gaps;
        double shownAt=-1;
        // H.264 (VisitVideo.hpp) when both sides can, else pictures as they are.
        Visit::VideoEncoder encoder;
        Visit::VideoDecoder decoder;
        bool video=false;                      // ours goes as H.264 on this connection
        bool keyNext=true;                     // the next coded frame starts a new run
        std::deque<Visit::Picture> codingMarks,decodingMarks;   // marks of frames inside the coders, in order
        // Hers decoded, waiting to be shown one at a time at about the rate they were sent
        // (they can come two at once), catching up when more than a few wait.
        std::deque<Visit::Picture> ready;
        double readyShownAt=-1;
        int encoded=0,decoded=0,skipped=0,decodeErrors=0;
        double encodeSeconds=0,decodeSeconds=0;
        std::uint64_t codedBytes=0;
        static constexpr int VideoBitsPerSecond=1'500'000;   // moving, at SendRate
        // Standing still (idle motion and all, only small changes): fewer frames, fewer bits;
        // moving again: back at once. Measured each SendRate tick against the frame before.
        static constexpr double StillRate=8,StillAfter=0.5;
        static constexpr int StillBitsPerSecond=300'000;
        static constexpr double StillBelow=2.0;   // mean change per sampled channel where she is drawn, 0-255 (standing: about 1.3 at the middle)
        std::vector<std::uint8_t> previousSample;  // every 4th pixel of the frame before
        float lastSentX=0;
        double movingAt=-1e9,stillSendAt=0;
        bool slow=false;
        std::vector<double> motions;
        int fastFrames=0,slowFrames=0;
        std::uint64_t fastBytes=0,slowBytes=0;
        double slowSeconds=0,startedAt=-1;
        static constexpr size_t VideoBacklogLimit=192*1024;   // bytes still to go before frames are left out
        static constexpr int MaxHeight=500;    // pictures are sent at most this high
        static constexpr double ModelHeight=400;   // her height in the pictures sent, px (the frame is 512)
        int fitShrunk=0,fitFrames=0,cutFrames=0,movedFrames=0;
        double outSeconds=0,inSeconds=0;       // UpdateVisit's time: ours out, hers in and shown
        int updates=0;   // frames sent, cut out (feet not at their point), shrunk further to fit
        double fitLeast=1;
        int widest=0;                          // the widest drawn part, px
        float ppmLeast=1e9f,ppmMost=0;         // hers as received: pixels a metre in her frames
        static constexpr double SendRate=30;   // pictures a second while moving (20 looked choppy walking)
    } visit;

    CharacterSettings& Own(const Mascot& m){return app.settings.characters[m.slot];}

    void Trace(const wchar_t* format,...);
    bool RegisterAlbumHotkey();
    struct OwnedTreasure {size_t index;std::wstring id,name;Dungeon::Record::Found found;};
    std::vector<OwnedTreasure> TreasuresOf(const std::wstring& modelPath);
    std::wstring DateText(const std::wstring& date);
    void ShowTreasure(Mascot& m,size_t index);
    void UpdateShowing(Mascot& m);
    Mascot* ShowingTreasure();
    void MoveAlbum(Settings& current,const std::wstring& chosen);

    // Points for something she and the user did together (docs/Bond.md), saved as they come.
    // Not in diagnostic runs, which must leave the user's data alone.
    void AddBond(Mascot& m,BondAction action)
    {
        if(!app.settings.bond||app.diagnostic||!m.bond.Add(action))return;
        m.bond.Save();
        Trace(L"%.1f bond: %lld (%s)",app.clock,m.bond.Points(),m.modelPath.c_str());
    }

    // The stages' names, and how she is asked to talk at each.
    struct BondStage {const wchar_t* name;const wchar_t* englishName;const wchar_t* tone;const wchar_t* englishTone;};
    constexpr BondStage BondStages[Bond::Stages]={
        {L"はじめまして",L"just met",L"まだ出会ったばかりです",L"You have only just met"},
        {L"顔なじみ",L"getting familiar",L"少し打ち解けてきたところです",L"You are getting used to each other"},
        {L"なかよし",L"friends",L"気軽に話せる仲です",L"You are friends and talk easily"},
        {L"大のなかよし",L"close friends",L"とても親しく、冗談も言い合える仲です",L"You are close and can joke with each other"},
        {L"相棒",L"partners",L"長く一緒にいて、心から信頼し合っている相棒です",L"You have been together a long time and trust each other completely"}};

    std::wstring BondStageName(const Mascot& m)
    {
        const auto& s=BondStages[m.bond.Stage()];
        return English()?s.englishName:s.name;
    }

    // How close she and the user are, for the system prompt: the way she talks follows it,
    // her persona first.
    std::wstring BondPrompt(const Mascot& m)
    {
        const auto& s=BondStages[m.bond.Stage()];
        const std::wstring points=std::to_wstring(m.bond.Points()),days=std::to_wstring(m.bond.DaysTogether());
        const std::wstring& first=m.bond.FirstDay();
        if(English())
            return L"\nHow close you and the person you talk with are: \""+std::wstring(s.englishName)+L"\" (closeness "+points+L", "+days+
                   L" days spent together"+(first.empty()?L"":L", first met on "+first)+L"). "+s.englishTone+L". "
                   L"Keep to the way of talking in your persona, and never be colder or more distant than it.\n";
        return L"\n話し相手との仲は「"+std::wstring(s.name)+L"」です（なかよし度"+points+L"、一緒に過ごした日"+days+L"日"+
               (first.empty()?L"":L"、初めて会ったのは"+first)+L"）。"+s.tone+L"。"
               L"話し方は人物設定に合わせ、人物設定より冷たく、よそよそしくはしないでください。\n";
    }

    // An event about character m for the programs listening on the API (GET /events);
    // more: further JSON members ("\"part\":\"head\"").
    void Emit(const char* event,const Mascot& m,const std::string& more={})
    {
        if(app.api)app.api->Publish(event,"{\"character\":"+std::to_string(m.slot+1)+(more.empty()?"":","+more)+"}");
    }

    // A program listening on the API holds the conversation (instead of the LLM).
    bool ExternalChat(){return app.api&&app.api->ExternalChat();}

    // Now and then, about every so many minutes: a third sooner or later at random.
    double Interval(int minutes){return minutes*60.0*(2.0/3.0+app.Random01()*2.0/3.0);}

    // From the start of one chat between characters to the next. Every minute is meant as
    // that: a chat longer than a minute is followed by the next as soon as it ends.
    double BanterInterval(){return app.settings.banterMinutes<=1?60.0:Interval(app.settings.banterMinutes);}

    // Taking part in a conversation between characters (getting together for it, or talking).
    bool InBanter(const Mascot& m)
    {
        return app.banter.stage!=App::Banter::Stage::None&&(&m==app.banter.first||&m==app.banter.second);
    }

    // The one she is talking with, while they talk.
    Mascot* BanterPartner(const Mascot& m)
    {
        const auto& b=app.banter;
        if(b.stage!=App::Banter::Stage::Talking)return nullptr;
        return &m==b.first?b.second:&m==b.second?b.first:nullptr;
    }

    void SaveWindowPosition(Mascot& m);
    void RaiseOverlays();

    // Behaviour trace for diagnosis: written only when MIKUMIKUDESKTOPPERCH_LOG names a file.
    void Trace(const wchar_t* format,...)
    {
        static const std::wstring path=[]{wchar_t p[MAX_PATH]{};return GetEnvironmentVariableW(L"MIKUMIKUDESKTOPPERCH_LOG",p,MAX_PATH)?std::wstring(p):std::wstring();}();
        if(path.empty())return;
        wchar_t text[512]{};
        va_list args;
        va_start(args,format);
        vswprintf_s(text,format,args);
        va_end(args);
        if(FILE* f=nullptr;_wfopen_s(&f,path.c_str(),L"a, ccs=UTF-8")==0&&f){fwprintf(f,L"%s\n",text);fclose(f);}
    }

    int ShowMessage(const std::wstring& text,UINT type);

    // Speaking aloud: each phrase of a reply goes to the voice engine (in the chosen voice).
    void ApplyVoiceSettings(Mascot& m)
    {
        if(!app.settings.voice){m.speech.SetVoice(nullptr);m.voice.reset();return;}
        if(!m.voice)m.voice=std::make_unique<VoiceEngine>(m.hwnd);
        m.speech.SetVoice([&m](const std::wstring& text){
            return m.voice->Speak({app.settings.voiceDirect,app.settings.voiceEndpoint,app.settings.voiceFolder,app.settings.voiceStyleStrength/100.0,
                                   Own(m).irodoriVoice,Own(m).irodoriCaption},Own(m).voiceSpeaker,text);});
    }

    void ApplyProceduralSettings(Mascot& m)
    {
        m.model.SetProcedural(app.settings.blink,app.settings.breath,app.settings.lookAtMouse);
        m.model.SetPhysicsFilter(app.settings.physicsFilter);
        m.model.SetDisabledGestures(app.settings.DisabledGesturesOf(Own(m)));
        m.renderer.SetSelfShadow(app.settings.selfShadow);
        m.renderer.SetLight(static_cast<float>(app.settings.lightAzimuth),static_cast<float>(app.settings.lightElevation));
    }

    // Rest-pose size and centre of the model; world y=0 is the ground.
    struct ModelFrame {float cx,cz,height,width,top;};
    ModelFrame ModelFrameOf(Mascot& m)
    {
        const auto lo=m.model.BoundsMin(),hi=m.model.BoundsMax();
        return {(lo[0]+hi[0])*0.5f,(lo[2]+hi[2])*0.5f,std::max(hi[1]-lo[1],1.0f),std::max(hi[0]-lo[0],1.0f),hi[1]};
    }

    // The point placed on the surface line: centre of the feet, at the bottom front of the
    // soles (projecting the feet's centre would let perspective sink the toes below the line).
    std::array<float,3> GroundAnchor(Mascot& m)
    {
        const ModelFrame frame=ModelFrameOf(m);
        return {frame.cx+m.model.RootOffset(),m.model.BoundsMin()[1],m.model.SoleFrontZ()};
    }

    // The rest pose with a little room; m.extent starts here and grows while hair spreads.
    Extent BaseExtent(Mascot& m)
    {
        const ModelFrame frame=ModelFrameOf(m);
        // Generous from the start (sitting legs, spread hair, warp sparkles): every resize moves
        // the window while the old frame is still on screen, which shows as a sideways jump.
        return {std::max(frame.width*0.65f,0.8f*frame.height),frame.top+0.25f*frame.height,-0.5f*frame.height};
    }

    // Above this size the frame is drawn at this size's resolution and scaled up on screen, so
    // a very large mascot costs the GPU no more than this.
    constexpr int SharpScaleLimit=300;

    // The size on screen is in MMD's units, the same for every model: Height/Scale is what a
    // model of this height (a typical one, in MMD units) gets, with a little room. A taller or
    // shorter model shows taller or shorter, as in MMD, and accessories reaching past the head
    // (which widen the model's bounds) do not shrink it.
    constexpr float ReferenceModelHeight=20;

    // Model size on screen follows Height/Scale; the window covers m.extent at that size.
    SIZE WindowSizeFor(Mascot& m,int scalePercent)
    {
        m.renderer.SetResolutionScale(std::min(1.0f,static_cast<float>(SharpScaleLimit)/std::max(scalePercent,1)));
        const int modelPixels=MulDiv(MulDiv(app.settings.windowHeight,static_cast<int>(GetDpiForSystem()),96),scalePercent,100);
        m.pixelsPerUnit=modelPixels/(ReferenceModelHeight*1.1f);
        return {static_cast<LONG>(std::lround(2*m.extent.halfWidth*m.pixelsPerUnit)),
                static_cast<LONG>(std::lround((m.extent.top-m.extent.bottom)*m.pixelsPerUnit))};
    }

    // The camera follows センター's walking travel, so the window moves instead of the model leaving it.
    void UpdateCamera(Mascot& m)
    {
        const ModelFrame frame=ModelFrameOf(m);
        const float fovY=DirectX::XMConvertToRadians(30.0f);
        const float cx=frame.cx+m.model.RootOffset(),cy=(m.extent.top+m.extent.bottom)*0.5f;
        const float distance=(m.extent.top-m.extent.bottom)*0.5f/std::tan(fovY*0.5f);
        // app.viewYaw orbits the camera for diagnostic side views (always 0 in normal use).
        const float ex=cx-std::sin(app.viewYaw)*distance,ez=frame.cz-std::cos(app.viewYaw)*distance;
        m.renderer.SetCamera(DirectX::XMVectorSet(ex,cy,ez,1),DirectX::XMVectorSet(cx,cy,frame.cz,1),fovY);
    }

    // Screen position of the model's ground point (centre of the feet).
    POINT GroundPointOnScreen(Mascot& m)
    {
        const POINT p=m.renderer.Project(GroundAnchor(m));
        return {static_cast<LONG>(std::lround(m.windowX))+p.x,static_cast<LONG>(std::lround(m.windowY))+p.y};
    }

    // Resize the window for a scale and extent, keeping the model exactly where it is on screen.
    bool ApplyFrame(Mascot& m,int scalePercent,const Extent& extent)
    {
        const POINT before=GroundPointOnScreen(m);
        const Extent previous=m.extent;
        m.extent=extent;
        const SIZE size=WindowSizeFor(m,scalePercent);
        std::wstring error;
        if(!m.renderer.Resize(static_cast<unsigned>(size.cx),static_cast<unsigned>(size.cy),error))
        {
            m.extent=previous;
            WindowSizeFor(m,app.settings.scale);
            return false;
        }
        m.windowSize=size;
        UpdateCamera(m);
        const POINT inWindow=m.renderer.Project(GroundAnchor(m));
        const double x=before.x-inWindow.x,y=before.y-inWindow.y;
        // A held mascot must stay under the cursor: shift the grab offset with the window.
        m.dragOffset.x+=static_cast<LONG>(std::lround(m.windowX-x));
        m.dragOffset.y+=static_cast<LONG>(std::lround(m.windowY-y));
        m.windowX=x;m.windowY=y;
        return true;
    }

    // Every quarter second: grow the window when hair or limbs reach past it (physics can
    // spread long hair far sideways or upward), shrink back once the pose has settled.
    void UpdateExtent(Mascot& m,double dt)
    {
        m.extentCheck+=dt;
        if(m.extentCheck<0.25)return;
        const double elapsed=m.extentCheck;
        m.extentCheck=0;
        std::array<float,3> lo{},hi{};
        if(!m.model.BoneBounds(lo,hi))return;
        const ModelFrame frame=ModelFrameOf(m);
        const float c=frame.cx+m.model.RootOffset(),margin=0.07f*frame.height;
        Extent need{std::max(std::abs(lo[0]-c),std::abs(hi[0]-c))+margin,hi[1]+margin,lo[1]-margin};
        // Hanging, everything below the edge is hidden behind the window: no room needed there.
        if(m.model.CurrentActivity()==Activity::Hang)need.bottom=std::max(need.bottom,-0.3f*frame.height);
        const Extent base=BaseExtent(m);
        // A built-in clip that carries her off: the room for all of it now, before she gets there
        // (bones alone would leave a long tail or hair cut off at the window's edge).
        const float reach=m.model.GestureReach();
        if(reach>0)need.halfWidth=std::max(need.halfWidth,base.halfWidth+reach);
        // The clip's travel is added to the usual limit, but bones are not followed past it: a
        // bone parked far off (a model's hidden glasses at y -955 under the head) swung hundreds
        // of units out as the head tilted, and the window grew past what the GPU can draw.
        const float widest=1.6f*frame.height+reach;
        Extent& e=m.extent;
        if(need.halfWidth>e.halfWidth||need.top>e.top||need.bottom<e.bottom)
        {
            // Grow with headroom so a swinging ponytail does not resize every check.
            const Extent grown{std::min(std::max(e.halfWidth,need.halfWidth*1.15f),widest),
                               std::min(std::max(e.top,need.top+0.05f*frame.height),frame.top+0.8f*frame.height),
                               std::max(std::min(e.bottom,need.bottom-0.05f*frame.height),-0.6f*frame.height)};
            ApplyFrame(m,app.settings.scale,grown);
            m.extentCalm=0;
        }
        else
        {
            // Shrink toward what the pose needs now (never below the rest framing) once the
            // window has been clearly too large for 4 seconds. Some models' hair bones sit
            // outside the rest framing even when still, so "fits the base" is not the test.
            const Extent desired{std::max(base.halfWidth,need.halfWidth*1.15f),std::max(base.top,need.top+0.05f*frame.height),
                                 std::min(base.bottom,need.bottom-0.05f*frame.height)};
            const bool tooLarge=e.halfWidth>desired.halfWidth*1.1f||e.top>desired.top+0.1f*frame.height||e.bottom<desired.bottom-0.1f*frame.height;
            m.extentCalm=tooLarge?m.extentCalm+elapsed:0;
            if(m.extentCalm>=4.0){ApplyFrame(m,app.settings.scale,desired);m.extentCalm=0;}
        }
    }

    double CenterX(Mascot& m){return m.windowX+m.windowSize.cx*0.5;}   // model centre on screen

    RECT WorkAreaOfWindow(Mascot& m)
    {
        return WorkAreaAt({static_cast<LONG>(CenterX(m)),static_cast<LONG>(m.windowY+m.windowSize.cy/2)});
    }

    // Screen y of the surface under the feet: a window's top edge, or the ground line (the
    // taskbar top when the taskbar is at the bottom, otherwise the bottom of the screen; both
    // are the work area's bottom edge).
    double SurfaceLine(Mascot& m)
    {
        return m.surfaceWindow?static_cast<double>(m.surfaceRect.top):static_cast<double>(WorkAreaOfWindow(m).bottom);
    }

    // Horizontal range the model centre may use on the current surface.
    void SurfaceRange(Mascot& m,double& left,double& right)
    {
        const double half=ModelFrameOf(m).width*0.5*m.pixelsPerUnit;
        const RECT r=m.surfaceWindow?m.surfaceRect:WorkAreaOfWindow(m);
        left=r.left+half;right=r.right-half;
        // Visiting: the first character keeps to the floor both screens share (UpdateVisit).
        if(!m.surfaceWindow&&visit.floorHalf>0&&!app.mascots.empty()&&&m==app.mascots.front().get())
        {
            const double middle=(r.left+r.right)*0.5,reach=visit.floorHalf*m.pixelsPerUnit/0.08-half;
            left=std::max(left,middle-reach);
            right=std::min(right,middle+reach);
        }
        if(left>right)left=right=(r.left+r.right)*0.5;
    }

    // Window top that puts world y=0 (the feet) on a screen line.
    double WindowYForLine(Mascot& m,double line)
    {
        return line-m.renderer.Project(GroundAnchor(m)).y;
    }
    double GroundedWindowY(Mascot& m){return WindowYForLine(m,SurfaceLine(m));}
    double FeetLine(Mascot& m){return m.windowY+m.renderer.Project(GroundAnchor(m)).y;}

    // Takes effect with the next frame drawn (see PlaceFrame).
    void MoveWindowTo(Mascot& m,double x,double y)
    {
        m.windowX=x;m.windowY=y;
    }

    POINT WindowPixel(Mascot& m){return {static_cast<LONG>(std::lround(m.windowX)),static_cast<LONG>(std::lround(m.windowY))};}

    // Screen rectangle of the drawn frame.
    RECT FrameRect(Mascot& m)
    {
        const POINT p=WindowPixel(m);
        return {p.x,p.y,p.x+m.windowSize.cx,p.y+m.windowSize.cy};
    }

    // The stage covers the work area of the monitor under the frame's centre: not the whole
    // monitor, which would make the taskbar treat it as a full-screen window. Crossing to
    // another monitor moves the stage (the only window move left). A monitor without a taskbar
    // (or with one that hides itself) has a work area as large as itself: a row less there, or
    // Windows takes the stage for a full-screen app, and she hides from herself.
    RECT StageRectAt(POINT point)
    {
        MONITORINFO info{sizeof(info)};
        GetMonitorInfoW(MonitorFromPoint(point,MONITOR_DEFAULTTONEAREST),&info);
        RECT stage=info.rcWork;
        if(EqualRect(&stage,&info.rcMonitor))--stage.bottom;
        return stage;
    }

    void UpdateStage(Mascot& m)
    {
        const RECT frame=FrameRect(m);
        const RECT work=StageRectAt({(frame.left+frame.right)/2,(frame.top+frame.bottom)/2});
        if(EqualRect(&work,&m.stage))return;
        m.stage=work;
        SetWindowPos(m.hwnd,nullptr,work.left,work.top,work.right-work.left,work.bottom-work.top,SWP_NOZORDER|SWP_NOACTIVATE);
    }

    // Before each frame: where it goes in the stage, plus the fraction of a pixel rounded off.
    void PlaceFrame(Mascot& m)
    {
        UpdateStage(m);
        const POINT p=WindowPixel(m);
        m.renderer.SetVisualOffset(p.x-m.stage.left,p.y-m.stage.top);
        m.renderer.SetPixelOffset(static_cast<float>(m.windowX-p.x),static_cast<float>(m.windowY-p.y));
    }

    double ModelHeightPixels(Mascot& m){return ModelFrameOf(m).top*m.pixelsPerUnit;}

    // Scale around the feet: each model's ground point stays where it is on screen. The size
    // is the same for every character (models of different heights keep their proportions).
    void ApplyScale(int percent)
    {
        const int previous=app.settings.scale;
        for(size_t i=0;i<app.mascots.size();++i)
            if(Mascot& m=*app.mascots[i];!ApplyFrame(m,percent,m.extent))
            {
                for(size_t j=0;j<i;++j)ApplyFrame(*app.mascots[j],previous,app.mascots[j]->extent);
                ShowMessage(T(L"ウィンドウの大きさを変更できませんでした。",L"Could not resize the window."),MB_ICONERROR);
                return;
            }
        app.settings.scale=percent;
        for(const auto& m:app.mascots)Own(*m).x=static_cast<int>(m->windowX);
        app.settings.Save(app.settingsPath);
    }

    double ModelHalfWidthPixels(Mascot& m){return ModelFrameOf(m).width*0.5*m.pixelsPerUnit;}

    // Walk (or run) so the model centre reaches targetX on the current surface.
    void StartWalk(Mascot& m,double targetX,Activity gait=Activity::Walk)
    {
        double left,right;
        SurfaceRange(m,left,right);
        m.walkTargetX=std::clamp(targetX,left,right);
        if(std::abs(m.walkTargetX-CenterX(m))<8)return;
        m.walkDirection=m.walkTargetX>CenterX(m)?1:-1;
        m.model.SetActivity(gait,m.walkDirection);
    }

    void StopGroundActivity(Mascot& m)
    {
        m.model.SetActivity(Activity::Idle);
        m.nextDecision=app.clock+10+app.Random01()*20;
        if(m.restPoseAt==-2)m.restPoseAt=app.clock+0.4;   // stepped aside: rest again right there
    }

    // The opened motion is playing, or about to (standing up for it): nothing else starts.
    // Also while it is due and on its way (standing up, warping): nothing else may start then.
    bool MotionBusy(Mascot& m)
    {
        if(InBanter(m)||&m==app.asker||&m==app.alarmTeller)return true;   // staying for the conversation, or for an answer
        if(m.model.Reacting())return true;   // answering a click
        // An idle motion plays to its end (or its loop's) before she walks off or sits down.
        if(m.model.CurrentActivity()==Activity::Idle&&!m.model.IdleMotionAtBreak())return true;
        // So does a built-in clip that has carried her off: cut short, she would slide back.
        if(m.model.GestureReach()>0)return true;
        const bool due=m.model.HasMotion()&&!m.motionClosePending&&(m.motionRequested||app.clock>=m.nextMotionAt);
        return m.model.MotionPlaying()||app.clock<m.motionStartAt||due;
    }

    void BeginWarp(Mascot& m);

    // A click (press and release without dragging) at a screen point: the mascot reacts,
    // differently on the head. Walking, it stops first; on a trip (warp, jump) it does not.
    void OnClick(Mascot& m,POINT p)
    {
        if(m.place!=Place::Ground||m.travel!=Travel::None)return;
        const Activity a=m.model.CurrentActivity();
        bool head=false;
        if(std::array<float,3> h{};m.model.HeadPosition(h))
        {
            // Above the 頭 bone (the top of the neck) and within about a head's width of it.
            const RECT r=FrameRect(m);
            const POINT s=m.renderer.Project(h);
            const double unit=ModelHeightPixels(m);
            head=p.y<r.top+s.y+0.02*unit&&std::abs(p.x-(r.left+s.x))<0.12*unit;
        }
        if(a==Activity::Walk||a==Activity::Run)StopGroundActivity(m);
        Emit("click",m,head?"\"part\":\"head\"":"\"part\":\"body\"");
        if(m.model.React(head))Trace(L"%.1f click on the %s",app.clock,head?L"head":L"body");
        AddBond(m,BondAction::Click);
    }

    // Where the others stand on a surface line, or are on their way to: a spot there is taken.
    // Returns the x nearest to the wanted one (between left and right, model centres) that keeps
    // clear of them, or the wanted one when there is no such room.
    double FreeSpot(Mascot& m,double wanted,double line,double left,double right)
    {
        std::vector<std::pair<double,double>> taken;   // centre, room needed from it
        for(const auto& owned:app.mascots)
        {
            Mascot& other=*owned;
            if(&other==&m||other.inDungeon||other.inMahjong||other.inAirHockey||other.inTableTennis||other.inBowling||other.inHanafuda||other.inOthello||other.inGomoku||other.inShogi||other.inHexWar||other.inBlackjack||other.inOldMaid||other.inPoker||other.inGinRummy||other.inBlockTower||other.inPageOne||other.inChess||other.inSolitaire||other.inForts||other.inRuins||other.inGolf)continue;   // away (room is made again when she is back)
            const bool going=other.place==Place::Warping||other.place==Place::Jumping||other.travel!=Travel::None;
            if(std::abs((going?other.destinationLine:FeetLine(other))-line)>4)continue;
            const Activity a=other.model.CurrentActivity();
            const double x=going?other.destinationX:a==Activity::Walk||a==Activity::Run?other.walkTargetX:CenterX(other);
            taken.push_back({x,ModelHalfWidthPixels(m)+ModelHalfWidthPixels(other)});
        }
        auto clear=[&](double x){
            return x>=left-0.5&&x<=right+0.5&&std::none_of(taken.begin(),taken.end(),[&](const auto& t){return std::abs(x-t.first)<t.second*0.9;});
        };
        std::vector<double> candidates{std::clamp(wanted,left,right)};
        for(const auto& [x,room]:taken){candidates.push_back(x-room);candidates.push_back(x+room);}
        double best=wanted,distance=1e30;
        for(const double x:candidates)
            if(clear(x)&&std::abs(x-wanted)<distance){best=x;distance=std::abs(x-wanted);}
        return best;
    }

    // The opened motion plays once right after opening, then now and then (every 1.5 to 4
    // minutes) while the mascot stands or rests on a surface. Resting, it stands up first; it
    // then warps to the bottom right of the screen and plays the motion on the ground there.
    void UpdateMotionPlayback(Mascot& m)
    {
        const bool playing=m.model.MotionPlaying();
        if(m.motionWasPlaying&&!playing)
        {
            Trace(L"%.1f motion finished",app.clock);
            Emit("motionEnd",m,m.apiMotion?"\"fromApi\":true":"\"fromApi\":false");
            m.nextMotionAt=app.clock+90+app.Random01()*150;
            if(m.motionClosePending){std::wstring error;m.model.SetMotion({},error);m.motionClosePending=false;}
            if(m.apiMotion){std::wstring error;m.model.SetMotion(Own(m).motionPath,error);m.apiMotion=false;}
            if(m.surfaceWindow&&m.restPose!=Activity::Idle)m.restPoseAt=app.clock+0.8;
        }
        m.motionWasPlaying=playing;
        if(playing)
        {
            if(m.place!=Place::Ground)m.model.StopMotion();
            return;
        }
        if(!m.model.HasMotion()||m.motionClosePending||(!m.motionRequested&&app.clock<m.nextMotionAt))return;
        if(InBanter(m)&&!m.motionRequested)return;   // not in the middle of a conversation
        // Now and then (not when just opened): between idle motions, not in the middle of one.
        if(!m.motionRequested&&m.model.CurrentActivity()==Activity::Idle&&!m.model.IdleMotionAtBreak())return;
        if(m.place!=Place::Ground||m.travel!=Travel::None)return;
        const Activity a=m.model.CurrentActivity();
        if(a==Activity::Walk||a==Activity::Run||a==Activity::Jump)return;
        if(a!=Activity::Idle)
        {
            m.restPose=a;
            m.model.SetActivity(Activity::Idle);
            m.motionStartAt=app.clock+0.8;
            return;
        }
        if(app.clock<m.motionStartAt)return;
        // Dance on the ground at the bottom right of the screen: warp there first. One another
        // program asked for plays where she stands, unless that is on a window. Staying put, every
        // one plays where she stands.
        if(!app.settings.stayPut&&(!m.apiMotion||m.surfaceWindow))
        {
            const RECT work=WorkAreaOfWindow(m);
            const double edge=work.right-ModelHalfWidthPixels(m)-16;
            const double spotX=FreeSpot(m,edge,work.bottom,work.left+ModelHalfWidthPixels(m),edge);
            if(m.surfaceWindow||std::abs(CenterX(m)-spotX)>24)
            {
                m.destinationWindow=nullptr;
                m.destinationLine=work.bottom;
                m.destinationX=spotX;
                BeginWarp(m);
                return;
            }
        }
        Trace(L"%.1f motion starts",app.clock);
        m.motionRequested=false;
        m.restPoseAt=-1;
        m.model.PlayMotion();
        m.motionWasPlaying=true;
    }

    // Occasionally walk somewhere when left alone on the ground. Sitting is kept for window
    // edges: on the taskbar the legs would hang off the screen.
    void UpdateAutoBehavior(Mascot& m)
    {
        if(!app.settings.autoBehavior||app.settings.stayPut||m.place!=Place::Ground||m.surfaceWindow||m.travel!=Travel::None||MotionBusy(m))return;
        if(m.model.CurrentActivity()!=Activity::Idle||app.clock<m.nextDecision)return;
        if(app.Random01()<0.6f)
        {
            double left,right;
            SurfaceRange(m,left,right);
            const double distance=(120+app.Random01()*380)*(app.Random01()<0.5f?-1:1);
            double target=CenterX(m)+distance;
            if(target<left||target>right)target=CenterX(m)-distance;
            target=FreeSpot(m,std::clamp(target,left,right),FeetLine(m),left,right);
            Trace(L"%.1f auto walk to %.0f",app.clock,target);
            StartWalk(m,target);
        }
        m.nextDecision=app.clock+15+app.Random01()*25;
    }

    // Resting on a window, now and then she moves along it with a window motion that moves (one
    // on the same side of the window, behind or in front), then rests again where it ends.
    void UpdateWindowMove(Mascot& m)
    {
        const Activity a=m.model.CurrentActivity();
        if(m.windowMoving&&a!=Activity::Walk)m.windowMoving=false;   // picked up, or it ended
        if(!app.settings.autoBehavior||app.settings.stayPut||m.place!=Place::Ground||!m.surfaceWindow||m.travel!=Travel::None||m.dozing)return;
        if((a!=Activity::Sit&&a!=Activity::Hang)||MotionBusy(m)||app.clock<m.nextWindowMove)return;
        m.nextWindowMove=app.clock+20+app.Random01()*40;
        const int clip=m.model.ChooseMove(m.model.DrawnBehind(),app.Random01());
        if(clip<0)return;
        double left,right;
        SurfaceRange(m,left,right);
        const double distance=(80+app.Random01()*240)*(app.Random01()<0.5f?-1:1);
        double target=CenterX(m)+distance;
        if(target<left||target>right)target=CenterX(m)-distance;
        target=FreeSpot(m,std::clamp(target,left,right),FeetLine(m),left,right);
        if(std::abs(target-CenterX(m))<40)return;
        Trace(L"%.1f window move to %.0f with window motion %d",app.clock,target,clip);
        m.windowMoving=true;
        m.restPoseAt=-1;
        m.model.SetWindowMotion(clip);
        StartWalk(m,target);
    }

    // Standing still on top of another character (dropped there, or both came to the same
    // place): step aside to free room on the same surface. When both could move, the one added
    // later does; one in the middle of something moves once it is done.
    void MakeRoom(Mascot& m)
    {
        if(app.settings.stayPut||m.watchingMahjong||app.clock<m.roomCheckAt)return;   // watchers may stand together
        m.roomCheckAt=app.clock+0.5;
        auto still=[](Mascot& c){
            const Activity a=c.model.CurrentActivity();
            return c.place==Place::Ground&&c.travel==Travel::None&&a!=Activity::Walk&&a!=Activity::Run&&a!=Activity::Jump;
        };
        auto movable=[](Mascot& c){
            return c.place==Place::Ground&&c.travel==Travel::None&&c.model.CurrentActivity()==Activity::Idle&&
                   !MotionBusy(c)&&!c.dozing&&!c.chatInput.IsOpen();
        };
        if(!movable(m))return;
        const double line=FeetLine(m);
        for(const auto& owned:app.mascots)
        {
            Mascot& other=*owned;
            if(&other==&m||other.inDungeon||other.inMahjong||other.inAirHockey||other.inTableTennis||other.inBowling||other.inHanafuda||other.inOthello||other.inGomoku||other.inShogi||other.inHexWar||other.inBlackjack||other.inOldMaid||other.inPoker||other.inGinRummy||other.inBlockTower||other.inPageOne||other.inChess||other.inSolitaire||other.inForts||other.inRuins||other.inGolf||!still(other)||std::abs(FeetLine(other)-line)>4)continue;
            if(std::abs(CenterX(other)-CenterX(m))>=(ModelHalfWidthPixels(m)+ModelHalfWidthPixels(other))*0.6)continue;
            if(movable(other)&&other.slot>m.slot)continue;   // that one steps aside instead
            double left,right;
            SurfaceRange(m,left,right);
            const double target=FreeSpot(m,CenterX(m),line,left,right);
            if(std::abs(target-CenterX(m))<8)return;   // no room on this surface
            Trace(L"%.1f character %zu makes room: to %.0f",app.clock,m.slot,target);
            StartWalk(m,target,std::abs(target-CenterX(m))>ModelHeightPixels(m)?Activity::Run:Activity::Walk);
            if(m.surfaceWindow)m.restPoseAt=-2;   // rest again where the walk ends
            return;
        }
    }

    // A game the others watch (mahjong, hover hockey or the ruins, its window up and not minimized), and where
    // its window is.
    bool GameWindowRect(RECT& r){return MahjongWindowRect(r)||HanafudaWindowRect(r)||OthelloWindowRect(r)||GomokuWindowRect(r)||ShogiWindowRect(r)||HexWarWindowRect(r)||BlackjackWindowRect(r)||OldMaidWindowRect(r)||PokerWindowRect(r)||GinRummyWindowRect(r)||PageOneWindowRect(r)||BlockTowerWindowRect(r)||FortsWindowRect(r)||ChessWindowRect(r)||SolitaireWindowRect(r)||AirHockeyWindowRect(r)||TableTennisWindowRect(r)||BowlingWindowRect(r)||RuinsWindowRect(r)||GolfWindowRect(r);}
    bool GameWindowForeground()
    {
        const HWND front=GetForegroundWindow();
        return front&&((MahjongWindowOpen()&&front==MahjongWindowHandle())||(HanafudaWindowOpen()&&front==HanafudaWindowHandle())||(OthelloWindowOpen()&&front==OthelloWindowHandle())||(GomokuWindowOpen()&&front==GomokuWindowHandle())||(ShogiWindowOpen()&&front==ShogiWindowHandle())||(HexWarWindowOpen()&&front==HexWarWindowHandle())||(BlackjackWindowOpen()&&front==BlackjackWindowHandle())||(OldMaidWindowOpen()&&front==OldMaidWindowHandle())||(PokerWindowOpen()&&front==PokerWindowHandle())||(GinRummyWindowOpen()||BlockTowerWindowOpen()&&front==GinRummyWindowHandle())||(PageOneWindowOpen()&&front==PageOneWindowHandle())||(BlockTowerWindowOpen()&&front==BlockTowerWindowHandle())||(ChessWindowOpen()&&front==ChessWindowHandle())||(SolitaireWindowOpen()&&front==SolitaireWindowHandle())||(AirHockeyWindowOpen()&&front==AirHockeyWindowHandle())||(TableTennisWindowOpen()&&front==TableTennisWindowHandle())||(BowlingWindowOpen()&&front==BowlingWindowHandle())||(RuinsWindowOpen()&&front==RuinsWindowHandle())||(GolfWindowOpen()&&front==GolfWindowHandle()));
    }

    // While another one plays mahjong or hover hockey (its window up and not minimized), one standing on the
    // ground or a window's edge steps aside so she is not in front of the window, and watches:
    // turned toward it, looking at it (see UpdateFacing, UpdateLook), without the gestures and
    // clips of standing about; now and then she thinks over a move or nods.
    void UpdateWatching(Mascot& m)
    {
        RECT r{};
        const bool watch=!m.inMahjong&&!m.inDungeon&&!m.inAirHockey&&!m.inTableTennis&&!m.inBowling&&!m.inHanafuda&&!m.inOthello&&!m.inGomoku&&!m.inShogi&&!m.inHexWar&&!m.inBlackjack&&!m.inOldMaid&&!m.inPoker&&!m.inGinRummy&&!m.inBlockTower&&!m.inPageOne&&!m.inChess&&!m.inSolitaire&&!m.inForts&&!m.inRuins&&!m.inGolf&&m.place==Place::Ground&&m.travel==Travel::None&&!m.dozing&&GameWindowRect(r);
        if(watch!=m.watchingMahjong)
        {
            m.watchingMahjong=watch;
            m.model.SetAutoGestures(!watch);
            if(watch)
            {
                m.model.EndGestures();
                m.nextWatchGesture=app.clock+5+app.Random01()*6;
                m.watchCheckAt=0;
            }
            else m.nextDecision=std::max(m.nextDecision,app.clock+5+app.Random01()*10);
            Trace(L"%.1f character %zu %s watching mahjong",app.clock,m.slot,watch?L"starts":L"stops");
        }
        if(!watch)return;
        m.nextDecision=std::max(m.nextDecision,app.clock+5);   // no wandering off meanwhile
        if(m.model.CurrentActivity()!=Activity::Idle||m.model.Reacting()||m.model.MotionPlaying())return;
        if(!app.settings.stayPut&&app.clock>=m.watchCheckAt)
        {
            m.watchCheckAt=app.clock+0.5;
            const double half=ModelHalfWidthPixels(m),x=CenterX(m),feet=FeetLine(m),top=feet-ModelHeightPixels(m);
            if(x+half>r.left&&x-half<r.right&&feet>r.top&&top<r.bottom)
            {
                double left,right;
                SurfaceRange(m,left,right);
                const double gap=0.2*half,toLeft=r.left-half-gap,toRight=r.right+half+gap;
                // The nearer side with room for her; with room on neither, the roomier one.
                const bool leftFits=toLeft>=left,rightFits=toRight<=right;
                bool goLeft=x-toLeft<toRight-x;
                if(leftFits!=rightFits)goLeft=leftFits;
                else if(!leftFits)goLeft=toLeft-left>right-toRight;
                // Each watcher before her (in order, so they never trade places) on that side:
                // she stands a little further out, as there is room (they may overlap; no hunting
                // for a free spot).
                int before=0;
                for(const auto& owned:app.mascots)
                {
                    Mascot& o=*owned;
                    if(&o==&m||!o.watchingMahjong||o.slot>m.slot)continue;
                    const Activity oa=o.model.CurrentActivity();
                    const double ox=oa==Activity::Walk||oa==Activity::Run?o.walkTargetX:CenterX(o);
                    if(goLeft?ox<r.left:ox>r.right)++before;
                }
                const double out=before*0.5*half*(goLeft?-1:1);
                const double target=std::clamp((goLeft?std::max(toLeft,left):std::min(toRight,right))+out,left,right);
                Trace(L"%.1f character %zu steps aside from the mahjong window: to %.0f",app.clock,m.slot,target);
                StartWalk(m,target,std::abs(target-x)>ModelHeightPixels(m)?Activity::Run:Activity::Walk);
                return;
            }
        }
        if(app.clock>=m.nextWatchGesture&&!m.model.HeadBusy()&&!InBanter(m))
        {
            static const wchar_t* const gestures[]={L"think",L"nod",L"ponder",L"nod"};
            const size_t pick=std::min<size_t>(3,static_cast<size_t>(app.Random01()*4));
            const bool played=m.model.Emote(gestures[pick]);
            if(played)Trace(L"%.1f character %zu watching: %s",app.clock,m.slot,gestures[pick]);
            m.nextWatchGesture=app.clock+(played?8+app.Random01()*12:2);
        }
    }

    // Standing off the screen (let go past its edge, or her monitor is gone): she comes running
    // back. From far off she is first put just past the edge, out of sight, so the run is short.
    void ReturnOnScreen(Mascot& m,double dt)
    {
        const bool settled=m.place==Place::Ground&&m.travel==Travel::None&&!m.surfaceWindow&&!m.dozing&&
                           m.model.CurrentActivity()==Activity::Idle&&!m.model.Reacting()&&!m.model.MotionPlaying()&&m.model.IdleMotionAtBreak();
        const RECT work=WorkAreaOfWindow(m);
        const double x=CenterX(m);
        const bool off=x<work.left||x>work.right;
        m.offscreenFor=off&&settled?m.offscreenFor+dt:0;
        if(m.offscreenFor<0.5)return;
        m.offscreenFor=0;
        const double half=ModelHalfWidthPixels(m);
        const bool fromLeft=x<work.left;
        const double hidden=fromLeft?work.left-half:work.right+half;
        if(std::abs(x-hidden)>half)MoveWindowTo(m,hidden-m.windowSize.cx*0.5,m.windowY);
        double left,right;
        SurfaceRange(m,left,right);
        const double inside=0.3*ModelHeightPixels(m);
        const double target=fromLeft?std::min(left+inside,right):std::max(right-inside,left);
        Log(L"character %zu was off the screen at x=%.0f: runs back to %.0f",m.slot,x,target);
        Trace(L"%.1f off the screen at x=%.0f: runs back to %.0f",app.clock,x,target);
        StartWalk(m,FreeSpot(m,target,FeetLine(m),left,right),Activity::Run);
    }

    // ---- Active-window mode -------------------------------------------------------------

    // Pick where to go for a window: its top edge, nearest to where the mascot is, or the
    // bottom-right of that screen when standing on the edge would push the head off the top.
    void PlanDestination(Mascot& m,HWND window)
    {
        RECT frame{};
        VisibleFrame(window,frame);
        const RECT work=WorkAreaAt({(frame.left+frame.right)/2,(frame.top+frame.bottom)/2});
        const double half=ModelFrameOf(m).width*0.5*m.pixelsPerUnit;
        if(frame.top-ModelHeightPixels(m)<work.top+8)
        {
            m.destinationWindow=nullptr;
            m.destinationLine=work.bottom;
            m.destinationX=FreeSpot(m,work.right-half-16,work.bottom,work.left+half,work.right-half-16);
            return;
        }
        m.destinationWindow=window;
        m.destinationLine=frame.top;
        const double left=frame.left+half,right=frame.right-half;
        m.destinationX=left<=right?FreeSpot(m,std::clamp(CenterX(m),left,right),frame.top,left,right):(frame.left+frame.right)*0.5;
    }

    void BeginCrouch(Mascot& m)
    {
        const double dx=m.destinationX-CenterX(m);
        m.model.SetActivity(Activity::Jump,std::abs(dx)<20?0:(dx>0?1:-1));
        m.travel=Travel::Crouching;
        m.travelTimer=JumpCrouchSeconds;
    }

    // Sparkles for leaving (spiralling out and up from the body) or arriving (spiralling in
    // to it); ring=true adds a flat ring spreading over the surface at the feet.
    void SpawnSparks(Mascot& m,bool arriving,bool ring=false)
    {
        static constexpr std::array<std::array<float,3>,4> palette{{{0.65f,0.95f,1.0f},{1,1,1},{1,0.75f,0.92f},{1,0.92f,0.55f}}};
        const ModelFrame frame=ModelFrameOf(m);
        const float H=frame.height;
        auto r=[&](float lo,float hi){return lo+(hi-lo)*app.Random01();};
        // Mostly small sparkles, some fine glitter, and a few large glints with long rays.
        const int count=ring?60:170;
        for(int i=0;i<count;++i)
        {
            Spark s;
            s.angle0=r(0,DirectX::XM_2PI);
            s.turn=r(1.0f,2.2f)*DirectX::XM_PI*(arriving?-1.0f:1.0f);
            const float kind=app.Random01();
            s.size=(kind<0.35f?r(0.007f,0.014f):kind<0.9f?r(0.018f,0.04f):r(0.06f,0.09f))*H;
            s.spinRate=r(-6.0f,6.0f);
            s.twinkle=r(0,DirectX::XM_2PI);
            s.twinkleRate=r(14.0f,30.0f);
            s.color=palette[static_cast<size_t>(app.Random01()*palette.size())%palette.size()];
            s.arriving=arriving;
            if(ring)
            {
                s.radius0=r(0.05f,0.15f)*H;s.radius1=r(0.45f,0.7f)*H;
                s.y0=s.y1=r(0.0f,0.04f)*H;
                s.turn*=0.25f;
                s.life=r(0.5f,0.8f);
                s.arriving=false;
            }
            else if(arriving)
            {
                s.radius0=r(0.55f,0.8f)*H;s.radius1=r(0.0f,0.15f)*H;
                s.y1=r(0.05f,0.95f)*frame.top;s.y0=s.y1+r(-0.15f,0.35f)*H;
                s.life=r(0.35f,0.55f);
                s.age=-r(0.0f,0.12f);
            }
            else
            {
                s.radius0=r(0.0f,0.2f)*H;s.radius1=r(0.45f,0.75f)*H;
                s.y0=r(0.05f,0.95f)*frame.top;s.y1=std::min(s.y0+r(0.2f,0.5f)*H,frame.top+0.2f*H);
                s.life=r(0.4f,0.7f);
                s.age=-r(0.0f,0.25f);
            }
            m.sparks.push_back(s);
        }
    }

    void UpdateSparks(Mascot& m,double dt)
    {
        std::vector<MascotRenderer::Particle> particles;
        const ModelFrame frame=ModelFrameOf(m);
        const float cx=frame.cx+m.model.RootOffset();
        for(auto& s:m.sparks)
        {
            s.age+=static_cast<float>(dt);
            s.spin+=s.spinRate*static_cast<float>(dt);
            if(s.age<0||s.age>=s.life)continue;
            const float k=s.age/s.life;
            const float e=s.arriving?k*k*(3-2*k):1-(1-k)*(1-k);
            const float angle=s.angle0+s.turn*e,radius=s.radius0+(s.radius1-s.radius0)*e;
            // Quick fade in, fade out over the last part (arriving sparks brighten as they gather),
            // with a fast shimmer: each spark flares and dims a few times over its life.
            const float shimmer=0.5f+0.5f*std::sin(s.twinkle+s.age*s.twinkleRate);
            const float flare=shimmer*shimmer*shimmer;
            const float alpha=std::min(1.0f,k*8)*(s.arriving?1.0f:std::min(1.0f,(1-k)*2.5f))*(0.35f+0.65f*shimmer);
            const float size=s.size*(s.arriving?1.0f-0.4f*k:1.0f-0.6f*k)*(0.8f+0.5f*flare);
            particles.push_back({{cx+radius*std::cos(angle),s.y0+(s.y1-s.y0)*e,frame.cz+radius*std::sin(angle)},size,
                                 {s.color[0],s.color[1],s.color[2],alpha},s.spin});
        }
        std::erase_if(m.sparks,[](const Spark& s){return s.age>=s.life;});
        m.renderer.SetParticles(particles);
    }

    void BeginWarp(Mascot& m)
    {
        Trace(L"%.1f warp to x=%.0f line=%.0f window=%p",app.clock,m.destinationX,m.destinationLine,m.destinationWindow);
        m.place=Place::Warping;
        m.travel=Travel::None;
        m.warp={};
        m.model.SetActivity(Activity::Idle);
        SpawnSparks(m,false);
        // Hair and skirt ease back while the body spins away, and simulate afresh on arrival.
        m.model.ResetPhysics();
    }

    void Land(Mascot& m,HWND window,double impactPixelsPerSecond);

    // Spin up and shrink away, move the window, then grow and spin down at the destination.
    void UpdateWarp(Mascot& m,double dt)
    {
        auto& w=m.warp;
        w.time+=dt;
        if(!w.arrived&&w.time>=WarpOutSeconds)
        {
            w.arrived=true;
            m.sparks.clear();
            m.surfaceWindow=m.destinationWindow;
            if(m.surfaceWindow)VisibleFrame(m.surfaceWindow,m.surfaceRect);
            MoveWindowTo(m,m.destinationX-m.windowSize.cx*0.5,WindowYForLine(m,m.destinationLine));
            SpawnSparks(m,true);
        }
        // Spin about the vertical axis through the middle of the body.
        const ModelFrame frame=ModelFrameOf(m);
        float scale,angle;
        if(!w.arrived)
        {
            const float k=static_cast<float>(w.time/WarpOutSeconds);
            scale=1-k*k*(3-2*k);
            angle=4*DirectX::XM_PI*k*k;
        }
        else
        {
            const float k=std::min(1.0f,static_cast<float>((w.time-WarpOutSeconds)/WarpInSeconds));
            scale=k*k*(3-2*k);
            angle=-4*DirectX::XM_PI*(1-k)*(1-k);
        }
        using namespace DirectX;
        const XMVECTOR pivot=XMVectorSet(frame.cx+m.model.RootOffset(),0.45f*frame.top,frame.cz,0);
        m.renderer.SetModelTransform(XMMatrixTranslationFromVector(XMVectorNegate(pivot))*
                                       XMMatrixScaling(std::max(scale,0.001f),std::max(scale,0.001f),std::max(scale,0.001f))*
                                       XMMatrixRotationY(angle)*XMMatrixTranslationFromVector(pivot));
        if(w.time>=WarpOutSeconds+WarpInSeconds)
        {
            m.renderer.SetModelTransform(XMMatrixIdentity());
            SpawnSparks(m,false,true);
            Land(m,m.destinationWindow,0);
        }
    }

    // Short hops (the target just above or anywhere below, close by) are jumped; walking or
    // running covers the same surface; everything else is a warp.
    void BeginTravel(Mascot& m,HWND window)
    {
        m.servedForeground=window;
        PlanDestination(m,window);
        Trace(L"%.1f travel to %p: x=%.0f line=%.0f window=%p (from x=%.0f line=%.0f)",app.clock,window,
              m.destinationX,m.destinationLine,m.destinationWindow,CenterX(m),SurfaceLine(m));
        m.restPoseAt=-1;
        const bool sameSurface=m.destinationWindow==m.surfaceWindow&&std::abs(m.destinationLine-SurfaceLine(m))<2;
        const double h=ModelHeightPixels(m),dx=m.destinationX-CenterX(m),rise=FeetLine(m)-m.destinationLine;
        if(sameSurface&&std::abs(dx)<2.5*h)
        {
            StartWalk(m,m.destinationX,std::abs(dx)>h?Activity::Run:Activity::Walk);
            m.travel=Travel::None;
            return;
        }
        if(!sameSurface&&std::abs(dx)<0.8*h&&rise<0.6*h)BeginCrouch(m);
        else BeginWarp(m);
    }

    // Ballistic arc from the feet now to the destination: up to an apex above both ends, at real
    // gravity, so the body slows toward the apex and speeds up on the way down.
    void Launch(Mascot& m)
    {
        const double g=FlightGravity*m.pixelsPerUnit,h=ModelHeightPixels(m);
        const double startLine=FeetLine(m),endLine=m.destinationLine,dx=m.destinationX-CenterX(m);
        const double apex=std::min(startLine,endLine)-std::clamp(0.25*h+0.1*std::abs(dx),0.15*h,0.8*h);
        const double up=std::sqrt(2*(startLine-apex)/g),down=std::sqrt(2*(endLine-apex)/g);
        m.jump={CenterX(m),startLine,dx/(up+down),-g*up,up+down,0};
        m.place=Place::Jumping;
        m.travel=Travel::None;
    }

    void Land(Mascot& m,HWND window,double impactPixelsPerSecond)
    {
        Trace(L"%.1f land on %p at x=%.0f",app.clock,window,CenterX(m));
        m.surfaceWindow=window;
        if(window)VisibleFrame(window,m.surfaceRect);
        m.place=Place::Ground;
        m.model.Land(static_cast<float>(impactPixelsPerSecond/m.pixelsPerUnit));
        StopGroundActivity(m);
        if(window)
        {
            // Settle, then sit or hang from the edge (--rest-pose fixes it for checks). Lying down
            // is left out: physics too often tangles hair and skirt on a body turned on its side.
            // The window motions take turns with these (see MascotModel::ChooseRest).
            std::tie(m.restPose,m.restClip)=m.model.ChooseRest(app.Random01());
            if(app.forcedRestPose!=Activity::Idle){m.restPose=app.forcedRestPose;m.restClip=app.forcedRestClip;}
            m.restPoseAt=app.clock+1.2+app.Random01()*1.5;
            m.nextWindowMove=app.clock+20+app.Random01()*40;
        }
    }

    // Screen rectangle around the legs (下半身 to the toes), widened for the skirt and the mesh.
    RECT LegScreenRect(Mascot& m)
    {
        std::array<float,3> lo{},hi{};
        RECT r{};
        if(!m.model.LegBounds(lo,hi))return r;
        const ModelFrame frame=ModelFrameOf(m);
        const POINT a=m.renderer.Project({lo[0],lo[1],frame.cz}),b=m.renderer.Project({hi[0],hi[1],frame.cz});
        const LONG side=static_cast<LONG>(0.07*frame.height*m.pixelsPerUnit),end=static_cast<LONG>(0.03*frame.height*m.pixelsPerUnit);
        r={std::min(a.x,b.x)-side,std::min(a.y,b.y)-end,std::max(a.x,b.x)+side,std::max(a.y,b.y)+end};
        OffsetRect(&r,static_cast<int>(m.windowX),static_cast<int>(m.windowY));
        return r;
    }

    // While resting on a window, step aside when the cursor comes near the legs where they
    // cover the window: a short sidestep, then rest again where it stopped.
    // Parts above its top edge never trigger, so the mascot can still be grabbed or
    // right-clicked there. Hanging is behind the window, so nothing there is in the way.
    void AvoidCursor(Mascot& m,POINT cursor)
    {
        if(app.settings.stayPut||!m.surfaceWindow||m.place!=Place::Ground||m.travel!=Travel::None||app.clock<m.avoidCooldown||MotionBusy(m))return;
        const Activity a=m.model.CurrentActivity();
        if(a==Activity::Walk||a==Activity::Run||a==Activity::Jump||a==Activity::Hang)return;
        RECT legs=LegScreenRect(m),covered{};
        if(!IntersectRect(&covered,&legs,&m.surfaceRect))return;
        InflateRect(&covered,16,16);
        covered.top=std::max(covered.top,m.surfaceRect.top);
        if(!PtInRect(&covered,cursor))return;
        Trace(L"%.1f avoid cursor %ld,%ld (covered %ld,%ld-%ld,%ld)",app.clock,cursor.x,cursor.y,covered.left,covered.top,covered.right,covered.bottom);
        if(a!=Activity::Idle)m.restPose=a;
        double left,right;
        SurfaceRange(m,left,right);
        // A short sidestep away from the cursor (the other way at the end of the window); if
        // the cursor is still in the way after the cooldown, it steps again.
        const int away=cursor.x<CenterX(m)?1:-1;
        const double step=0.3*ModelHeightPixels(m);
        double target=std::clamp(CenterX(m)+away*step,left,right);
        if(std::abs(target-CenterX(m))<15)target=std::clamp(CenterX(m)-away*step,left,right);
        if(std::abs(target-CenterX(m))<15)return;
        StartWalk(m,target,Activity::Walk);
        m.restPoseAt=-2;   // rest again when the walk ends
        m.avoidCooldown=app.clock+1.5;
    }

    // Hanging puts the mascot's window right behind the window it hangs from, so the body is
    // hidden and only the face and hands show over the edge. Leaving the pose restores topmost a moment
    // later, once the body has come up over the edge.
    void UpdateHangOrder(Mascot& m)
    {
        const bool hanging=m.place==Place::Ground&&m.surfaceWindow&&m.model.DrawnBehind();
        if(hanging)m.hangEndedAt=-1;
        else if(m.behindSurface&&m.hangEndedAt<0)m.hangEndedAt=app.clock;
        const bool behind=hanging||(m.behindSurface&&m.surfaceWindow&&m.place==Place::Ground&&app.clock-m.hangEndedAt<0.3);
        if(behind==m.behindSurface)return;
        m.behindSurface=behind;
        if(behind)
        {
            SetWindowPos(m.hwnd,HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
            SetWindowPos(m.hwnd,m.surfaceWindow,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
        }
        else SetWindowPos(m.hwnd,app.settings.topmost?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
        RaiseOverlays();
    }

    void UpdateWindowMode(Mascot& m,double dt)
    {
        if(!app.settings.windowMode)return;
        // Watching mahjong (or its window come to the front): she stays where she watches from.
        if(m.watchingMahjong||GameWindowForeground())return;
        const HWND foreground=GetForegroundWindow();
        if(foreground!=m.foreground)
        {
            m.foreground=foreground;
            m.foregroundSince=app.clock;
            wchar_t title[96]{};
            GetWindowTextW(foreground,title,96);
            Trace(L"%.1f foreground %p '%s' standable=%d place=%d travel=%d",app.clock,foreground,title,
                  IsStandableWindow(foreground,m.hwnd,static_cast<int>(ModelFrameOf(m).width*m.pixelsPerUnit)),
                  static_cast<int>(m.place),static_cast<int>(m.travel));
        }

        if(m.place==Place::Ground)
        {
            // Ride along with the window under the feet; fall when it goes away.
            if(m.surfaceWindow)
            {
                RECT frame{};
                if(!IsStandableWindow(m.surfaceWindow,m.hwnd,0)||!VisibleFrame(m.surfaceWindow,frame))
                {
                    m.surfaceWindow=nullptr;
                    m.place=Place::Falling;
                    m.fallSpeed=0;
                    m.travel=Travel::None;
                    m.model.SetActivity(Activity::Fall);
                    return;
                }
                const LONG dx=frame.left-m.surfaceRect.left;
                m.surfaceRect=frame;
                if(dx)MoveWindowTo(m,m.windowX+dx,m.windowY);
                // Maximized or dragged to the top: the head would leave the screen.
                if(frame.top-ModelHeightPixels(m)<WorkAreaOfWindow(m).top+8&&m.travel==Travel::None&&!MotionBusy(m))
                {
                    if(app.settings.stayPut)
                    {
                        // Going nowhere of her own: she just drops straight down.
                        m.surfaceWindow=nullptr;
                        m.restPoseAt=-1;
                        m.place=Place::Falling;
                        m.fallSpeed=0;
                        m.model.SetActivity(Activity::Fall);
                        return;
                    }
                    BeginTravel(m,m.surfaceWindow);
                    return;
                }
            }

            // Once airborne the destination is fixed until landing.
            if(m.travel==Travel::Crouching&&(m.travelTimer-=dt)<=0){Launch(m);return;}

            // A new foreground window (settled for a moment): go there.
            // (Held back while the opened motion plays; it goes once that has finished.)
            if(!app.settings.stayPut&&m.travel==Travel::None&&!MotionBusy(m)&&app.clock-m.foregroundSince>0.6&&foreground!=m.surfaceWindow&&
               foreground!=m.servedForeground&&IsStandableWindow(foreground,m.hwnd,static_cast<int>(ModelFrameOf(m).width*m.pixelsPerUnit)))
            {
                BeginTravel(m,foreground);
                return;
            }

            // Settled on a window: take (or resume) the resting pose.
            if(m.surfaceWindow&&m.travel==Travel::None&&!MotionBusy(m)&&m.restPoseAt>=0&&app.clock>=m.restPoseAt&&
               m.model.CurrentActivity()==Activity::Idle)
            {
                // Sitting faces one side or the other at random (knees to that side).
                m.model.SetWindowMotion(m.restClip);
                m.model.SetActivity(m.restPose,app.Random01()<0.5f?-1:1);
                m.restPoseAt=-1;
            }
        }
    }

    // Turn the cursor offset from the head on screen into a yaw/pitch for the head to face.
    void UpdateLookTarget(Mascot& m,POINT cursor,const RECT& window,double dt)
    {
        if(cursor.x!=app.lastCursor.x||cursor.y!=app.lastCursor.y){app.cursorIdle=0;app.lastCursor=cursor;}
        else app.cursorIdle+=dt;
        std::array<float,3> head{};
        const Activity a=m.model.CurrentActivity();
        // Talking (waiting for the reply, saying it, or with the input box open), she looks at
        // the viewer, who sits in front of the middle of the screen, instead of the cursor.
        if((m.chat&&m.chat->Busy())||m.speech.Speaking()||m.bubble.Talking()||m.chatInput.IsOpen())
            m.lookAtViewerUntil=app.clock+2.5;
        const bool atViewer=app.clock<m.lookAtViewerUntil;
        Mascot* partner=BanterPartner(m);
        // Another one showing a treasure: standing by, she looks at it on that one's palm.
        Mascot* shower=ShowingTreasure();
        const bool atTreasure=shower&&shower!=&m&&m.place==Place::Ground&&!partner&&!atViewer;
        // Watching the mahjong game: she looks at its table.
        RECT table{};
        const bool atTable=m.watchingMahjong&&!partner&&!atViewer&&!atTreasure&&GameWindowRect(table);
        // The opened motion leads the head itself while it plays, and so does a gesture, except
        // while watching the game: thinking or nodding, she keeps her eyes on the table.
        if((!app.settings.lookAtMouse&&!atViewer&&!partner&&!atTreasure&&!atTable)||m.model.Dozing()||a==Activity::Walk||a==Activity::Fall||m.model.MotionPlaying()||(m.model.HeadBusy()&&!atTable)||!m.model.HeadPosition(head))
        {
            m.model.SetLookTarget(0,0,false);
            return;
        }
        const POINT h=m.renderer.Project(head);
        // Talking with another character: eye to eye. The body is turned toward her (see
        // UpdateFacing), so the head turns only part of the way sideways; up or down, neck and
        // head tilt toward her eyes from one's own, so a taller one looks down at a smaller.
        if(std::array<float,3> mine{},theirs{};partner&&m.model.EyePosition(mine)&&partner->model.EyePosition(theirs))
        {
            const POINT a=m.renderer.Project(mine),b=partner->renderer.Project(theirs);
            const RECT r=FrameRect(*partner);
            const float dx=static_cast<float>(r.left+b.x-(window.left+a.x)),dy=static_cast<float>(r.top+b.y-(window.top+a.y));
            const float pitch=std::clamp(std::atan2(-dy,std::max(std::abs(dx),1.0f)),DirectX::XMConvertToRadians(-30.0f),DirectX::XMConvertToRadians(30.0f));
            m.model.SetLookTarget(DirectX::XMConvertToRadians(dx>0?20.0f:-20.0f),pitch,true);
            return;
        }
        if(std::array<float,3> mine{};atTreasure&&m.model.EyePosition(mine))
        {
            const POINT a=m.renderer.Project(mine);
            const float dx=static_cast<float>(app.showing.at.x-(window.left+a.x)),dy=static_cast<float>(app.showing.at.y-(window.top+a.y));
            const float pitch=std::clamp(std::atan2(-dy,std::max(std::abs(dx),1.0f)),DirectX::XMConvertToRadians(-30.0f),DirectX::XMConvertToRadians(20.0f));
            m.model.SetLookTarget(DirectX::XMConvertToRadians(dx>0?25.0f:-25.0f),pitch,true);
            return;
        }
        if(std::array<float,3> mine{};atTable&&m.model.EyePosition(mine))
        {
            const POINT a=m.renderer.Project(mine);
            const float dx=static_cast<float>((table.left+table.right)/2-(window.left+a.x)),dy=static_cast<float>(table.top+(table.bottom-table.top)*0.55f-(window.top+a.y));
            const float pitch=std::clamp(std::atan2(-dy,std::max(std::abs(dx),1.0f)),DirectX::XMConvertToRadians(-20.0f),DirectX::XMConvertToRadians(25.0f));
            m.model.SetLookTarget(DirectX::XMConvertToRadians(dx>0?20.0f:-20.0f),pitch,true);
            return;
        }
        MONITORINFO monitor{sizeof(monitor)};
        GetMonitorInfoW(MonitorFromWindow(m.hwnd,MONITOR_DEFAULTTONEAREST),&monitor);
        const RECT& screen=monitor.rcMonitor;
        const POINT viewer{(screen.left+screen.right)/2,screen.top+(screen.bottom-screen.top)*2/5};
        const POINT at=atViewer?viewer:cursor;
        const float dx=static_cast<float>(at.x-(window.left+h.x));
        const float dy=static_cast<float>(at.y-(window.top+h.y));
        // Treat the viewer as sitting about one window height away from the screen (the
        // face in front of the screen: about its width away).
        const float distance=static_cast<float>(atViewer?(screen.right-screen.left)*0.8:window.bottom-window.top);
        const float yaw=std::clamp(std::atan2(dx,distance),DirectX::XMConvertToRadians(-40.0f),DirectX::XMConvertToRadians(40.0f));
        const float pitch=std::clamp(std::atan2(-dy,distance),DirectX::XMConvertToRadians(-20.0f),DirectX::XMConvertToRadians(25.0f));
        m.model.SetLookTarget(yaw,pitch,atViewer||app.cursorIdle<LookIdleSeconds);
    }

    // Standing with a partner in a conversation, she turns in place a little toward her (hips,
    // upper body and feet: see MascotModel::SetTurn); otherwise she turns back.
    void UpdateFacing(Mascot& m)
    {
        float target=0;
        if(Mascot* partner=BanterPartner(m);partner&&m.place==Place::Ground)
            target=DirectX::XMConvertToRadians(CenterX(*partner)>CenterX(m)?-25.0f:25.0f);
        // Showing a treasure: turned aside, so the picture on her palm is clear of her. The
        // others standing by turn a little toward it.
        if(app.showing.model==m.modelPath&&app.showing.endAt<0)target=app.showing.turn;
        else if(Mascot* shower=ShowingTreasure();shower&&shower!=&m&&m.place==Place::Ground&&!BanterPartner(m))
            target=DirectX::XMConvertToRadians(app.showing.at.x>CenterX(m)?-25.0f:25.0f);
        // Watching the mahjong game: turned toward its window.
        else if(RECT r{};m.watchingMahjong&&!BanterPartner(m)&&GameWindowRect(r))
            target=DirectX::XMConvertToRadians((r.left+r.right)/2.0>CenterX(m)?-35.0f:35.0f);
        // Visited: turned toward the other character (UpdateVisit).
        if(target==0&&!app.mascots.empty()&&&m==app.mascots.front().get())target=visit.turn;
        m.model.SetTurn(target);
    }

    void SetClickThrough(Mascot& m,bool enabled);

    // A modal dialog stops the frame loop, which keeps click-through up to date. Let clicks
    // through the stages first, or they would block every window under them while it is up.
    void LetClicksThrough()
    {
        for(const auto& m:app.mascots)if(m->hwnd)SetClickThrough(*m,true);
    }

    // Owned by the first character's window (topmost, so the message comes up over it).
    int ShowMessage(const std::wstring& text,UINT type)
    {
        std::wstring line=text;
        std::replace(line.begin(),line.end(),L'\n',L' ');
        Log(L"message: %s",line.c_str());
        LetClicksThrough();
        const HWND owner=!app.mascots.empty()&&app.mascots.front()->hwnd?app.mascots.front()->hwnd:app.hwnd;
        return MessageBoxW(owner,text.c_str(),L"MikuMikuDesktopPerch",type);
    }

    std::wstring OpenFileDialog(HWND owner,const wchar_t* filter,const std::wstring& current)
    {
        LetClicksThrough();
        wchar_t path[MAX_PATH]{};
        std::wstring initialDir;
        if(!current.empty())initialDir=std::filesystem::path(current).parent_path().wstring();
        OPENFILENAMEW ofn{};
        ofn.lStructSize=sizeof(ofn);
        ofn.hwndOwner=owner;
        ofn.lpstrFilter=filter;
        ofn.lpstrFile=path;
        ofn.nMaxFile=MAX_PATH;
        ofn.lpstrInitialDir=initialDir.empty()?nullptr:initialDir.c_str();
        ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
        return GetOpenFileNameW(&ofn)?std::wstring(path):std::wstring();
    }

    // Several files at once (empty when cancelled).
    std::vector<std::wstring> OpenFilesDialog(HWND owner,const wchar_t* filter,const std::wstring& current)
    {
        LetClicksThrough();
        std::vector<wchar_t> buffer(32768,L'\0');
        std::wstring initialDir;
        if(!current.empty())initialDir=std::filesystem::path(current).parent_path().wstring();
        OPENFILENAMEW ofn{};
        ofn.lStructSize=sizeof(ofn);
        ofn.hwndOwner=owner;
        ofn.lpstrFilter=filter;
        ofn.lpstrFile=buffer.data();
        ofn.nMaxFile=static_cast<DWORD>(buffer.size());
        ofn.lpstrInitialDir=initialDir.empty()?nullptr:initialDir.c_str();
        ofn.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_ALLOWMULTISELECT|OFN_EXPLORER;
        if(!GetOpenFileNameW(&ofn))return {};
        // One file: its full path. Several: the folder, then each name, each NUL-terminated.
        std::vector<std::wstring> parts;
        for(const wchar_t* p=buffer.data();*p;p+=std::wcslen(p)+1)parts.emplace_back(p);
        if(parts.size()==1)return parts;
        std::vector<std::wstring> paths;
        for(size_t i=1;i<parts.size();++i)paths.push_back((std::filesystem::path(parts[0])/parts[i]).wstring());
        return paths;
    }

    // Start with Windows: a value under the current user's Run key pointing at this exe.
    constexpr wchar_t RunKey[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    constexpr wchar_t RunValue[]=L"MikuMikuDesktopPerch";

    std::wstring StartupCommand()
    {
        wchar_t exe[MAX_PATH]{};
        GetModuleFileNameW(nullptr,exe,MAX_PATH);
        return L"\""+std::wstring(exe)+L"\"";
    }

    // Registered for this exe (an entry left by a copy elsewhere does not count).
    bool StartupRegistered()
    {
        wchar_t value[MAX_PATH+8]{};
        DWORD size=sizeof(value);
        if(RegGetValueW(HKEY_CURRENT_USER,RunKey,RunValue,RRF_RT_REG_SZ,nullptr,value,&size)!=ERROR_SUCCESS)return false;
        return _wcsicmp(value,StartupCommand().c_str())==0;
    }

    bool SetStartup(bool enabled)
    {
        if(!enabled)
        {
            const LSTATUS status=RegDeleteKeyValueW(HKEY_CURRENT_USER,RunKey,RunValue);
            return status==ERROR_SUCCESS||status==ERROR_FILE_NOT_FOUND;
        }
        const std::wstring command=StartupCommand();
        return RegSetKeyValueW(HKEY_CURRENT_USER,RunKey,RunValue,REG_SZ,command.c_str(),
                               static_cast<DWORD>((command.size()+1)*sizeof(wchar_t)))==ERROR_SUCCESS;
    }

    // Only X is remembered: the mascot always starts on the ground.
    void SaveWindowPosition(Mascot& m)
    {
        if(m.hwnd)Own(m).x=static_cast<int>(m.windowX);
        app.settings.Save(app.settingsPath);
    }

    // Clicking the taskbar raises it above other topmost windows, mascot included. Put the
    // mascot back on top, but never over shell overlays (Start menu, flyouts, notifications),
    // which are topmost windows of their own when they take the foreground.
    // The speech bubbles, the chat inputs and the answer boxes stay over the characters (topmost
    // as well, they are put back on top now and then). Raising a character's window leaves the
    // windows it owns where they were (SWP_NOOWNERZORDER), and its stage covers the work area:
    // without this, her own head would cover her bubble.
    void RaiseOverlays()
    {
        std::vector<HWND> windows;
        for(const auto& m:app.mascots)windows.push_back(m->bubble.Visible()?m->bubble.Handle():nullptr);
        for(const auto& m:app.mascots)windows.push_back(m->chatInput.Handle());
        windows.push_back(app.updateChoice.Handle());
        windows.push_back(app.alarmChoice.Handle());
        for(HWND window:windows)
            if(window)SetWindowPos(window,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    }

    bool IsMascotWindow(HWND window)
    {
        return std::any_of(app.mascots.begin(),app.mascots.end(),[&](const auto& m){return m->hwnd==window;});
    }

    void ReassertTopmost()
    {
        if(!app.settings.topmost||app.paused)return;
        if(HWND foreground=GetForegroundWindow();foreground&&!IsMascotWindow(foreground))
        {
            wchar_t name[64]{};
            GetClassNameW(foreground,name,static_cast<int>(std::size(name)));
            const bool taskbar=wcscmp(name,L"Shell_TrayWnd")==0||wcscmp(name,L"Shell_SecondaryTrayWnd")==0;
            const bool overlay=(GetWindowLongPtrW(foreground,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0;
            if(overlay&&!taskbar)return;
        }
        for(const auto& m:app.mascots)
            if(m->hwnd&&!m->behindSurface)
                SetWindowPos(m->hwnd,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
        visit.shown.KeepOnTop();
        RaiseOverlays();
    }

    void CALLBACK OnForegroundChanged(HWINEVENTHOOK,DWORD,HWND,LONG,LONG,DWORD,DWORD)
    {
        ReassertTopmost();
    }

    void SetClickThrough(Mascot& m,bool enabled)
    {
        if(enabled==m.clickThrough)return;
        m.clickThrough=enabled;
        auto style=GetWindowLongPtrW(m.hwnd,GWL_EXSTYLE);
        style=enabled?(style|WS_EX_TRANSPARENT):(style&~static_cast<LONG_PTR>(WS_EX_TRANSPARENT));
        SetWindowLongPtrW(m.hwnd,GWL_EXSTYLE,style);
    }

    // From the tray icon (it stands for the first character), what is about one character is
    // about that one, except the reset, which is for all of them.
    void ShowMenu(Mascot& m,POINT screen,bool tray=false)
    {
        // Things used often stay here; switches and display options are in the settings window.
        HMENU menu=CreatePopupMenu();
        AppendMenuW(menu,MF_STRING,IdTalk,T(L"話しかける...",L"Talk..."));
        HMENU timers=CreatePopupMenu();
        for(const int minutes:{3,5,10,15,25,30,60})
            AppendMenuW(timers,MF_STRING,IdTimerMinutes+minutes,Fmt(T(L"{0}分",L"{0} minutes"),{std::to_wstring(minutes)}).c_str());
        AppendMenuW(timers,MF_SEPARATOR,0,nullptr);
        const bool timing=std::any_of(app.planner.Alarms().begin(),app.planner.Alarms().end(),[](const Alarm& a){return a.timerSeconds>0;});
        AppendMenuW(timers,MF_STRING|(timing?0:MF_GRAYED),IdCancelTimers,T(L"タイマーを止める",L"Stop timers"));
        AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(timers),T(L"タイマー",L"Timer"));
        AppendMenuW(menu,MF_STRING|(app.focus.on?MF_CHECKED:0),IdFocus,
                    Fmt(T(L"集中モード（作業{0}分・休憩{1}分）",L"Focus mode ({0} min work, {1} min break)"),
                        {std::to_wstring(app.settings.focusMinutes),std::to_wstring(app.settings.focusBreakMinutes)}).c_str());
        AppendMenuW(menu,MF_STRING,IdPlanner,T(L"予定とやること...",L"Reminders and to-dos..."));
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        // A character's window goes away when its model changes or it is taken off, and the
        // settings window belongs to one: not while that is open.
        const UINT settingsOpen=SettingsWindowHandle()?MF_GRAYED:0;
        AppendMenuW(menu,MF_STRING|settingsOpen,IdOpenModel,T(L"モデルを開く...",L"Open model..."));
        AppendMenuW(menu,MF_STRING|(app.mascots.size()>=Settings::MaxCharacters?MF_GRAYED:0),IdAddCharacter,
                    Fmt(T(L"キャラクターを追加...（{0}/{1}）",L"Add character... ({0}/{1})"),{std::to_wstring(app.mascots.size()),std::to_wstring(Settings::MaxCharacters)}).c_str());
        AppendMenuW(menu,MF_STRING|(app.mascots.size()<=1?MF_GRAYED:settingsOpen),IdRemoveCharacter,
                    Fmt(T(L"「{0}」を外す",L"Take {0} off"),{m.character.name}).c_str());
        HMENU motions=CreatePopupMenu();
        AppendMenuW(motions,MF_STRING,IdOpenMotion,T(L"モーションを開く...",L"Open motion..."));
        AppendMenuW(motions,MF_STRING|(Own(m).motionPath.empty()?MF_GRAYED:0),IdCloseMotion,T(L"モーションを閉じる",L"Close motion"));
        AppendMenuW(motions,MF_SEPARATOR,0,nullptr);
        const size_t idleCount=Own(m).idleMotionPaths.size();
        AppendMenuW(motions,MF_STRING,IdOpenIdleMotion,T(L"待機モーションを開く...（複数選択可）",L"Open idle motions... (one or more)"));
        AppendMenuW(motions,MF_STRING|(idleCount==0?MF_GRAYED:0),IdAddIdleMotion,T(L"待機モーションを追加...",L"Add idle motions..."));
        AppendMenuW(motions,MF_STRING|(idleCount==0?MF_GRAYED:0),IdCloseIdleMotion,
                    idleCount>1?Fmt(T(L"待機モーションを閉じる（{0}件）",L"Close idle motions ({0})"),{std::to_wstring(idleCount)}).c_str():T(L"待機モーションを閉じる",L"Close idle motion"));
        AppendMenuW(motions,MF_SEPARATOR,0,nullptr);
        const size_t clickCount=Own(m).clickMotionPaths.size();
        AppendMenuW(motions,MF_STRING,IdOpenClickMotion,T(L"クリック時のモーションを開く...（複数選択可）",L"Open click motions... (one or more)"));
        AppendMenuW(motions,MF_STRING|(clickCount==0?MF_GRAYED:0),IdCloseClickMotion,
                    clickCount>1?Fmt(T(L"クリック時のモーションを閉じる（{0}件）",L"Close click motions ({0})"),{std::to_wstring(clickCount)}).c_str():T(L"クリック時のモーションを閉じる",L"Close click motion"));
        AppendMenuW(motions,MF_SEPARATOR,0,nullptr);
        const size_t windowCount=Own(m).windowMotionPaths.size();
        AppendMenuW(motions,MF_STRING,IdOpenWindowMotion,T(L"ウィンドウの上のモーションを開く...（複数選択可）",L"Open window motions... (one or more)"));
        AppendMenuW(motions,MF_STRING|(windowCount==0?MF_GRAYED:0),IdAddWindowMotion,T(L"ウィンドウの上のモーションを追加...",L"Add window motions..."));
        AppendMenuW(motions,MF_STRING|(windowCount==0?MF_GRAYED:0),IdCloseWindowMotion,
                    windowCount>1?Fmt(T(L"ウィンドウの上のモーションを閉じる（{0}件）",L"Close window motions ({0})"),{std::to_wstring(windowCount)}).c_str():T(L"ウィンドウの上のモーションを閉じる",L"Close window motion"));
        AppendMenuW(motions,MF_SEPARATOR,0,nullptr);
        AppendMenuW(motions,MF_STRING|(Own(m).walkMotionPath.empty()?0:MF_CHECKED),IdOpenWalkMotion,T(L"歩くモーションを開く...",L"Open walk motion..."));
        AppendMenuW(motions,MF_STRING|(Own(m).runMotionPath.empty()?0:MF_CHECKED),IdOpenRunMotion,T(L"走るモーションを開く...",L"Open run motion..."));
        AppendMenuW(motions,MF_STRING|(Own(m).walkMotionPath.empty()&&Own(m).runMotionPath.empty()?MF_GRAYED:0),IdCloseGaitMotion,
                    T(L"歩く・走るモーションを閉じる",L"Close walk and run motions"));
        AppendMenuW(motions,MF_SEPARATOR,0,nullptr);
        AppendMenuW(motions,MF_STRING|(Own(m).faceMotionPath.empty()?0:MF_CHECKED),IdOpenFaceMotion,T(L"いつもの表情を開く...",L"Open usual face..."));
        AppendMenuW(motions,MF_STRING|(Own(m).faceMotionPath.empty()?MF_GRAYED:0),IdCloseFaceMotion,T(L"いつもの表情を閉じる",L"Close usual face"));
        AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(motions),T(L"モーション",L"Motion"));
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        const bool grounded=m.place==Place::Ground;
        AppendMenuW(menu,MF_STRING|(app.settings.windowMode?MF_CHECKED:0),IdWindowMode,T(L"アクティブウィンドウに乗る",L"Ride on the active window"));
        AppendMenuW(menu,MF_STRING|(app.settings.stayPut?MF_CHECKED:0),IdStayPut,T(L"移動しない（つまんで動かす）",L"Stay put (move by dragging)"));
        AppendMenuW(menu,MF_STRING|(grounded?0:MF_GRAYED),IdWalkLeft,T(L"左へ歩く",L"Walk left"));
        AppendMenuW(menu,MF_STRING|(grounded?0:MF_GRAYED),IdWalkRight,T(L"右へ歩く",L"Walk right"));
        if(tray&&app.mascots.size()>1)
            AppendMenuW(menu,MF_STRING,IdResetPoseAll,T(L"全員のポーズと物理をリセット",L"Reset everyone's pose and physics"));
        else
            AppendMenuW(menu,MF_STRING,IdResetPose,T(L"ポーズと物理をリセット",L"Reset pose and physics"));
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        // Visiting (Visit in the ini, the settings' check; --visit shows it whatever that says).
        if(visit.menu||app.settings.visit)
        {
            HMENU visiting=CreatePopupMenu();
            const Visit::Status status=visit.link?visit.link->State():Visit::Status::Off;
            if(status==Visit::Status::Off||status==Visit::Status::Closed)
            {
                AppendMenuW(visiting,MF_STRING,IdVisitListen,Fmt(T(L"来てもらう（ポート {0} で待つ）",L"Have someone over (wait on port {0})"),{std::to_wstring(Visit::Link::DefaultPort)}).c_str());
                AppendMenuW(visiting,MF_STRING|(visit.finding?MF_GRAYED:0),IdVisitJoin,
                            visit.finding?T(L"家の中を探しています...",L"Looking around the home..."):T(L"遊びに行く（家の中から選ぶ）...",L"Go visiting (choose in the home)..."));
            }
            else
            {
                const std::wstring peer=visit.link->PeerName();
                const std::wstring state=status==Visit::Status::Listening?Fmt(T(L"待っています（{0}）",L"Waiting ({0})"),{visit.link->Where()}):
                                         status==Visit::Status::Connecting?Fmt(T(L"つないでいます（{0}）",L"Connecting ({0})"),{visit.link->Where()}):
                                         Fmt(T(L"{0} と一緒",L"With {0}"),{peer.empty()?visit.link->Where():peer});
                AppendMenuW(visiting,MF_STRING|MF_GRAYED,0,state.c_str());
                const UINT talking=status==Visit::Status::Connected?0:MF_GRAYED;
                AppendMenuW(visiting,MF_STRING|talking,IdTalk,T(L"話す...",L"Say..."));
                AppendMenuW(visiting,MF_SEPARATOR,0,nullptr);
                AppendMenuW(visiting,MF_STRING|talking,IdVisitWave,T(L"手を振る",L"Wave"));
                AppendMenuW(visiting,MF_STRING|talking,IdVisitNod,T(L"うなずく",L"Nod"));
                AppendMenuW(visiting,MF_STRING|talking,IdVisitClap,T(L"拍手",L"Clap"));
                AppendMenuW(visiting,MF_STRING|talking,IdVisitPeace,T(L"ピース",L"Peace"));
                AppendMenuW(visiting,MF_STRING|talking,IdVisitSurprised,T(L"驚く",L"Surprised"));
                AppendMenuW(visiting,MF_STRING|talking,IdVisitThumbsUp,T(L"いいね",L"Thumbs up"));
                AppendMenuW(visiting,MF_SEPARATOR,0,nullptr);
                if(visit.invited)
                    AppendMenuW(visiting,MF_STRING|MF_GRAYED,IdVisitOthello,Fmt(T(L"{0}に誘っています…",L"Invited to {0}..."),{GameTitle(visit.game)}).c_str());
                else
                {
                    HMENU games=CreatePopupMenu();
                    const UINT busy=talking||visit.gameOpen||GameBusy()?MF_GRAYED:0;
                    const std::pair<UINT,std::uint8_t> offered[]={{IdVisitOthello,GameOthello},{IdVisitGomoku,GameGomoku},{IdVisitShogi,GameShogi},{IdVisitChess,GameChess}};
                    for(const auto& [id,game]:offered)AppendMenuW(games,MF_STRING|busy,id,GameTitle(game).c_str());
                    AppendMenuW(games,MF_SEPARATOR,0,nullptr);
                    for(size_t i=0;i<std::size(VisitCardGames);++i)AppendMenuW(games,MF_STRING|busy,IdVisitCards+static_cast<UINT>(i),GameTitle(VisitCardGames[i]).c_str());
                    AppendMenuW(visiting,MF_POPUP|busy,reinterpret_cast<UINT_PTR>(games),T(L"ゲームに誘う",L"Invite to a game"));
                }
                AppendMenuW(visiting,MF_SEPARATOR,0,nullptr);
                AppendMenuW(visiting,MF_STRING,IdVisitLeave,status==Visit::Status::Connected?T(L"お開きにする",L"Say goodbye"):T(L"やめる",L"Stop"));
            }
            AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(visiting),T(L"訪問",L"Visiting"));
            AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        }
        // The games, under one submenu.
        {
            HMENU games=CreatePopupMenu();
            AppendMenuW(games,MF_STRING,IdDungeon,T(L"ダンジョンへ行く",L"Go to the dungeon"));
            AppendMenuW(games,MF_STRING,IdMahjong,T(L"麻雀を打つ",L"Play mahjong"));
            AppendMenuW(games,MF_STRING,IdHanafuda,T(L"花札をする（こいこい）",L"Play hanafuda (koi-koi)"));
            AppendMenuW(games,MF_STRING,IdOthello,T(L"リバーシをする",L"Play Reversi"));
            AppendMenuW(games,MF_STRING,IdGomoku,T(L"五目並べをする",L"Play gomoku"));
            AppendMenuW(games,MF_STRING,IdSolitaire,T(L"麻雀ソリティアをする",L"Play mahjong solitaire"));
            AppendMenuW(games,MF_STRING,IdShogi,T(L"将棋を指す",L"Play shogi"));
            AppendMenuW(games,MF_STRING,IdChess,T(L"チェスをする",L"Play chess"));
            AppendMenuW(games,MF_STRING,IdHexWar,T(L"ヘックス戦線をする",L"Play Hex Front"));
            AppendMenuW(games,MF_STRING,IdBlackjack,T(L"ブラックジャックをする",L"Play blackjack"));
            AppendMenuW(games,MF_STRING,IdOldMaid,T(L"ババ抜きをする",L"Play Old Maid"));
            AppendMenuW(games,MF_STRING,IdPoker,T(L"ポーカーをする",L"Play poker"));
            AppendMenuW(games,MF_STRING,IdGinRummy,T(L"ジンラミーをする",L"Play gin rummy"));
            AppendMenuW(games,MF_STRING,IdPageOne,T(L"ページワンをする",L"Play Page One"));
            AppendMenuW(games,MF_STRING,IdBlockTower,T(L"ブロックタワーをする",L"Play the block tower"));
            AppendMenuW(games,MF_STRING,IdForts,T(L"三つの砦をする",L"Play Three Forts"));
            AppendMenuW(games,MF_STRING,IdAirHockey,T(L"ホバーホッケーをする",L"Play hover hockey"));
            AppendMenuW(games,MF_STRING,IdTableTennis,T(L"卓球をする",L"Play table tennis"));
            AppendMenuW(games,MF_STRING,IdBowling,T(L"ボウリングをする",L"Go bowling"));
            {
                // Golf: how long a round.
                HMENU golf=CreatePopupMenu();
                AppendMenuW(golf,MF_STRING,IdGolf3,T(L"3ホール",L"3 holes"));
                AppendMenuW(golf,MF_STRING,IdGolf3Random,T(L"3ホール（ランダム）",L"3 holes (random)"));
                AppendMenuW(golf,MF_STRING,IdGolf6,T(L"6ホール",L"6 holes"));
                AppendMenuW(golf,MF_STRING,IdGolf,T(L"9ホール",L"9 holes"));
                AppendMenuW(games,MF_POPUP,reinterpret_cast<UINT_PTR>(golf),T(L"ゴルフをする",L"Play golf"));
            }
            AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(games),T(L"ミニゲーム",L"Mini games"));
        }
        // The ruins (IdRuins, "遺跡を探検する") are left out of the menu while they are on hold
        // (docs/Ruins.md); --snapshot with --ruins still opens them.
        // The treasures she brought home from it, each to look at on her palm.
        {
            HMENU treasures=CreatePopupMenu();
            const auto owned=TreasuresOf(m.modelPath);
            for(const auto& t:owned)
            {
                std::wstring label=t.name+L"　"+(t.found.date.empty()?std::wstring(T(L"（日付不明）",L"(date unknown)")):DateText(t.found.date));
                if(t.found.count>1)label+=Fmt(T(L"　×{0}",L"  x{0}"),{std::to_wstring(t.found.count)});
                AppendMenuW(treasures,MF_STRING|(grounded&&!m.inDungeon&&!m.inMahjong&&!m.inAirHockey&&!m.inTableTennis&&!m.inBowling&&!m.inHanafuda&&!m.inOthello&&!m.inGomoku&&!m.inShogi&&!m.inHexWar&&!m.inBlackjack&&!m.inOldMaid&&!m.inPoker&&!m.inGinRummy&&!m.inBlockTower&&!m.inPageOne&&!m.inChess&&!m.inSolitaire&&!m.inForts&&!m.inRuins&&!m.inGolf?0:MF_GRAYED),IdTreasure+static_cast<UINT>(t.index),label.c_str());
            }
            if(owned.empty())AppendMenuW(treasures,MF_STRING|MF_GRAYED,0,T(L"（まだありません。ダンジョンの宝物庫やボスから持ち帰れます）",L"(None yet: bring some home from the dungeon's vaults and bosses)"));
            AppendMenuW(menu,MF_POPUP,reinterpret_cast<UINT_PTR>(treasures),T(L"お宝を眺める",L"Look at a treasure"));
        }
        AppendMenuW(menu,MF_STRING,IdAlbumShot,T(L"この瞬間を撮る",L"Take a picture"));
        AppendMenuW(menu,MF_STRING,IdOpenAlbum,T(L"アルバムを開く",L"Open album"));
        AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
        AppendMenuW(menu,MF_STRING,IdSettings,T(L"設定...",L"Settings..."));
        AppendMenuW(menu,MF_STRING,IdExit,T(L"終了",L"Exit"));
        // The menu needs its owner in the foreground, which also raises it: while hanging, put
        // the mascot straight back behind the window it hangs from (before and after the menu).
        auto keepBehind=[&m]{
            if(m.behindSurface&&m.surfaceWindow)
                SetWindowPos(m.hwnd,m.surfaceWindow,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
        };
        SetForegroundWindow(m.hwnd);
        keepBehind();
        TrackPopupMenu(menu,TPM_RIGHTBUTTON,screen.x,screen.y,0,m.hwnd,nullptr);
        PostMessageW(m.hwnd,WM_NULL,0,0);
        keepBehind();
        DestroyMenu(menu);
    }

    void SetWindowMode(bool enabled)
    {
        app.settings.windowMode=enabled;
        for(const auto& owned:app.mascots)
        {
            Mascot& m=*owned;
            m.servedForeground=nullptr;
            m.foregroundSince=app.clock;
            if(!enabled&&m.surfaceWindow&&m.place==Place::Ground)
            {
                // Leaving the mode while on a window: drop down to the ground line.
                m.surfaceWindow=nullptr;
                m.travel=Travel::None;
                m.restPoseAt=-1;
                m.place=Place::Falling;
                m.fallSpeed=0;
                m.model.SetActivity(Activity::Fall);
            }
        }
    }

    // Staying put, she goes nowhere of her own; turned on, one on her way stops where she is.
    void SetStayPut(bool enabled)
    {
        app.settings.stayPut=enabled;
        if(!enabled)return;
        for(const auto& owned:app.mascots)
        {
            Mascot& m=*owned;
            const Activity a=m.model.CurrentActivity();
            if(m.place!=Place::Ground||m.travel!=Travel::None||(a!=Activity::Walk&&a!=Activity::Run))continue;
            m.windowMoving=false;
            if(m.surfaceWindow)m.restPoseAt=-2;   // rest again right there
            StopGroundActivity(m);
        }
    }

    // Starts, moves or stops the HTTP API as the settings say. Returns why it could not start
    // (empty when it runs, or is off).
    std::wstring ApplyApi()
    {
        if(!app.settings.api||app.diagnostic){app.api.reset();return {};}
        if(app.api&&app.api->Running()&&app.api->Port()==app.settings.apiPort)return {};
        if(!app.api)app.api=std::make_unique<ApiServer>(app.hwnd);
        const std::wstring error=app.api->Start(app.settings.apiPort);
        if(!error.empty()){Log(L"API: %s",error.c_str());app.api.reset();}
        return error;
    }

    // Diagnostics: --bubble-font <name> and --bubble-size <percent> in place of the settings'.
    std::wstring bubbleFontArg;
    bool bubbleFontGiven=false;
    int bubbleSizeArg=0;

    // The bubbles' font and size, for every bubble from now on.
    void ApplyBubbleText(const Settings& s)
    {
        SetBubbleText(bubbleFontGiven?bubbleFontArg:s.bubbleFont,bubbleSizeArg>0?bubbleSizeArg:s.bubbleTextSize);
    }

    // OK in the settings window: switches and display options take effect at once (for every
    // character; the size, the voice and the persona for the one the window was opened for);
    // the detailed ones (frame rate, antialiasing, textures, physics rate, toon folder) are read
    // at start-up, so offer a restart for them.
    void ApplySettings(Mascot& m,const SettingsChoice& choice)
    {
        const Settings& s=choice.settings;
        Settings& current=app.settings;
        if(s.windowMode!=current.windowMode)SetWindowMode(s.windowMode);
        if(s.stayPut!=current.stayPut)SetStayPut(s.stayPut);
        if(s.autoBehavior!=current.autoBehavior)
        {
            current.autoBehavior=s.autoBehavior;
            for(const auto& other:app.mascots)other->nextDecision=app.clock+5+app.Random01()*5;
        }
        current.physics=s.physics;
        current.physicsFilter=s.physicsFilter;
        current.blink=s.blink;
        current.breath=s.breath;
        current.lookAtMouse=s.lookAtMouse;
        current.noDoze=s.noDoze;
        current.stayInFullScreen=s.stayInFullScreen;
        // Turned off: a visit going on (or the wait) ends with it.
        if(!s.visit&&!visit.menu&&visit.link)EndVisit();
        current.visit=s.visit;
        current.selfShadow=s.selfShadow;
        current.lightAzimuth=s.lightAzimuth;
        current.lightElevation=s.lightElevation;
        const bool topmostChanged=s.topmost!=current.topmost;
        current.topmost=s.topmost;
        current.edgeScale=s.edgeScale;
        current.bubbleFont=s.bubbleFont;
        current.bubbleTextSize=s.bubbleTextSize;
        ApplyBubbleText(current);
        current.chatEndpoint=s.chatEndpoint;
        const bool chatModelChanged=s.chatModel!=current.chatModel;
        current.chatModel=s.chatModel;
        current.chatMemory=s.chatMemory;
        current.bond=s.bond;
        current.userName=s.userName;
        current.chatInitiative=s.chatInitiative;
        // A shorter interval takes effect now, not after the old wait.
        if(s.chatterMinutes!=current.chatterMinutes)
        {
            current.chatterMinutes=s.chatterMinutes;
            app.nextChatterAt=std::min(app.nextChatterAt,app.clock+Interval(s.chatterMinutes));
        }
        if(s.banterMinutes!=current.banterMinutes)
        {
            current.banterMinutes=s.banterMinutes;
            if(s.banterMinutes>0)app.nextBanterAt=std::min(app.nextBanterAt,app.clock+BanterInterval());
        }
        if(s.updateCheck&&!current.updateCheck)app.nextUpdateCheck=app.clock+5;
        current.updateCheck=s.updateCheck;
        // The gesture choice: the shared one, and this character's own (taken up below).
        current.disabledGestures=s.disabledGestures;
        Own(m).ownGestures=choice.mascot.ownGestures;
        Own(m).disabledGestures=choice.mascot.disabledGestures;
        current.morningSummary=s.morningSummary;
        current.shutterSound=s.shutterSound;
        current.dungeonLight=s.dungeonLight;   // from the next time the dungeon opens
        if(s.albumFolder!=current.albumFolder)MoveAlbum(current,s.albumFolder);
        if(s.albumHotkey!=current.albumHotkey)
        {
            current.albumHotkey=s.albumHotkey;
            if(!RegisterAlbumHotkey())
                ShowMessage(T(L"この瞬間を撮るキーは、ほかのアプリが使っているため登録できませんでした。設定の「秘書」で別のキーを選んでください。",
                              L"The key to take a picture is used by another program, so it could not be set. Choose another key under Assistant in the settings."),MB_ICONWARNING);
        }
        current.restMinutes=s.restMinutes;
        // Focus mode's lengths take effect from its next turn.
        current.focusMinutes=s.focusMinutes;
        current.focusBreakMinutes=s.focusBreakMinutes;
        current.calendarLeadMinutes=s.calendarLeadMinutes;
        if(s.calendarAddress!=current.calendarAddress)
        {
            if(const std::wstring problem=s.calendarAddress.empty()?std::wstring():CheckCalendarAddress(s.calendarAddress);!problem.empty())
                ShowMessage(problem,MB_ICONWARNING);   // the old address stays
            else
            {
                current.calendarAddress=s.calendarAddress;
                app.events.clear();
                if(!current.calendarAddress.empty())
                {
                    if(!app.calendar)app.calendar=std::make_unique<CalendarFeed>(app.hwnd);
                    app.calendar->Fetch(current.calendarAddress,true);
                    app.nextCalendarFetch=app.clock+30*60;
                }
            }
        }
        current.voiceDirect=s.voiceDirect;
        current.voiceEndpoint=s.voiceEndpoint;
        current.voiceStyleStrength=s.voiceStyleStrength;
        current.voiceFolder=s.voiceFolder;
        const bool voiceChanged=s.voice!=current.voice;
        current.voice=s.voice;
        for(const auto& owned:app.mascots)
        {
            Mascot& each=*owned;
            if(s.physics!=each.model.PhysicsEnabled())each.model.SetPhysics(s.physics);
            ApplyProceduralSettings(each);
            if(topmostChanged&&!each.behindSurface)
                SetWindowPos(each.hwnd,current.topmost?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
            if(chatModelChanged)each.conversation.clear();
            if(voiceChanged)ApplyVoiceSettings(each);
            if(!current.chatMemory)each.unmemorized.clear();
        }
        Own(m).voiceSpeaker=choice.mascot.voiceSpeaker;
        Own(m).voiceName=choice.mascot.voiceName;
        Own(m).irodoriVoice=choice.mascot.irodoriVoice;
        Own(m).irodoriCaption=choice.mascot.irodoriCaption;
        if(choice.character.name!=m.character.name||choice.character.persona!=m.character.persona)
        {
            // A new character starts a new conversation.
            m.character=choice.character;
            m.conversation.clear();
            if(!m.character.Save(Own(m).modelPath))ShowMessage(T(L"人物設定を保存できませんでした。",L"Could not save the persona."),MB_ICONERROR);
        }
        if(s.language!=current.language)
        {
            // Everything follows at once; a persona left as the default becomes the new
            // language's default (and the conversation starts again in that language).
            const std::wstring oldDefault=CharacterProfile::DefaultPersona();
            current.language=s.language;
            SetLanguage(current.language);
            for(const auto& owned:app.mascots)
                if(owned->character.persona==oldDefault)
                {
                    owned->character.persona=CharacterProfile::DefaultPersona();
                    owned->conversation.clear();
                }
        }
        if(s.api!=current.api||s.apiPort!=current.apiPort)
        {
            current.api=s.api;
            current.apiPort=s.apiPort;
            if(const std::wstring error=ApplyApi();!error.empty())ShowMessage(error,MB_ICONERROR);
        }
        if(choice.startWithWindows!=StartupRegistered()&&!SetStartup(choice.startWithWindows))
            ShowMessage(T(L"スタートアップの設定を変更できませんでした。",L"Could not change starting with Windows."),MB_ICONERROR);
        const bool restart=s.fps!=current.fps||s.motionBlur!=current.motionBlur||s.msaa!=current.msaa||s.maxTextureSize!=current.maxTextureSize||
                           s.physicsFps!=current.physicsFps||s.physicsIterations!=current.physicsIterations||s.toonDir!=current.toonDir||s.gpu!=current.gpu;
        current.fps=s.fps;
        current.motionBlur=s.motionBlur;
        current.msaa=s.msaa;
        current.maxTextureSize=s.maxTextureSize;
        current.physicsFps=s.physicsFps;
        current.physicsIterations=s.physicsIterations;
        current.toonDir=s.toonDir;
        current.gpu=s.gpu;
        if(s.scale!=current.scale)ApplyScale(s.scale);
        current.Save(app.settingsPath);
        if(restart&&ShowMessage(T(L"詳細の設定は、再起動すると反映されます。\n今すぐ再起動しますか？",L"The advanced settings take effect after a restart.\nRestart now?"),MB_ICONQUESTION|MB_YESNO)==IDYES)
        {
            app.restart=true;
            DestroyWindow(app.hwnd);
        }
    }

    // The reply without what reasoning models think aloud (<think>...</think>), holding back a
    // tail that may be the start of such a tag.
    std::wstring CleanReply(const std::wstring& raw)
    {
        std::wstring out;
        size_t at=0;
        for(;;)
        {
            const size_t open=raw.find(L"<think>",at);
            if(open==std::wstring::npos){out+=raw.substr(at);break;}
            out+=raw.substr(at,open-at);
            const size_t close=raw.find(L"</think>",open);
            if(close==std::wstring::npos)return out;   // still thinking
            at=close+8;
        }
        for(size_t keep=std::min<size_t>(out.size(),7);keep>0;--keep)
            if(std::wstring_view(L"<think>").substr(0,keep)==std::wstring_view(out).substr(out.size()-keep)){out.resize(out.size()-keep);break;}
        // The feeling tag ([笑顔] and the like, in any of the brackets models use) is for the
        // face, not the bubble. One not closed yet waits.
        {
            std::wstring kept;
            for(size_t i=0;i<out.size();++i)
            {
                const wchar_t c=out[i];
                const wchar_t closing=c==L'['?L']':c==L'［'?L'］':c==L'【'?L'】':0;
                if(closing)
                {
                    const size_t end=out.find(closing,i+1);
                    if(end!=std::wstring::npos&&end-i<=11){i=end;continue;}
                    if(end==std::wstring::npos&&out.size()-i<=11)break;
                }
                kept+=c;
            }
            out=kept;
            const size_t start=out.find_first_not_of(L" 　\t\r\n");
            out.erase(0,start==std::wstring::npos?out.size():start);
        }
        // Emoji: the bubble's font cannot draw them (they come out as boxes), and models add
        // them however they are asked not to. Pictographs, dingbats, their variation selectors
        // and joiners go.
        // (♪ and ★ ☆ stay: the Japanese fonts have them.) A pair split across two pieces waits.
        if(!out.empty()&&IS_HIGH_SURROGATE(out.back()))out.pop_back();
        std::wstring plain;
        for(size_t i=0;i<out.size();++i)
        {
            unsigned code=out[i];
            size_t units=1;
            if(IS_HIGH_SURROGATE(out[i])&&i+1<out.size()&&IS_LOW_SURROGATE(out[i+1]))
            {
                code=0x10000+((code-0xD800)<<10)+(out[i+1]-0xDC00);
                units=2;
            }
            const bool kept=code==0x266A||code==0x266B||code==0x2605||code==0x2606;
            const bool emoji=!kept&&((code>=0x1F000&&code<=0x1FAFF)||(code>=0x2600&&code<=0x27BF)||(code>=0x2B00&&code<=0x2BFF)||
                             code==0xFE0F||code==0x200D||code==0x20E3||(code>=0xE0020&&code<=0xE007F));
            if(!emoji)plain.append(out,i,units);
            i+=units-1;
        }
        return plain;
    }

    // Say something to the mascot: the reply streams into the bubble over her head.
    // The LLM is set up and allowed (tell: say what is missing in the bubble).
    bool ChatReady(Mascot& m,bool tell)
    {
        if(app.settings.chatModel.empty())
        {
            if(tell)m.bubble.ShowNotice(T(L"設定の「会話」で、使うモデルを選んでください（Ollama などを起動してから「一覧を取得」）。\n"
                                          L"タイマーやリマインダー、やることは、LLMなしでも頼めます（例：「5分後に教えて」「15時に会議って教えて」「やることに牛乳を追加」）。",
                                          L"Choose a model under Talking in the settings (start Ollama or the like, then press Get list).\n"
                                          L"Timers, reminders and to-dos work without it (e.g. \"remind me in 5 minutes\", \"remind me at 3pm to call mom\", \"add milk to my todo list\")."));
            return false;
        }
        if(const auto problem=CheckLocalEndpoint(app.settings.chatEndpoint);!problem.empty())
        {
            if(tell)m.bubble.ShowNotice(problem);
            return false;
        }
        if(!m.chat)m.chat=std::make_unique<LocalChat>(m.hwnd);
        return true;
    }

    // The feelings a reply may start with, as the tags the LLM is asked to write.
    // (English replies are asked for the English tag in square brackets.)
    struct Feeling {const wchar_t* japanese;const wchar_t* english;Expression expression;};
    constexpr Feeling Feelings[]={
        {L"笑顔",L"smile",Expression::Smile},{L"驚き",L"surprise",Expression::Surprise},{L"困り",L"troubled",Expression::Troubled},
        {L"怒り",L"angry",Expression::Angry},{L"悲しみ",L"sad",Expression::Sad},{L"照れ",L"shy",Expression::Shy},{L"普通",L"neutral",Expression::Neutral}};

    // How the LLM is asked to mark the feeling at the start of a reply, in the language in use.
    std::wstring FeelingTags()
    {
        std::wstring tags;
        for(const auto& f:Feelings)tags+=English()?L"["+std::wstring(f.english)+L"] ":L"［"+std::wstring(f.japanese)+L"］";
        return tags;
    }

    // The feeling a reply starts with, if its tag has come in (near the start, in either language).
    const Feeling* ReplyFeeling(const std::wstring& reply)
    {
        std::wstring head=reply.substr(0,24);
        std::transform(head.begin(),head.end(),head.begin(),[](wchar_t c){return static_cast<wchar_t>(std::towlower(c));});
        for(const auto& f:Feelings)
            if(head.find(f.japanese)!=std::wstring::npos||head.find(L"["+std::wstring(f.english))!=std::wstring::npos||
               head.find(L"［"+std::wstring(f.english))!=std::wstring::npos)return &f;
        return nullptr;
    }

    void BeginReply(Mascot& m,std::vector<ChatMessage> messages);
    void EndBanter(const wchar_t* why);
    void SayFixed(Mascot& m,const std::wstring& text,std::string sound={});
    Mascot* PickTeller(double waited,const std::wstring& model={});

    // The date and time for the LLM, in the language in use.
    std::wstring NowText()
    {
        SYSTEMTIME now{};
        GetLocalTime(&now);
        wchar_t text[96]{};
        if(English())
        {
            static constexpr const wchar_t* Days[]={L"Sunday",L"Monday",L"Tuesday",L"Wednesday",L"Thursday",L"Friday",L"Saturday"};
            static constexpr const wchar_t* Months[]={L"January",L"February",L"March",L"April",L"May",L"June",L"July",L"August",L"September",L"October",L"November",L"December"};
            swprintf_s(text,L"%s, %s %d, %d, %d:%02d",Days[now.wDayOfWeek%7],Months[(now.wMonth+11)%12],now.wDay,now.wYear,now.wHour,now.wMinute);
        }
        else
        {
            static constexpr const wchar_t* Days[]={L"日",L"月",L"火",L"水",L"木",L"金",L"土"};
            swprintf_s(text,L"%d年%d月%d日（%s）%d時%02d分",now.wYear,now.wMonth,now.wDay,Days[now.wDayOfWeek%7],now.wHour,now.wMinute);
        }
        return text;
    }

    // Ask for a reply to the conversation as it stands; query is what the memory is searched for.
    void StartReply(Mascot& m,const std::wstring& query)
    {
        // The last six exchanges are enough for a chat at the desk.
        while(m.conversation.size()>12)m.conversation.erase(m.conversation.begin());
        const std::wstring& text=query;
        const std::wstring clock=NowText();
        const std::wstring& user=app.settings.userName;
        const std::wstring partner=user.empty()
            ?std::wstring(T(L"話し相手の名前は分からないので、名前では呼ばないでください（「◯◯さん」のような書き方もしないでください）。\n",
                            L"You do not know the name of the person you talk with, so do not call them by any name.\n"))
            :Fmt(T(L"話し相手（あなたに話しかけている人）の名前は「{0}」です。\n",L"The person talking with you is called \"{0}\".\n"),{user});
        std::wstring remembered;
        if(app.settings.chatMemory)
            if(const std::wstring notes=m.memory.Recall(text,1500);!notes.empty())
                remembered=T(L"\n以前の会話で覚えたこと（必要なときだけ自然に話に生かしてください。ここにないことを覚えているふりはしないでください）：\n",
                             L"\nWhat you remember from earlier conversations (bring it in naturally, only when it fits; do not pretend to remember anything not listed here):\n")+notes+L"\n";
        if(app.settings.bond)remembered+=BondPrompt(m);
        std::vector<ChatMessage> messages;
        if(English())
            messages.push_back({L"system",
                L"You are \""+m.character.name+L"\".\n"+m.character.persona+L"\n\n"+partner+remembered+
                L"It is now "+clock+L".\n"
                L"Your replies appear in a speech bubble over your head on the desktop. "
                L"Always answer in English, in one to three short, casual spoken sentences. Do not use Markdown, lists, emoji or emoticons.\n"
                L"Begin every reply with how you feel, as exactly one of "+FeelingTags()+L"(for example: [smile] Oh, really!). "
                L"Use that tag only once, at the very start.\n"
                L"When what the other person says is in ( ), it is not something they said but a description of the situation: speak to them first, in a way that suits it."});
        else
            messages.push_back({L"system",
                L"あなたは「"+m.character.name+L"」です。\n"+m.character.persona+L"\n\n"+partner+remembered+
                L"いまは"+clock+L"です。\n"
                L"あなたの返事は、デスクトップの上にいるあなたの頭上の吹き出しに表示されます。"
                L"1〜3文くらいの短い話し言葉で答えてください。Markdown、箇条書き、絵文字、顔文字は使わないでください。\n"
                L"返事のいちばん最初に、そのときの気持ちを"+FeelingTags()+L"のどれか1つで書いてください（例：［笑顔］そうなんだ！）。"
                L"この印は最初の1つだけで、ほかの所には書かないでください。\n"
                L"話し相手の発言が（ ）で囲まれているときは、実際の発言ではなく状況の説明です。その状況に合わせて、あなたから話しかけてください。"});
        messages.insert(messages.end(),m.conversation.begin(),m.conversation.end());
        BeginReply(m,std::move(messages));
    }

    // A reply (or a line said to another character) starts streaming into her bubble.
    void BeginReply(Mascot& m,std::vector<ChatMessage> messages)
    {
        m.commentLine=false;   // a watcher's word asks again after this (WatcherComment)
        m.reply.clear();
        m.replyShown=0;
        m.speech.Reset();
        m.replyFeelingSet=false;
        if(m.voice)m.voice->CancelAll();   // what was left of the last reply is not said
        m.chatRequest=m.chat->Start(app.settings.chatEndpoint,app.settings.chatModel,std::move(messages));
        m.bubble.Begin(m.character.name);
        Trace(L"%.1f talk: request %d",app.clock,m.chatRequest);
    }

    bool HandlePlan(Mascot& m,const std::wstring& said);

    void Talk(Mascot& m,const std::wstring& text)
    {
        if(InBanter(m))EndBanter(L"the user talks to one of them");
        m.fallbackLine.clear();
        if(HandlePlan(m,text))return;
        if(!ChatReady(m,true))return;
        m.conversation.push_back({L"user",text});
        StartReply(m,text);
    }

    // She speaks first: situation says why (it goes in as a stage direction in brackets).
    // fallback: said as it is if the LLM does not answer.
    void SpeakFirst(Mascot& m,const std::wstring& situation,const std::wstring& fallback={})
    {
        if(ExternalChat())
        {
            // The program holding the conversation decides what she says; news that must reach
            // the user (an alarm, an update) is said as it is.
            Trace(L"%.1f speak first (another program): %s",app.clock,situation.c_str());
            if(!fallback.empty())SayFixed(m,fallback);
            else Emit("speakFirst",m,"\"situation\":"+Net::JsonString(situation));
            return;
        }
        if(!ChatReady(m,false))return;
        m.fallbackLine=fallback;
        Trace(L"%.1f speak first: %s",app.clock,situation.c_str());
        m.conversation.push_back({L"user",English()?L"("+situation+L")":L"（"+situation+L"）"});
        StartReply(m,situation);
    }

    // The user said something to her (in the input box). The programs listening hear it; while
    // one holds the conversation, it answers (with /say) instead of the LLM, and she waits for
    // that with bouncing dots, a minute at most. Timers, reminders and to-dos stay hers.
    void UserSaid(Mascot& m,const std::wstring& text)
    {
        AddBond(m,BondAction::Talk);
        if(!ExternalChat())
        {
            Emit("said",m,"\"text\":"+Net::JsonString(text)+",\"answeredBy\":\"app\"");
            Talk(m,text);
            return;
        }
        if(InBanter(m))EndBanter(L"the user talks to one of them");
        m.fallbackLine.clear();
        const bool plan=HandlePlan(m,text);
        Emit("said",m,"\"text\":"+Net::JsonString(text)+",\"answeredBy\":"+(plan?"\"app\"":"\"external\""));
        if(plan)return;
        if(m.chat)m.chat->Cancel();
        m.chatRequest=0;
        if(m.voice)m.voice->CancelAll();
        m.speech.Reset();
        m.bubble.Begin(m.character.name);
        m.externalWaitUntil=app.clock+60;
        Trace(L"%.1f said to another program",app.clock);
    }

    // Waiting for the other program's answer: given up after a minute, or when it lets go of
    // the conversation (its stream closed).
    void UpdateExternalWait(Mascot& m)
    {
        if(m.externalWaitUntil<0)return;
        if(app.clock<m.externalWaitUntil&&ExternalChat())return;
        m.externalWaitUntil=-1;
        if(!m.bubble.Talking())m.bubble.Hide();
        Trace(L"%.1f no answer from another program",app.clock);
    }

    // Greetings for the time of day (once per part of the day, restarts included), a welcome
    // back after a while away, and now and then a word of her own. Never over a reply, the
    // input box, or while the user is away.
    // Seconds since the last keyboard or mouse input anywhere.
    double InputIdleSeconds()
    {
        LASTINPUTINFO input{sizeof(input)};
        return GetLastInputInfo(&input)?(GetTickCount()-input.dwTime)/1000.0:0.0;
    }

    // With nobody at the computer for five minutes she dozes off where she is (standing,
    // sitting or hanging, not in the middle of anything); any input wakes her, now and then
    // with a yawn.
    void UpdateDozing(Mascot& m)
    {
        if(m.forcedDoze)return;
        if(app.settings.noDoze)
        {
            if(m.dozing){m.dozing=false;m.model.SetDozing(false);Emit("doze",m,"\"dozing\":false");}
            return;
        }
        const Activity a=m.model.CurrentActivity();
        const bool still=(a==Activity::Idle||a==Activity::Sit||a==Activity::Hang||a==Activity::Lie)&&m.travel==Travel::None&&
                         !m.model.MotionPlaying()&&!(m.chat&&m.chat->Busy())&&!m.bubble.Visible()&&!m.chatInput.IsOpen();
        const double idle=InputIdleSeconds();
        if(!m.dozing&&still&&idle>=5*60)
        {
            m.dozing=true;
            m.model.SetDozing(true);
            Trace(L"%.1f doze off",app.clock);
            Emit("doze",m,"\"dozing\":true");
        }
        else if(m.dozing&&(idle<2||!still))
        {
            m.dozing=false;
            m.model.SetDozing(false);
            if(idle<2&&a==Activity::Idle&&app.Random01()<0.5f)m.model.Emote(L"yawn");
            Trace(L"%.1f wake up",app.clock);
            Emit("doze",m,"\"dozing\":false");
        }
        if(m.dozing)m.nextDecision=std::max(m.nextDecision,app.clock+10);   // no wandering off asleep
    }

    // With several characters, one of them speaks: picked at random among those standing or
    // resting on a surface, and never while another one is talking (or being talked to).
    bool TodaySummary(std::wstring& line,std::wstring& facts);

    void MaybeSpeakFirst()
    {
        if(!app.settings.chatInitiative||(app.settings.chatModel.empty()&&!ExternalChat())||app.clock<8)return;
        if(app.focus.on&&!app.focus.resting)return;   // focus mode: the user is working
        if(app.banter.stage!=App::Banter::Stage::None)return;
        const double idle=InputIdleSeconds();
        if(idle>=15*60&&app.awaySince<0)app.awaySince=app.clock-idle;
        std::vector<Mascot*> free;
        for(const auto& owned:app.mascots)
        {
            const Mascot& each=*owned;
            if(each.inDungeon||each.inMahjong||each.inAirHockey||each.inTableTennis||each.inBowling||each.inHanafuda||each.inOthello||each.inGomoku||each.inShogi||each.inHexWar||each.inBlackjack||each.inOldMaid||each.inPoker||each.inGinRummy||each.inBlockTower||each.inPageOne||each.inChess||each.inSolitaire||each.inForts||each.inRuins||each.inGolf)continue;   // she is away; the others may still speak first
            if((each.chat&&each.chat->Busy())||each.bubble.Visible()||each.chatInput.IsOpen()||each.speech.Speaking())return;
            if(each.place==Place::Ground&&each.model.CurrentActivity()!=Activity::Grabbed&&each.travel==Travel::None)free.push_back(owned.get());
        }
        if(free.empty())return;
        auto anyone=[&]()->Mascot&{return *free[std::min(free.size()-1,static_cast<size_t>(app.Random01()*free.size()))];};
        if(app.awaySince>=0&&idle<3)
        {
            const int minutes=static_cast<int>((app.clock-app.awaySince)/60);
            app.awaySince=-1;
            SpeakFirst(anyone(),Fmt(T(L"話し相手が{0}分ほど席を外していて、いまパソコンの前に戻ってきました。おかえりのひと言を",
                                     L"The person you talk with was away from the computer for about {0} minutes and has just come back. Say a word of welcome back"),
                                   {std::to_wstring(minutes)}));
            app.nextChatterAt=std::max(app.nextChatterAt,app.clock+20*60);
            return;
        }
        if(idle>90)return;
        SYSTEMTIME now{};
        GetLocalTime(&now);
        const int h=now.wHour;
        const wchar_t* slot=h>=5&&h<10?L"morning":h>=11&&h<14?L"noon":h>=18&&h<22?L"evening":(h>=23||h<3)?L"late":nullptr;
        if(slot)
        {
            wchar_t key[40]{};
            swprintf_s(key,L"%04d-%02d-%02d %s",now.wYear,now.wMonth,now.wDay,slot);
            // The morning's is today's plans, when there are any (MaybeMorningSummary).
            std::wstring line,facts;
            const bool summary=std::wstring(slot)==L"morning"&&app.settings.morningSummary&&TodaySummary(line,facts);
            if(app.settings.lastGreeting!=key&&!summary)
            {
                app.settings.lastGreeting=key;
                app.settings.Save(app.settingsPath);
                const std::wstring s=slot;
                SpeakFirst(anyone(),s==L"morning"?T(L"朝です。話し相手がパソコンを使い始めました。朝のあいさつを",L"It is morning. The person you talk with has started using the computer. Say good morning"):
                           s==L"noon"?T(L"お昼どきです。お昼ごはんのことなどで、軽く声をかけて",L"It is around lunchtime. Say something light, about lunch or the like"):
                           s==L"evening"?T(L"夕方から夜の時間です。今日一日おつかれさまの気持ちで、ひと言",L"It is evening. Say a word of thanks for the day's work"):
                                          T(L"夜遅い時間です。夜ふかしを気づかうひと言を",L"It is late at night. Say a word of concern about staying up late"));
                app.nextChatterAt=std::max(app.nextChatterAt,app.clock+20*60);
                return;
            }
        }
        if(app.clock>=app.nextChatterAt)
        {
            app.nextChatterAt=app.clock+Interval(app.settings.chatterMinutes);
            SpeakFirst(anyone(),T(L"特に用事はないけれど、話し相手に何かひと言話しかけたくなりました。覚えていることや、いまの時間帯・季節にちなんだ話題で",
                                  L"Nothing in particular, but you feel like saying a word to the person you talk with: about something you remember, or the time of day or the season"));
        }
    }

    // The face keeps the reply's feeling while she speaks, and a few seconds after.
    void UpdateFeeling(Mascot& m)
    {
        if((m.chat&&m.chat->Busy())||m.speech.Speaking()||m.bubble.Talking()){m.feelingUntil=app.clock+3;return;}
        if(m.feelingUntil>=0&&app.clock>=m.feelingUntil)
        {
            m.feelingUntil=-1;
            m.model.SetExpression(Expression::Neutral,false);
        }
    }

    // Visiting, the first character is the user's own: what the user types she says to the
    // other side (in her bubble here, in hers there), not to the LLM.
    bool VisitTalking(const Mascot& m)
    {
        return visit.link&&visit.link->State()==Visit::Status::Connected&&!app.mascots.empty()&&&m==app.mascots.front().get();
    }

    void VisitSay(Mascot& m,const std::wstring& text)
    {
        if(text.empty())return;
        SayFixed(m,text);
        visit.link->SendChat(text);
        visit.faceUntil=app.clock+8;
        ++visit.linesSent;
        Trace(L"%.1f visit: said %s",app.clock,text.c_str());
    }

    void OpenChatInput(Mascot& m)
    {
        // Just above the feet, over the legs, so it is close to her without hiding the face.
        const RECT r=FrameRect(m);
        const POINT ground=GroundPointOnScreen(m);
        m.chatInput.Open(m.hwnd,{(r.left+r.right)/2,ground.y-static_cast<LONG>(ModelHeightPixels(m)*0.12)},[&m](const std::wstring& text){
            if(VisitTalking(m))VisitSay(m,text);
            else UserSaid(m,text);
        });
    }

    // Show and say the reply as far as text goes (it only ever grows).
    void Reveal(Mascot& m,const std::wstring& text)
    {
        if(text.size()<=m.replyShown)return;
        m.bubble.Append(text.substr(m.replyShown));
        m.speech.Add(text.substr(m.replyShown));
        m.replyShown=text.size();
    }

    // A line said to another character is that character's line only. A name in front of it
    // ("空：") and quotes around it go, and it ends at the first line break: small models go on
    // to write the other one's line too. complete: the line has ended before the reply has.
    std::wstring BanterLine(const Mascot& m,const std::wstring& clean,bool& complete)
    {
        complete=false;
        std::wstring line=clean;
        for(const wchar_t* separator:{L"：",L":"})
        {
            const std::wstring prefix=m.character.name+separator;
            if(line.rfind(prefix,0)==0){line.erase(0,prefix.size());break;}
            if(line.size()<prefix.size()&&prefix.rfind(line,0)==0)return {};   // may become one
        }
        line.erase(0,std::min(line.size(),line.find_first_not_of(L" 　")));
        if(!line.empty()&&line[0]==L'「')
        {
            line.erase(0,1);
            if(const size_t close=line.find(L'」');close!=std::wstring::npos){line.resize(close);complete=true;}
        }
        if(const size_t end=line.find_first_of(L"\r\n");end!=std::wstring::npos){line.resize(end);complete=true;}
        return line;
    }

    void FinishBanterLine(Mascot& m,std::wstring line);

    // Her word asked for in a game's window: to that window's bubble.
    void GameHeard(Mascot& m,const std::wstring& line,bool done)
    {
        if(m.inMahjong)MahjongHeard(line,done);
        else if(m.inHanafuda)HanafudaHeard(line,done);
        else if(m.inOthello)OthelloHeard(line,done);
        else if(m.inGomoku)GomokuHeard(line,done);
        else if(m.inSolitaire)SolitaireHeard(line,done);
        else if(m.inShogi)ShogiHeard(line,done);
        else if(m.inHexWar)HexWarHeard(line,done);
        else if(m.inBlackjack)BlackjackHeard(line,done);
        else if(m.inPoker)PokerHeard(line,done);
        else if(m.inGinRummy)GinRummyHeard(line,done);
        else if(m.inPageOne)PageOneHeard(line,done);
        else if(m.inBlockTower)BlockTowerHeard(line,done);
        else if(m.inForts)FortsHeard(line,done);
        else if(m.inChess)ChessHeard(line,done);
        else if(m.inOldMaid)OldMaidHeard(line,done);
        else DungeonHeard(line,done);
    }

    // Diagnostics: the watchers' words, for the snapshot's report.
    std::wstring& CommentsSaid(){static std::wstring said;return said;}

    // A watcher's word on the game, ended: shown and said (the fallback when none came).
    void FinishComment(Mascot& m,std::wstring line)
    {
        m.commentLine=false;
        CommentsSaid()+=L"  "+m.character.name+L": "+(line.empty()?L"(fallback) "+m.commentFallback:line)+L"\n";
        while(!line.empty()&&std::iswspace(line.back()))line.pop_back();
        if(line.empty())
        {
            m.speech.Reset();
            if(!m.commentFallback.empty())SayFixed(m,m.commentFallback);
            else m.bubble.Hide();
            return;
        }
        Reveal(m,line);
        m.speech.Finish();
        m.bubble.Finish();
        Trace(L"%.1f comment: %s: %s",app.clock,m.character.name.c_str(),line.c_str());
    }

    void OnChatText(Mascot& m,std::wstring* text,int id)
    {
        std::unique_ptr<std::wstring> owned(text);
        if(id!=m.chatRequest)return;
        m.reply+=*owned;
        if(!m.replyFeelingSet)
            if(const Feeling* feeling=ReplyFeeling(m.reply))
            {
                m.replyFeelingSet=true;
                // No gesture with it in a game (her arms are the game's there).
                m.model.SetExpression(feeling->expression,!(m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf));
                // Eases out a while after (UpdateFeeling holds it on while she talks). Not
                // left unset: a quick answer can end before a frame sees the chat busy, and
                // her face then kept the feeling for good (smiling eyes through a whole game).
                m.feelingUntil=app.clock+3;
                Trace(L"%.1f talk: feeling %s",app.clock,feeling->english);
            }
        if(m.gameLine&&m.gameChat)
        {
            // By the campfire: her whole answer, as it grows.
            const std::wstring text=CleanReply(m.reply);
            Reveal(m,text);
            GameHeard(m,text,false);
            return;
        }
        if(m.gameLine)
        {
            // One line, to the dungeon's bubble (and her voice); the rest, if any, is not waited for.
            bool complete=false;
            const std::wstring line=BanterLine(m,CleanReply(m.reply),complete);
            Reveal(m,line);
            GameHeard(m,line,complete);
            if(complete)
            {
                if(m.chat)m.chat->Cancel();
                m.chatRequest=0;
                m.gameLine=false;
                m.speech.Finish();
            }
            return;
        }
        if(m.banterLine||m.commentLine)
        {
            bool complete=false;
            const std::wstring line=BanterLine(m,CleanReply(m.reply),complete);
            Reveal(m,line);
            if(complete)
            {
                // The rest would be more than her line: stop the request here.
                if(m.chat)m.chat->Cancel();
                m.chatRequest=0;
                if(m.commentLine)FinishComment(m,line);
                else FinishBanterLine(m,line);
            }
            return;
        }
        Reveal(m,CleanReply(m.reply));
    }

    void OnChatDone(Mascot& m,std::wstring* error,int id)
    {
        std::unique_ptr<std::wstring> owned(error);
        if(id!=m.chatRequest)return;
        Trace(L"%.1f talk: request %d done %s",app.clock,id,owned->c_str());
        if(m.gameLine&&m.gameChat)
        {
            m.gameLine=m.gameChat=false;
            const std::wstring text=owned->empty()?CleanReply(m.reply+L"\n"):std::wstring();
            if(!text.empty())Reveal(m,text);
            m.speech.Finish();
            GameHeard(m,text,true);
            return;
        }
        if(m.gameLine)
        {
            m.gameLine=false;
            bool complete=false;
            const std::wstring line=owned->empty()?BanterLine(m,CleanReply(m.reply+L"\n"),complete):std::wstring();
            if(!line.empty())Reveal(m,line);
            m.speech.Finish();
            GameHeard(m,line,true);
            return;
        }
        if(m.commentLine)
        {
            bool complete=false;
            FinishComment(m,owned->empty()?BanterLine(m,CleanReply(m.reply+L"\n"),complete):std::wstring());
            return;
        }
        if(m.banterLine)
        {
            if(!owned->empty())
            {
                m.banterLine=false;
                m.speech.Reset();
                m.bubble.ShowNotice(*owned);
                EndBanter(L"no reply");
                return;
            }
            bool complete=false;
            FinishBanterLine(m,BanterLine(m,CleanReply(m.reply+L"\n"),complete));
            return;
        }
        if(!owned->empty())
        {
            // Not answered: forget the question too, and say why (or what she had to say).
            if(!m.conversation.empty()&&m.conversation.back().role==L"user")m.conversation.pop_back();
            m.speech.Reset();
            if(!m.fallbackLine.empty()){SayFixed(m,std::wstring(m.fallbackLine));return;}
            m.bubble.ShowNotice(*owned);
            return;
        }
        m.fallbackLine.clear();
        std::wstring clean=CleanReply(m.reply+L"\n");
        while(!clean.empty()&&std::iswspace(clean.back()))clean.pop_back();
        const size_t start=clean.find_first_not_of(L" \t\r\n");
        clean=start==std::wstring::npos?std::wstring():clean.substr(start);
        // The last piece held back (a possible tag start) is shown and said now.
        if(const std::wstring all=CleanReply(m.reply+L"\n");all.size()>m.replyShown)
        {
            const std::wstring rest=all.substr(m.replyShown);
            m.bubble.Append(rest);
            m.speech.Add(rest);
            m.replyShown=all.size();
        }
        m.speech.Finish();
        if(!clean.empty())
        {
            if(app.settings.chatMemory&&!m.conversation.empty()&&m.conversation.back().role==L"user"&&
               m.conversation.back().content.rfind(L"（",0)!=0&&m.conversation.back().content.rfind(L"(",0)!=0)
            {
                m.unmemorized.push_back(m.conversation.back());
                m.unmemorized.push_back({L"assistant",clean});
                while(m.unmemorized.size()>24)m.unmemorized.erase(m.unmemorized.begin());
            }
            m.lastReplyAt=app.clock;
            m.conversation.push_back({L"assistant",clean});
        }
        else if(!m.conversation.empty()&&m.conversation.back().role==L"user")m.conversation.pop_back();
        m.bubble.Finish();
    }

    // ---- Characters talking with each other -----------------------------------------------

    // What two characters may start talking about (the prompt adds the date and time). The
    // recent chats' topics are not picked again (see PickBanterTopic).
    constexpr const wchar_t* BanterTopics[]={
        L"いまの季節や天気のこと",L"好きな食べ物やおやつのこと",L"最近気になっていること",L"休みの日にしてみたいこと",
        L"デスクトップの上での暮らしのこと",L"このパソコンの持ち主（いつも話しかけてくれる人）のこと",L"相手に前から聞いてみたかったこと",L"いまの時間帯にちなんだこと",
        L"好きな音楽や歌のこと",L"ちょっとした思い出話",L"見てみたい景色",L"苦手なもの",
        L"もし一日だけ人間の世界に出られたら",L"最近覚えた言葉",L"相手のいいところ",L"理想の休憩のしかた",
        L"画面の中から見えるもの（アイコンやウィンドウ）",L"子どものころの夢",L"ちょっとした失敗談",L"好きな言葉や口ぐせ",
        L"行ってみたい場所",L"自分を動物にたとえると",L"今日がんばったこと",L"得意なこと",
        L"ちょっとした秘密（話せる範囲で）",L"好きな色や服",L"もし魔法がひとつ使えたら",L"朝型か夜型か",
        L"最近笑ったこと",L"ふたりで一緒にやってみたいこと",L"好きな季節の行事",L"眠れない夜にすること",
        L"小さな幸せ",L"ゲームや遊びのこと",L"本や物語のこと",L"雨の日の過ごし方",
        L"好きな飲み物",L"持ち主に内緒で話したいこと（やさしい話）",L"宇宙や星のこと",L"デスクトップの中のお気に入りの場所",
        L"これからの夢",L"今日の日付にちなんだこと（記念日や季節の行事）",L"ちょっとした豆知識",L"なんでもない雑談（特にテーマなし）",L"相手のまねをしてみる"
    };
    constexpr const wchar_t* EnglishBanterTopics[]={
        L"the season and the weather",L"favorite foods and snacks",L"something on your mind lately",
        L"what you would like to do on a day off",L"life on the desktop",L"the owner of this computer (who always talks to you)",
        L"something you have long wanted to ask the other",L"something about this time of day",L"favorite music and songs",
        L"a little memory",L"a view you would like to see",L"something you are not good with",
        L"if you could go out into the human world for a day",L"a word you learned recently",L"something you like about the other",
        L"your ideal way to take a break",L"what you can see from inside the screen (icons, windows)",L"a childhood dream",
        L"a small blunder",L"a favorite phrase or saying",L"a place you would like to go",
        L"which animal you would each be",L"something you did your best at today",L"something you are good at",
        L"a little secret (as much as you can tell)",L"favorite colors and clothes",L"if you could use one spell",
        L"morning person or night owl",L"something that made you laugh lately",L"something to try together",
        L"a seasonal event you like",L"what you do on a sleepless night",L"a small happiness",
        L"games and play",L"books and stories",L"how to spend a rainy day",
        L"favorite drinks",L"something to say behind the owner's back (kindly)",L"space and stars",
        L"a favorite spot on the desktop",L"a dream for the future",L"something about today's date (a day of note or a seasonal event)",L"a bit of trivia",
        L"idle chit-chat about nothing in particular",L"imitating each other"
    };
    static_assert(std::size(BanterTopics)==std::size(EnglishBanterTopics));
    // How the first line starts the chat, picked at random alongside the topic.
    constexpr const wchar_t* BanterOpeners[]={
        L"質問をして",L"ちょっとした自慢をして",L"相手を軽くからかって",L"クイズを出して",
        L"小さな悩みを打ち明けて",L"最近気づいたことを話して",L"相手をほめて",L"「もしも〜だったら」という話をふって",
        L"意見が分かれそうなことを聞いて",L"ふと思い出したことを話して",L"提案や誘いをして",L"独り言のようにつぶやいて"
    };
    constexpr const wchar_t* EnglishBanterOpeners[]={
        L"by asking a question",L"with a small boast",L"by teasing them a little",
        L"with a quiz",L"by confiding a small worry",L"with something you noticed lately",
        L"by complimenting them",L"with a \"what if\"",L"by asking something you two may disagree on",
        L"with something that just came to mind",L"with a suggestion or an invitation",L"by musing aloud"
    };
    static_assert(std::size(BanterOpeners)==std::size(EnglishBanterOpeners));

    // Someone is saying something, about to, or being talked to: nobody else starts talking.
    bool AnyoneTalking()
    {
        // One in the dungeon talks there, not over the ones on the desktop.
        return std::any_of(app.mascots.begin(),app.mascots.end(),[](const auto& m){
            return !m->inDungeon&&!m->inMahjong&&!m->inAirHockey&&!m->inTableTennis&&!m->inBowling&&!m->inHanafuda&&!m->inOthello&&!m->inGomoku&&!m->inShogi&&!m->inHexWar&&!m->inBlackjack&&!m->inOldMaid&&!m->inPoker&&!m->inGinRummy&&!m->inBlockTower&&!m->inPageOne&&!m->inChess&&!m->inSolitaire&&!m->inForts&&!m->inRuins&&!m->inGolf&&((m->chat&&m->chat->Busy())||m->bubble.Visible()||m->chatInput.IsOpen()||m->speech.Speaking());});
    }

    void EndBanter(const wchar_t* why)
    {
        auto& b=app.banter;
        if(b.stage==App::Banter::Stage::None)return;
        Trace(L"%.1f banter ends: %s",app.clock,why);
        // Kept (with its first two lines) so the next chats go elsewhere.
        if(!b.lines.empty()&&b.first&&b.second)
        {
            std::wstring opening;
            for(size_t i=0;i<std::min<size_t>(b.lines.size(),2);++i)
            {
                std::wstring said=b.lines[i].second;
                if(said.size()>60)said=said.substr(0,60)+L"…";
                opening+=(opening.empty()?L"":L" / ")+b.lines[i].first+L"："+said;
            }
            for(wchar_t& c:opening)if(c==L'\t'||c==L'\r'||c==L'\n')c=L' ';
            auto& recent=app.settings.recentBanters;
            recent.push_back({b.first->character.name,b.second->character.name,b.topicIndex,b.openerIndex,opening});
            if(recent.size()>Settings::MaxBanterRecords)recent.erase(recent.begin(),recent.end()-Settings::MaxBanterRecords);
            app.settings.Save(app.settingsPath);
        }
        for(Mascot* m:{b.first,b.second})
            if(m&&m->banterLine)
            {
                // A line still coming is dropped; what was shown of it fades out.
                if(m->chat)m->chat->Cancel();
                m->chatRequest=0;
                m->banterLine=false;
                m->speech.Finish();
                m->bubble.Finish();
            }
        b=App::Banter{};
    }

    // The line has ended: the rest is shown and said, and it joins what they have said.
    void FinishBanterLine(Mascot& m,std::wstring line)
    {
        Reveal(m,line);
        m.speech.Finish();
        m.bubble.Finish();
        m.banterLine=false;
        while(!line.empty()&&std::iswspace(line.back()))line.pop_back();
        if(line.empty()){EndBanter(L"an empty line");return;}
        app.banter.lines.push_back({m.character.name,line});
        --app.banter.linesLeft;
        Trace(L"%.1f banter: %s: %s",app.clock,m.character.name.c_str(),line.c_str());
    }

    // Free to talk: standing on a surface with nothing else to do.
    bool FreeToTalk(Mascot& c)
    {
        return !c.inDungeon&&!c.inMahjong&&!c.inAirHockey&&!c.inTableTennis&&!c.inBowling&&!c.inHanafuda&&!c.inOthello&&!c.inGomoku&&!c.inShogi&&!c.inHexWar&&!c.inBlackjack&&!c.inOldMaid&&!c.inPoker&&!c.inGinRummy&&!c.inBlockTower&&!c.inPageOne&&!c.inChess&&!c.inSolitaire&&!c.inForts&&!c.inRuins&&!c.inGolf&&c.place==Place::Ground&&c.travel==Travel::None&&c.model.CurrentActivity()==Activity::Idle&&
               !MotionBusy(c)&&!c.dozing&&!c.chatInput.IsOpen();
    }

    // A place in a list of count, at random, but not one the latest chats used (the last
    // `recent` of them, whoever talked).
    template<class Field> int PickAvoiding(size_t count,Field field,size_t recent)
    {
        const auto& records=app.settings.recentBanters;
        std::vector<int> choices;
        for(int i=0;i<static_cast<int>(count);++i)
            if(std::none_of(records.end()-static_cast<std::ptrdiff_t>(std::min(recent,records.size())),records.end(),
                            [&](const Settings::BanterRecord& r){return field(r)==i;}))choices.push_back(i);
        if(choices.empty())for(int i=0;i<static_cast<int>(count);++i)choices.push_back(i);
        return choices[std::min(choices.size()-1,static_cast<size_t>(app.Random01()*choices.size()))];
    }

    // What these two talked about lately (at most 3, oldest first), for the prompt: so they do
    // not go over the same ground again.
    std::wstring RecentBanters(const Mascot& a,const Mascot& b)
    {
        std::vector<const Settings::BanterRecord*> theirs;
        for(const auto& r:app.settings.recentBanters)
            if((r.first==a.character.name&&r.second==b.character.name)||(r.first==b.character.name&&r.second==a.character.name))theirs.push_back(&r);
        if(theirs.size()>3)theirs.erase(theirs.begin(),theirs.end()-3);
        std::wstring text;
        for(const auto* r:theirs)
        {
            const bool known=r->topic>=0&&r->topic<static_cast<int>(std::size(BanterTopics));
            const std::wstring topic=known?(English()?EnglishBanterTopics[r->topic]:BanterTopics[r->topic]):std::wstring(L"?");
            text+=English()?L"- About "+topic+L". It began: "+r->opening+L"\n":L"- 話題："+topic+L"　始まり："+r->opening+L"\n";
        }
        if(text.empty())return text;
        return T(L"\n最近の二人のおしゃべり（同じ話をくり返さないで。話の中身も、言い回しも、始め方も変えてください）：\n",
                 L"\nWhat you two talked about lately (do not repeat it: change what you talk about, how you say it, and how you begin):\n")+text;
    }

    // Two characters free to talk get together: the second walks over to stand beside the
    // first (on the side she comes from, if there is room), or warps there from another
    // surface. Staying put, they talk from where they are. False when no two can.
    bool StartBanter()
    {
        std::vector<Mascot*> free;
        for(const auto& owned:app.mascots)if(FreeToTalk(*owned))free.push_back(owned.get());
        if(free.size()<2)return false;
        auto pick=[&]{
            const size_t i=std::min(free.size()-1,static_cast<size_t>(app.Random01()*free.size()));
            Mascot* c=free[i];
            free.erase(free.begin()+static_cast<std::ptrdiff_t>(i));
            return c;
        };
        Mascot& first=*pick();
        Mascot& second=*pick();
        if(!ChatReady(first,false)||!ChatReady(second,false))return false;
        double left,right;
        SurfaceRange(first,left,right);
        const double gap=(ModelHalfWidthPixels(first)+ModelHalfWidthPixels(second))*0.8;
        const double side=CenterX(second)>=CenterX(first)?1:-1;
        double x=CenterX(first)+side*gap;
        if(x<left||x>right)x=CenterX(first)-side*gap;
        if(!app.settings.stayPut&&(x<left||x>right))return false;

        auto& b=app.banter;
        b=App::Banter{};
        b.stage=App::Banter::Stage::Gathering;
        b.first=&first;b.second=&second;
        b.since=app.clock;
        b.topicIndex=PickAvoiding(std::size(BanterTopics),[](const Settings::BanterRecord& r){return r.topic;},8);
        b.topic=English()?EnglishBanterTopics[b.topicIndex]:BanterTopics[b.topicIndex];
        b.openerIndex=PickAvoiding(std::size(BanterOpeners),[](const Settings::BanterRecord& r){return r.opener;},3);
        b.opener=English()?EnglishBanterOpeners[b.openerIndex]:BanterOpeners[b.openerIndex];
        b.linesLeft=4+static_cast<int>(app.Random01()*3);   // 4 to 6 lines
        Trace(L"%.1f banter: %s and %s, %d lines about %s, starting %s",app.clock,first.character.name.c_str(),second.character.name.c_str(),b.linesLeft,b.topic.c_str(),b.opener.c_str());
        const bool sameSurface=second.surfaceWindow==first.surfaceWindow&&std::abs(FeetLine(second)-FeetLine(first))<4;
        if(app.settings.stayPut)return true;
        if(sameSurface)
        {
            const double distance=std::abs(x-CenterX(second));
            if(distance>8)StartWalk(second,x,distance>ModelHeightPixels(second)?Activity::Run:Activity::Walk);
        }
        else
        {
            second.destinationWindow=first.surfaceWindow;
            second.destinationLine=FeetLine(first);
            second.destinationX=x;
            second.restPoseAt=-1;
            BeginWarp(second);
        }
        return true;
    }

    // One line of the conversation, by m: her persona and the partner's, what they have said
    // so far, and what they talk about.
    void SayBanterLine(Mascot& m)
    {
        auto& b=app.banter;
        Mascot& partner=&m==b.first?*b.second:*b.first;
        if(!ChatReady(m,false)){EndBanter(L"the LLM is not set up");return;}
        const std::wstring& name=m.character.name;
        const std::wstring& other=partner.character.name;
        const std::wstring clock=NowText();
        std::wstring otherPersona=partner.character.persona;
        if(otherPersona.size()>400)otherPersona=otherPersona.substr(0,400)+L"…";
        const std::wstring& user=app.settings.userName;
        std::wstring remembered;
        if(app.settings.chatMemory)
            if(const std::wstring notes=m.memory.Recall(b.topic,600);!notes.empty())
                remembered=T(L"\nこのパソコンの持ち主について、あなたが覚えていること（話に合うときだけ使ってください）：\n",
                             L"\nWhat you remember about the owner of this computer (use it only when it fits the talk):\n")+notes+L"\n";
        std::vector<ChatMessage> messages;
        std::wstring ask;
        if(English())
        {
            messages.push_back({L"system",
                L"You are \""+name+L"\".\n"+m.character.persona+L"\n\n"
                L"You are now chatting with \""+other+L"\", who is beside you on the desktop. \""+other+L"\" is like this:\n"+otherPersona+L"\n\n"+
                (user.empty()?std::wstring(L"The owner of this computer (who always talks to you both) is watching you two.\n")
                             :L"The owner of this computer (who always talks to you both) is called \""+user+L"\" and is watching you two.\n")+
                remembered+RecentBanters(m,partner)+
                L"It is now "+clock+L". What got the chat going: "+b.topic+L"\n"
                L"Your line appears in a speech bubble over your head. Write only your own (\""+name+L"\") line, in English: one short, casual spoken line of one or two sentences. "
                L"Do not write \""+other+L"\"'s lines, names, stage directions or anything in ( ). Do not use Markdown, lists, emoji or emoticons.\n"
                L"Begin your line with how you feel, as exactly one of "+FeelingTags()+L"(for example: [smile] Hey, guess what!)."});
            if(b.lines.empty())ask=L"Speak to \""+other+L"\" and start the chat, "+b.opener+L".";
            else
            {
                ask=L"The chat so far:\n";
                for(const auto& [who,said]:b.lines)ask+=who+L": "+said+L"\n";
                ask+=L"\nFollowing \""+other+L"\"'s last line, say \""+name+L"\"'s next line.";
                if(b.linesLeft<=1)ask+=L" This is the last line: bring the chat to a natural close.";
            }
            messages.push_back({L"user",ask});
        }
        else
        {
            messages.push_back({L"system",
                L"あなたは「"+name+L"」です。\n"+m.character.persona+L"\n\n"
                L"いま、デスクトップの上で、となりにいる「"+other+L"」とおしゃべりしています。「"+other+L"」は、こんな人です：\n"+otherPersona+L"\n\n"+
                (user.empty()?std::wstring(L"このパソコンの持ち主（いつも二人に話しかけてくれる人）が、二人の様子を見ています。\n")
                             :L"このパソコンの持ち主（いつも二人に話しかけてくれる人）の名前は「"+user+L"」で、二人の様子を見ています。\n")+
                remembered+RecentBanters(m,partner)+
                L"いまは"+clock+L"です。おしゃべりのきっかけ："+b.topic+L"\n"
                L"あなたのセリフは、あなたの頭上の吹き出しに表示されます。あなた（「"+name+L"」）のセリフを1つだけ、1〜2文の短い話し言葉で書いてください。"
                L"「"+other+L"」のセリフ、名前、ト書き、（ ）書きは書かないでください。Markdown、箇条書き、絵文字、顔文字は使わないでください。\n"
                L"セリフのいちばん最初に、そのときの気持ちを"+FeelingTags()+L"のどれか1つで書いてください（例：［笑顔］ねえ、聞いて！）。"});
            if(b.lines.empty())ask=L"あなたから「"+other+L"」に"+b.opener+L"、おしゃべりを始めてください。";
            else
            {
                ask=L"ここまでの二人の会話：\n";
                for(const auto& [who,said]:b.lines)ask+=who+L"："+said+L"\n";
                ask+=L"\n「"+other+L"」の最後のセリフに続けて、「"+name+L"」の次のセリフを言ってください。";
                if(b.linesLeft<=1)ask+=L"これで最後のひと言です。おしゃべりが自然に終わるように締めくくってください。";
            }
            messages.push_back({L"user",ask});
        }
        b.lineStarted=true;
        m.banterLine=true;
        BeginReply(m,std::move(messages));
    }

    // Now and then (every 20 to 40 minutes by default, with "speak first" on, while the user is at the
    // computer) two characters talk with each other: they get together, then take turns, one
    // line each, each said to its end before the reply. Anything that needs either of them
    // (picking one up, talking to one, the input box) ends it.
    void UpdateBanter()
    {
        using Stage=App::Banter::Stage;
        auto& b=app.banter;
        if(b.stage==Stage::None)
        {
            const bool due=app.banterRequested?app.clock>5:
                           app.settings.chatInitiative&&app.settings.banterMinutes>0&&app.clock>=app.nextBanterAt&&InputIdleSeconds()<90;
            // Not while focus mode has the user working.
            if(!due||app.mascots.size()<2||app.settings.chatModel.empty()||AnyoneTalking()||(app.focus.on&&!app.focus.resting))return;
            app.banterRequested=false;
            app.nextBanterAt=app.clock+(StartBanter()?BanterInterval():60);
            return;
        }
        Mascot& first=*b.first;
        Mascot& second=*b.second;
        for(Mascot* m:{&first,&second})
        {
            const bool coming=b.stage==Stage::Gathering&&m==&second&&(m->place==Place::Warping||m->place==Place::Jumping);
            if(m->chatInput.IsOpen()||m->dozing||(m->place!=Place::Ground&&!coming)){EndBanter(L"one of them is needed elsewhere");return;}
        }
        if(b.stage==Stage::Gathering)
        {
            if(app.clock-b.since>20){EndBanter(L"they could not get together");return;}
            auto settled=[](Mascot& c){
                const Activity a=c.model.CurrentActivity();
                return c.place==Place::Ground&&c.travel==Travel::None&&a!=Activity::Walk&&a!=Activity::Run;
            };
            if(!settled(first)||!settled(second))return;
            b.stage=Stage::Talking;
            b.speaker=&first;
            b.nextLineAt=app.clock+0.6;
            return;
        }
        // Walking off (the menu's walk) ends it too.
        for(Mascot* m:{&first,&second})
            if(const Activity a=m->model.CurrentActivity();a==Activity::Walk||a==Activity::Run){EndBanter(L"one of them walks off");return;}
        Mascot& speaker=*b.speaker;
        if(b.lineStarted)
        {
            if(speaker.banterLine||(speaker.chat&&speaker.chat->Busy())||speaker.speech.Speaking()||speaker.bubble.Talking())return;
            b.lineStarted=false;
            if(b.linesLeft<=0){EndBanter(L"they have finished");return;}
            b.speaker=&speaker==&first?&second:&first;
            b.nextLineAt=app.clock+0.7;
            return;
        }
        if(app.clock>=b.nextLineAt)SayBanterLine(speaker);
    }

    // ---- Updates -------------------------------------------------------------------------

    // Something of the app's own, said in her bubble (and voice) like a reply, without the LLM.
    // sound: a WAV file (16-bit PCM) to say it with, instead of her voice.
    void SayFixed(Mascot& m,const std::wstring& text,std::string sound)
    {
        m.externalWaitUntil=-1;
        m.fallbackLine.clear();
        if(m.chat)m.chat->Cancel();
        m.chatRequest=0;
        m.banterLine=false;
        m.commentLine=false;
        m.reply.clear();
        m.replyShown=0;
        m.speech.Reset();
        m.replyFeelingSet=false;
        if(m.voice)m.voice->CancelAll();
        m.bubble.Begin(m.character.name);
        if(sound.empty())Reveal(m,text);
        else
        {
            m.bubble.Append(text);
            m.replyShown=text.size();
            m.speech.Say(text,std::move(sound));
        }
        m.speech.Finish();
        m.bubble.Finish();
    }

    void OnUpdateAnswer(bool yes)
    {
        if(!app.asker||!app.update)return;
        Mascot& m=*app.asker;
        if(!yes)
        {
            Trace(L"%.1f update %s: declined",app.clock,app.update->version.c_str());
            SayFixed(m,T(L"わかった。また今度ね。",L"Okay. Maybe next time."));
            app.declinedVersion=app.update->version;
            app.update.reset();
            app.asker=nullptr;
            return;
        }
        Trace(L"%.1f update %s: downloading",app.clock,app.update->version.c_str());
        SayFixed(m,T(L"じゃあ、更新するね。終わったら、すぐに戻ってくるよ。",L"Then I'll update. I'll be right back when it's done."));
        app.updating=true;
        app.updater->Download(*app.update);
    }

    // A newer release, not yet answered: one of the characters free to talk tells the user and
    // asks whether to update now (in her own words when the LLM is set up), with はい／いいえ
    // under her. Not over someone talking, nor while the user is away.
    void MaybeAskUpdate()
    {
        if(!app.update||app.asker||app.updating||app.banter.stage!=App::Banter::Stage::None)return;
        if(AnyoneTalking()||InputIdleSeconds()>=90)return;
        std::vector<Mascot*> free;
        for(const auto& owned:app.mascots)if(FreeToTalk(*owned))free.push_back(owned.get());
        if(free.empty())return;
        Mascot& m=*free[std::min(free.size()-1,static_cast<size_t>(app.Random01()*free.size()))];
        app.asker=&m;
        const std::wstring& version=app.update->version;
        Trace(L"%.1f update %s: asking",app.clock,version.c_str());
        if(ChatReady(m,false))
            SpeakFirst(m,Fmt(T(L"このアプリ（MikuMikuDesktopPerch）の新しいバージョン{0}が出ました。話し相手にそのことを伝えて、いま更新するかどうかを聞いて",
                              L"A new version ({0}) of this app, MikuMikuDesktopPerch, is out. Tell the person you talk with, and ask whether to update now"),{version}));
        else SayFixed(m,Fmt(T(L"MikuMikuDesktopPerch の新しいバージョン（{0}）が出てるよ。いま更新する？",L"A new version of MikuMikuDesktopPerch ({0}) is out. Shall I update now?"),{version}));
        const RECT r=FrameRect(m);
        const POINT ground=GroundPointOnScreen(m);
        app.updateChoice.Open(m.hwnd,{(r.left+r.right)/2,ground.y-static_cast<LONG>(ModelHeightPixels(m)*0.12)},
                              T(L"はい（更新する）",L"Yes (update)"),T(L"いいえ",L"No"),OnUpdateAnswer);
    }

    // Now and then (shortly after start, then once a day) ask GitHub for a newer release.
    void MaybeCheckForUpdate()
    {
        if(!app.settings.updateCheck||app.diagnostic||app.updating||app.update||app.clock<app.nextUpdateCheck)return;
        app.nextUpdateCheck=app.clock+24*60*60;
        if(!app.updater)app.updater=std::make_unique<Updater>(app.hwnd);
        app.updater->Check();
    }

    // "Check now" in the settings: ask GitHub at once, even with UpdateCheck off, and ask
    // again about a version answered いいえ before.
    void CheckForUpdateNow()
    {
        if(app.updating)return;
        app.manualCheck=true;
        app.declinedVersion.clear();
        if(!app.updater)app.updater=std::make_unique<Updater>(app.hwnd);
        app.updater->Check();   // already asking: that answer comes back the same way
    }

    void OnUpdateChecked(Release* found,bool failed)
    {
        std::unique_ptr<Release> owned(found);
        Trace(L"%.1f update check: %s (this is %s)",app.clock,owned?owned->version.c_str():failed?L"failed":L"nothing newer",CurrentVersion().c_str());
        if(owned&&owned->version!=app.declinedVersion&&!app.updating)app.update=*owned;
        if(!std::exchange(app.manualCheck,false)||owned)return;
        // Asked from the settings: nothing newer (or no answer) is told in a message box over
        // them; a newer version is asked about by a character as usual.
        const std::wstring text=failed?T(L"新しいバージョンを確認できませんでした。インターネットへの接続を確かめてください。",
                                         L"Could not check for a new version. Please check the internet connection.")
                                      :Fmt(T(L"いまのバージョン（{0}）が最新です。",L"This version ({0}) is the latest."),{CurrentVersion()});
        LetClicksThrough();
        const HWND owner=SettingsWindowHandle()?SettingsWindowHandle():!app.mascots.empty()?app.mascots.front()->hwnd:app.hwnd;
        MessageBoxW(owner,text.c_str(),L"MikuMikuDesktopPerch",failed?MB_ICONWARNING:MB_ICONINFORMATION);
    }

    // After installing: restart once the one who asked has finished her line (a moment after
    // she goes quiet), or after 20 seconds at most.
    void MaybeRestartAfterUpdate()
    {
        if(app.installedAt<0)return;
        const Mascot* m=app.asker;
        const bool talking=m&&(m->speech.Active()||m->speech.Speaking());
        if(talking)app.quietSince=-1;
        else if(app.quietSince<0)app.quietSince=app.clock;
        if((app.quietSince>=0&&app.clock-app.quietSince>=0.8)||app.clock-app.installedAt>=20)
        {
            Trace(L"%.1f update: restarting",app.clock);
            app.installedAt=-1;
            app.restart=true;
            DestroyWindow(app.hwnd);
        }
    }

    // Back on the new exe after an update the app made: one of the characters says it is done
    // (in her own words when the LLM is set up), once she can.
    void MaybeTellUpdated()
    {
        if(app.updatedFrom.empty()||app.clock<3)return;
        Mascot* m=PickTeller(app.clock-3);
        if(!m)return;
        const std::wstring version=CurrentVersion();
        Trace(L"%.1f updated from %s to %s: telling",app.clock,app.updatedFrom.c_str(),version.c_str());
        const std::wstring line=Fmt(T(L"更新が終わったよ！いまはバージョン{0}だよ。",L"The update is done! This is version {0} now."),{version});
        if(ChatReady(*m,false))
            SpeakFirst(*m,Fmt(T(L"このアプリ（MikuMikuDesktopPerch）をバージョン{1}から{0}に更新して、いま起動し直したところです。話し相手に、更新が終わったことを伝えて",
                                L"This app, MikuMikuDesktopPerch, has just been updated from version {1} to {0} and started again. Tell the person you talk with that the update is done"),
                              {version,app.updatedFrom}),line);
        else SayFixed(*m,line);
        app.updatedFrom.clear();
    }

    // The new files are unpacked: put them in place and start again on the new exe.
    void OnUpdateDownloaded(std::wstring* error)
    {
        std::unique_ptr<std::wstring> owned(error);
        std::wstring problem=*owned;
        if(problem.empty())problem=Updater::Install();
        Trace(L"%.1f update: %s",app.clock,problem.empty()?L"installed":problem.c_str());
        if(problem.empty())
        {
            app.installedAt=app.clock;
            return;
        }
        if(app.asker)SayFixed(*app.asker,T(L"ごめんね、更新できなかったみたい……",L"Sorry, the update didn't work..."));
        ShowMessage(T(L"更新できませんでした。\n\n",L"Could not update.\n\n")+problem,MB_ICONWARNING);
        app.declinedVersion=app.update?app.update->version:std::wstring();
        app.update.reset();
        app.asker=nullptr;
        app.updating=false;
    }

    // ---- Timers, reminders and to-dos -----------------------------------------------------

    void SavePlanner()
    {
        if(!app.diagnostic)app.planner.Save();
        RefreshPlannerWindow();
    }

    std::wstring Quoted(const std::wstring& text){return English()?L"\""+text+L"\"":L"「"+text+L"」";}

    std::wstring Listing(const std::vector<std::wstring>& items,const wchar_t* japaneseSeparator=L"、")
    {
        std::wstring out;
        for(size_t i=0;i<items.size();++i){if(i)out+=English()?L", ":japaneseSeparator;out+=items[i];}
        return out;
    }

    // A reminder's time to go after a verb: "15時" (に added by the sentence) / "at 3:00 PM",
    // "tomorrow at 9:00 AM", "on Fri, Oct 30 at 6:00 PM".
    std::wstring AtTime(std::int64_t at,std::int64_t now,int days)
    {
        const std::wstring when=TimeText(at,now,days);
        if(!English())return when;
        if(!when.empty()&&std::iswdigit(when[0]))return L"at "+when;
        if(when.find(L", ")!=std::wstring::npos)return L"on "+when;
        return when;
    }

    // A calendar event as she says it: 10時から「打ち合わせ」, 明日の10時から…, 終日「誕生日」 /
    // "meeting" at 10:00 AM, "birthday" (all day).
    std::wstring EventLabel(const CalendarEvent& e,std::int64_t now)
    {
        const bool today=e.start<DayEnd(now);
        if(e.allDay)
            return English()?Quoted(e.title)+(today?L" (all day)":L" (all day, "+DayText(DateOf(e.start),now)+L")")
                            :(today?std::wstring():DayText(DateOf(e.start),now)+L"、")+L"終日"+Quoted(e.title);
        return English()?Quoted(e.title)+L" "+AtTime(e.start,now,false):TimeText(e.start,now)+L"から"+Quoted(e.title);
    }

    // The calendar's events not yet over, starting before until.
    std::vector<std::wstring> EventLabels(std::int64_t now,std::int64_t until,size_t most)
    {
        std::vector<std::wstring> labels;
        for(const CalendarEvent& e:app.events)
            if(e.end>now&&e.start<until&&labels.size()<most)labels.push_back(EventLabel(e,now));
        return labels;
    }

    // The to-dos, those due soonest first (then the rest in the order they came).
    std::vector<const TodoItem*> TodosBySoonest()
    {
        std::vector<const TodoItem*> items;
        for(const auto& t:app.planner.Todos())items.push_back(&t);
        std::stable_sort(items.begin(),items.end(),[](const TodoItem* a,const TodoItem* b){
            if(a->due.empty()!=b->due.empty())return b->due.empty();
            return a->due<b->due;});
        return items;
    }

    // A to-do item as she says it: 「レポート」（金曜まで） / "report" (due Fri, Oct 30).
    std::wstring TodoLabel(const TodoItem& t,std::int64_t now)
    {
        std::wstring label=Quoted(t.text);
        if(t.due.empty())return label;
        if(t.due<DateOf(now))return label+T(L"（期限切れ）",L" (overdue)");
        return label+Fmt(T(L"（{0}まで）",L" (due {0})"),{DayText(t.due,now)});
    }

    // The to-dos due by tomorrow (or overdue) not yet told about today.
    std::vector<const TodoItem*> DeadlinesToTell(std::int64_t now)
    {
        const std::wstring today=DateOf(now),tomorrow=DateOf(DayEnd(now)+3600);
        std::vector<const TodoItem*> items;
        for(const TodoItem* t:TodosBySoonest())
            if(!t->due.empty()&&t->due<=tomorrow&&t->told!=today)items.push_back(t);
        return items;
    }

    void MarkDeadlinesTold(std::int64_t now)
    {
        const std::wstring today=DateOf(now);
        std::vector<int> ids;
        for(const TodoItem* t:DeadlinesToTell(now))ids.push_back(t->id);
        for(const int id:ids)app.planner.SetTodoTold(id,today);
        if(!ids.empty())SavePlanner();
    }

    // Today's reminders (timers aside) and the to-dos, as she says them and as facts for the
    // LLM. False when there are none.
    bool TodaySummary(std::wstring& line,std::wstring& facts)
    {
        const std::int64_t now=Now(),end=DayEnd(now);
        std::vector<std::wstring> reminders,todos;
        for(const Alarm& a:app.planner.Alarms())
        {
            if(a.timerSeconds>0||a.due>=end||reminders.size()>=6)continue;
            const std::wstring when=TimeText(a.due,now);
            if(English())reminders.push_back((a.text.empty()?std::wstring(L"a reminder"):Quoted(a.text))+L" at "+when);
            else reminders.push_back(when+L"に"+(a.text.empty()?std::wstring(L"お知らせ"):Quoted(a.text)));
        }
        const auto items=TodosBySoonest();
        for(size_t i=0;i<items.size()&&i<5;++i)todos.push_back(TodoLabel(*items[i],now));
        if(items.size()>5)todos.push_back(Fmt(T(L"ほか{0}件",L"and {0} more"),{std::to_wstring(items.size()-5)}));
        const std::vector<std::wstring> calendar=EventLabels(now,end,6);
        if(reminders.empty()&&todos.empty()&&calendar.empty())return false;
        line.clear();
        facts.clear();
        if(!calendar.empty())
        {
            line+=Fmt(T(L"カレンダーには、{0}があるよ。",L"On your calendar today: {0}."),{Listing(calendar)});
            facts+=Fmt(T(L"今日のカレンダーの予定：{0}。",L"Today's calendar: {0}. "),{Listing(calendar)});
        }
        if(!reminders.empty())
        {
            line+=(line.empty()?L"":(English()?L" ":L""))+Fmt(T(L"今日は、{0}があるよ。",L"Today you have {0}."),{Listing(reminders)});
            facts+=Fmt(T(L"今日のリマインダー：{0}。",L"Today's reminders: {0}. "),{Listing(reminders)});
        }
        if(!todos.empty())
        {
            const std::wstring count=std::to_wstring(items.size());
            line+=(line.empty()?L"":(English()?L" ":L""))+Fmt(T(L"やることは{0}件、{1}だよ。",L"You have {0} to-dos: {1}."),{count,Listing(todos)});
            facts+=Fmt(T(L"やることリスト（{0}件）：{1}。",L"To-do list ({0}): {1}."),{count,Listing(todos)});
        }
        return true;
    }

    // Focus mode, as she says where it stands: "集中モードの作業中、あと12分".
    std::wstring FocusState()
    {
        const auto& f=app.focus;
        const std::int64_t left=std::max<std::int64_t>(60,(f.phaseEnd-Now()+59)/60*60);
        return Fmt(f.resting?T(L"集中モードの休憩中、あと{0}",L"focus mode break, {0} left"):T(L"集中モードの作業中、あと{0}",L"focus mode work, {0} left"),
                   {DurationText(static_cast<int>(left))});
    }

    // Do what the user asked (said: their words; empty for the menu's quick timers). She says
    // what was done, in her own words when the LLM is there (the facts go to it in brackets);
    // lists are read out as they are.
    void DoPlan(Mascot& m,const PlanRequest& r,const std::wstring& said)
    {
        using Kind=PlanRequest::Kind;
        const std::int64_t now=Now();
        std::wstring line,news;
        bool own=true;
        switch(r.kind)
        {
        case Kind::Timer:
        case Kind::Remind:
        {
            Alarm a;
            a.due=r.due;
            a.timerSeconds=r.kind==Kind::Timer?r.seconds:0;
            a.days=r.days;
            a.text=r.text;
            if(!app.planner.AddAlarm(a)){line=T(L"ごめんね、もうこれ以上は覚えきれないよ。",L"Sorry, I can't keep track of any more.");own=false;break;}
            const std::wstring what=r.text.empty()?std::wstring():Quoted(r.text);
            if(r.kind==Kind::Timer)
            {
                const std::wstring length=DurationText(r.seconds);
                line=what.empty()?Fmt(T(L"{0}たったら知らせるね。",L"Okay, I'll let you know in {0}."),{length})
                                 :Fmt(T(L"{0}たったら、{1}って知らせるね。",L"Okay, in {0} I'll remind you: {1}."),{length,what});
                news=Fmt(T(L"頼まれて、{0}のタイマーをセットしました",L"You were asked to, and set a {0} timer"),{length});
            }
            else
            {
                const std::wstring when=AtTime(r.due,now,r.days);
                line=what.empty()?Fmt(T(L"{0}になったら知らせるね。",L"Okay, I'll let you know {0}."),{when})
                                 :Fmt(T(L"{0}に、{1}って知らせるね。",L"Okay, I'll remind you {0}: {1}."),{when,what});
                news=Fmt(T(L"頼まれて、{0}に知らせるリマインダーをセットしました",L"You were asked to, and set a reminder for {0}"),{when});
            }
            if(!what.empty())news+=Fmt(T(L"（知らせる内容：{0}）",L" (about: {0})"),{what});
            break;
        }
        case Kind::TodoAdd:
        {
            if(!app.planner.AddTodo(r.text,TodayDate(),r.deadline)){line=T(L"ごめんね、やることがいっぱいで、もう入らないよ。",L"Sorry, the to-do list is full.");own=false;break;}
            const std::wstring count=std::to_wstring(app.planner.Todos().size());
            if(r.deadline.empty())
            {
                line=Fmt(T(L"{0}を、やることに入れておいたよ（いま{1}件）。",L"Added {0} to your to-do list ({1} in all)."),{Quoted(r.text),count});
                news=Fmt(T(L"頼まれて、やることリストに{0}を追加しました（全部で{1}件）",L"You were asked to, and added {0} to the to-do list ({1} in all)"),{Quoted(r.text),count});
            }
            else
            {
                const std::wstring day=DayText(r.deadline,now);
                line=Fmt(T(L"{0}を、{1}までのやることに入れておいたよ。近くなったら知らせるね（いま{2}件）。",L"Added {0} to your to-do list, due {1}. I'll remind you when it's close ({2} in all)."),{Quoted(r.text),day,count});
                news=Fmt(T(L"頼まれて、やることリストに{0}を、期限{1}で追加しました（全部で{2}件）。期限の前日と当日に知らせます",
                           L"You were asked to, and added {0} to the to-do list, due {1} ({2} in all). You will remind them the day before and on the day"),{Quoted(r.text),day,count});
            }
            break;
        }
        case Kind::TodoDone:
        {
            const int id=app.planner.FindTodo(r.text);
            const auto& todos=app.planner.Todos();
            const auto item=std::find_if(todos.begin(),todos.end(),[id](const TodoItem& t){return t.id==id;});
            if(item==todos.end()){line=Fmt(T(L"やることに{0}は見つからなかったよ。",L"I couldn't find {0} on your to-do list."),{Quoted(r.text)});own=false;break;}
            const std::wstring text=item->text;
            app.planner.RemoveTodo(id);
            for(const auto& owned:app.mascots)AddBond(*owned,BondAction::Todo);
            line=Fmt(T(L"{0}、済みにしたよ。おつかれさま！",L"Checked off {0}. Nice work!"),{Quoted(text)});
            news=Fmt(T(L"話し相手がやることリストの{0}を済ませたので、リストから外しました",L"They finished {0} on their to-do list, so you took it off the list"),{Quoted(text)});
            break;
        }
        case Kind::TodoList:
        {
            own=false;
            const auto todos=TodosBySoonest();
            if(todos.empty()){line=T(L"いま、やることは入ってないよ。",L"Your to-do list is empty.");break;}
            std::vector<std::wstring> items;
            for(size_t i=0;i<todos.size()&&i<10;++i)items.push_back(TodoLabel(*todos[i],now));
            if(todos.size()>10)items.push_back(Fmt(T(L"ほか{0}件",L"and {0} more"),{std::to_wstring(todos.size()-10)}));
            line=Fmt(T(L"やることは{0}件。{1}だよ。",L"You have {0} to-dos: {1}."),{std::to_wstring(todos.size()),Listing(items)});
            break;
        }
        case Kind::AlarmList:
        {
            own=false;
            const auto& alarms=app.planner.Alarms();
            const std::vector<std::wstring> calendar=EventLabels(now,DayEnd(DayEnd(now)+3600),6);
            const std::wstring onCalendar=calendar.empty()?std::wstring():Fmt(T(L"カレンダーには、{0}があるよ。",L"On your calendar: {0}."),{Listing(calendar)});
            if(alarms.empty())
            {
                line=onCalendar.empty()?T(L"いまセットしているタイマーやリマインダーはないよ。",L"No timers or reminders are set."):onCalendar;
                if(app.focus.on)line=FocusState()+T(L"。",L". ")+line;
                break;
            }
            std::vector<std::wstring> items;
            for(size_t i=0;i<alarms.size()&&i<6;++i)
            {
                const Alarm& a=alarms[i];
                const std::wstring what=a.text.empty()?std::wstring():(English()?L" ":L"の")+Quoted(a.text);
                if(a.timerSeconds>0)
                {
                    const std::int64_t left=std::max<std::int64_t>(1,a.due-now);
                    const int shown=static_cast<int>(left>=60?(left+59)/60*60:left);
                    items.push_back(Fmt(T(L"{0}のタイマー{1}（あと{2}）",L"a {0} timer{1} ({2} left)"),{DurationText(a.timerSeconds),what,DurationText(shown)}));
                }
                else items.push_back(Fmt(T(L"{0}{1}",L"{0}{1}"),{TimeText(a.due,now,a.days),what}));
            }
            if(alarms.size()>6)items.push_back(Fmt(T(L"ほか{0}件",L"and {0} more"),{std::to_wstring(alarms.size()-6)}));
            line=Fmt(T(L"セットしているのは、{0}だよ。",L"Set: {0}."),{Listing(items,L"、")});
            if(!onCalendar.empty())line+=(English()?L" ":L"")+onCalendar;
            if(app.focus.on)line=FocusState()+T(L"。",L". ")+line;
            break;
        }
        case Kind::Today:
        {
            own=false;
            std::wstring facts;
            if(!TodaySummary(line,facts))line=T(L"今日は、リマインダーもやることも入ってないよ。",L"Nothing for today: no reminders and no to-dos.");
            MarkDeadlinesTold(now);
            if(app.focus.on)line=FocusState()+T(L"。",L". ")+line;
            break;
        }
        case Kind::FocusStart:
        {
            auto& f=app.focus;
            if(f.on){line=Fmt(T(L"もう集中モード中だよ（{0}）。",L"Focus mode is already on ({0})."),{FocusState()});own=false;break;}
            f={true,false,now+app.settings.focusMinutes*60,0};
            const std::wstring work=std::to_wstring(app.settings.focusMinutes),rest=std::to_wstring(app.settings.focusBreakMinutes);
            line=Fmt(T(L"集中モード、始めるね。{0}分たったら声をかけるよ。がんばって！",L"Focus mode on. I'll tell you when {0} minutes are up. You can do it!"),{work});
            news=Fmt(T(L"頼まれて、集中モード（{0}分の作業と{1}分の休憩をくり返す）を始めました。作業の間は話しかけません",
                       L"You were asked to, and started focus mode ({0} minutes of work and {1} of break, in turn). You will not chat during work"),{work,rest});
            break;
        }
        case Kind::FocusStop:
        {
            auto& f=app.focus;
            if(!f.on){line=T(L"いまは集中モードじゃないよ。",L"Focus mode isn't on.");own=false;break;}
            const int rounds=f.rounds;
            f=App::Focus{};
            app.activeSince=-1;   // its breaks were rests: the count of time at the computer starts again
            line=rounds>0?Fmt(T(L"集中モード、おしまい。{0}回がんばったね。おつかれさま！",L"Focus mode off. {0} rounds done. Nice work!"),{std::to_wstring(rounds)})
                         :T(L"集中モード、おしまい。おつかれさま！",L"Focus mode off. Nice work!");
            news=Fmt(T(L"頼まれて、集中モードを終えました（作業{0}回）",L"You were asked to, and ended focus mode ({0} rounds of work)"),{std::to_wstring(rounds)});
            break;
        }
        case Kind::CancelTimers:
        {
            const int stopped=app.planner.RemoveTimers();
            const bool ringing=app.alarmChoice.IsOpen();
            if(ringing){app.alarmChoice.Close();app.told.clear();app.alarmTeller=nullptr;}
            line=stopped?T(L"タイマーを止めたよ。",L"I stopped the timer."):ringing?T(L"わかった、止めたよ。",L"Okay, stopped."):T(L"動いているタイマーはないよ。",L"There's no timer running.");
            news=T(L"頼まれて、タイマーを止めました",L"You were asked to, and stopped the timer");
            own=stopped>0;
            break;
        }
        case Kind::None:
            return;
        }
        SavePlanner();
        Trace(L"%.1f plan: %d %s",app.clock,static_cast<int>(r.kind),line.c_str());
        if(said.empty()||!own||!ChatReady(m,false)){SayFixed(m,line);return;}
        m.fallbackLine=line;
        m.conversation.push_back({L"user",said+L"\n"+(English()?L"(":L"（")+news+
                                  T(L"。引き受けたことを、あなたの言葉で短く伝えてください）",L". Tell them so, briefly, in your own words.)")});
        StartReply(m,said);
    }

    // A timer, reminder or to-do request in what the user said: read without the LLM, or,
    // when the words might be one put another way, by the LLM first (the bubble's dots run
    // meanwhile). False: just talk.
    // "なかよし度は？": she tells how close they are (in her own words when the LLM is there).
    bool AnswerBondQuestion(Mascot& m,const std::wstring& said)
    {
        if(!app.settings.bond)return false;
        std::wstring lower=said;
        std::transform(lower.begin(),lower.end(),lower.begin(),[](wchar_t c){return static_cast<wchar_t>(std::towlower(c));});
        static constexpr const wchar_t* Words[]={L"なかよし度",L"仲良し度",L"仲よし度",L"親密度",L"好感度",L"closeness",L"bond level",L"friendship level",L"how close are we"};
        if(std::none_of(std::begin(Words),std::end(Words),[&](const wchar_t* w){return lower.find(w)!=std::wstring::npos;}))return false;
        const std::wstring points=std::to_wstring(m.bond.Points()),days=std::to_wstring(m.bond.DaysTogether()),stage=BondStageName(m);
        const std::wstring line=Fmt(T(L"なかよし度は{0}、「{1}」だよ。一緒に過ごした日は{2}日！",L"Our closeness is {0}: \"{1}\". We've spent {2} days together!"),{points,stage,days});
        const std::wstring facts=Fmt(T(L"なかよし度を聞かれました。いまのなかよし度は{0}、仲は「{1}」、一緒に過ごした日は{2}日です",
                                       L"You were asked how close you two are. The closeness is {0}, you are \"{1}\", and you have spent {2} days together"),{points,stage,days});
        Trace(L"%.1f bond: asked (%s)",app.clock,points.c_str());
        if(!ChatReady(m,false)){SayFixed(m,line);return true;}
        m.fallbackLine=line;
        m.conversation.push_back({L"user",said+L"\n"+(English()?L"(":L"（")+facts+
                                  T(L"。そのことを、あなたの言葉で短く伝えてください）",L". Tell them so, briefly, in your own words.)")});
        StartReply(m,said);
        return true;
    }

    bool HandlePlan(Mascot& m,const std::wstring& said)
    {
        if(AnswerBondQuestion(m,said))return true;
        PlanRequest r=ReadPlanRequest(said,Now());
        if(r.kind==PlanRequest::Kind::TodoDone&&!r.sure&&!app.planner.FindTodo(r.text))r.kind=PlanRequest::Kind::None;
        if(r.kind!=PlanRequest::Kind::None){DoPlan(m,r,said);return true;}
        if(!MightBePlanRequest(said)||!ChatReady(m,false))return false;
        if(!m.planChat)m.planChat=std::make_unique<LocalChat>(m.hwnd);
        if(m.chat)m.chat->Cancel();
        m.chatRequest=0;
        m.speech.Reset();
        if(m.voice)m.voice->CancelAll();
        m.planSaid=said;
        m.planReply.clear();
        m.planRequest=m.planChat->Start(app.settings.chatEndpoint,app.settings.chatModel,{
            {L"system",T(L"あなたは依頼を命令に直す係です。指示された形だけで答えます。",L"You turn requests into commands. You answer only in the form asked.")},
            {L"user",PlanCommandPrompt(said,Now())}});
        m.bubble.Begin(m.character.name);
        Trace(L"%.1f plan: asking the LLM (request %d)",app.clock,m.planRequest);
        return true;
    }

    void OnPlanDone(Mascot& m,const std::wstring& error)
    {
        const std::wstring said=std::exchange(m.planSaid,{});
        const PlanRequest r=error.empty()?ReadPlanCommand(CleanReply(m.planReply+L"\n"),Now()):PlanRequest{};
        Trace(L"%.1f plan: the LLM says %s",app.clock,error.empty()?m.planReply.c_str():error.c_str());
        if(r.kind!=PlanRequest::Kind::None){DoPlan(m,r,said);return;}
        if(!ChatReady(m,true))return;
        m.conversation.push_back({L"user",said});
        StartReply(m,said);
    }

    void OnAlarmAnswer(bool gotIt)
    {
        Mascot* m=std::exchange(app.alarmTeller,nullptr);
        const std::vector<Alarm> told=std::exchange(app.told,{});
        const App::Notice event=std::exchange(app.askedEvent,{});
        if(gotIt||!m)return;
        if(!event.eventTitle.empty())
        {
            app.snoozedEvents.push_back({app.clock+5*60,event.eventTitle,event.eventStart});
            SayFixed(*m,T(L"じゃあ、5分後にもう一度言うね。",L"Okay, I'll tell you again in 5 minutes."));
            return;
        }
        // Again in five minutes: each comes back as a reminder at that time.
        for(Alarm a:told)
        {
            a.due=Now()+5*60;
            a.days=0;
            a.timerSeconds=0;
            app.planner.AddAlarm(a);
        }
        SavePlanner();
        SayFixed(*m,T(L"じゃあ、5分後にもう一度言うね。",L"Okay, I'll tell you again in 5 minutes."));
    }

    // Who tells what has come due: a character free to talk, or, after a few seconds of
    // waiting (waited), one busy too (she cuts in). Null for nobody yet.
    Mascot* PickTeller(double waited,const std::wstring& model)
    {
        if(waited<8&&AnyoneTalking())return nullptr;   // not over someone else at first
        std::vector<Mascot*> free;
        for(const auto& owned:app.mascots)
        {
            Mascot& c=*owned;
            if(!model.empty()&&c.modelPath!=model)continue;
            if(c.inDungeon||c.inMahjong||c.inAirHockey||c.inTableTennis||c.inBowling||c.inHanafuda||c.inOthello||c.inGomoku||c.inShogi||c.inHexWar||c.inBlackjack||c.inOldMaid||c.inPoker||c.inGinRummy||c.inBlockTower||c.inPageOne||c.inChess||c.inSolitaire||c.inForts||c.inRuins||c.inGolf)continue;
            if((&c==app.asker||&c==app.alarmTeller)&&waited<30)continue;
            const bool busy=(c.chat&&c.chat->Busy())||c.bubble.Talking()||c.speech.Speaking()||(c.planChat&&c.planChat->Busy());
            if(waited>=30||(waited>=8&&c.place==Place::Ground)||(FreeToTalk(c)&&!busy))free.push_back(&c);
        }
        if(free.empty())return nullptr;
        return free[std::min(free.size()-1,static_cast<size_t>(app.Random01()*free.size()))];
    }

    // It is time: she says so (in her own words when the LLM is there), with a chime, and
    // わかった／5分後に under her until answered.
    void TellAlarms(Mascot& m,std::vector<Alarm> alarms)
    {
        const std::int64_t now=Now();
        std::vector<std::wstring> lines,facts;
        for(const Alarm& a:alarms)
        {
            const std::wstring clock=TimeText(a.due,a.due);
            const std::wstring what=a.text.empty()?std::wstring():Quoted(a.text);
            if(now-a.due>120)
            {
                lines.push_back(what.empty()?Fmt(T(L"{0}の時間、過ぎちゃってたよ。",L"It's past {0}, the time you asked me about."),{clock})
                                            :Fmt(T(L"{0}の{1}、時間を過ぎちゃってたよ。",L"It's past {0}: {1}."),{clock,what}));
                facts.push_back(Fmt(T(L"頼まれていた{0}の知らせの時間を、アプリが起動していなかったので過ぎてしまいました",L"The {0} reminder you were asked for went by while the app was not running"),{clock}));
            }
            else if(a.timerSeconds>0)
            {
                const std::wstring length=DurationText(a.timerSeconds);
                lines.push_back(what.empty()?Fmt(T(L"{0}たったよ！時間だよ。",L"Time's up! It's been {0}."),{length})
                                            :Fmt(T(L"時間だよ！{1}（{0}たったよ）",L"Time's up! {1} ({0} have passed)."),{length,what}));
                facts.push_back(Fmt(T(L"頼まれていた{0}のタイマーの時間になりました",L"The {0} timer you were asked to set is up"),{length}));
            }
            else
            {
                lines.push_back(what.empty()?Fmt(T(L"{0}になったよ！",L"It's {0}!"),{clock})
                                            :Fmt(T(L"{0}だよ。{1}の時間だよ！",L"It's {0}. Time for {1}!"),{clock,what}));
                facts.push_back(Fmt(T(L"頼まれていた{0}になりました",L"It is {0}, the time you were asked to tell them"),{clock}));
            }
            if(!what.empty())facts.back()+=Fmt(T(L"（知らせる内容：{0}）",L" (about: {0})"),{what});
        }
        std::wstring line;
        for(const auto& each:lines)line+=(line.empty()||!English()?L"":L" ")+each;
        Trace(L"%.1f alarm: %s",app.clock,line.c_str());
        if(m.dozing){m.dozing=false;m.model.SetDozing(false);}
        if(ChatReady(m,false))
            SpeakFirst(m,Listing(facts,L"。")+T(L"。そのことを、あなたの言葉で知らせて",L". Tell them so, in your own words"),line);
        else SayFixed(m,line);
        PlaySoundW(L"SystemNotification",nullptr,SND_ALIAS|SND_ASYNC|SND_NODEFAULT);
        app.alarmChoice.Close();
        app.askedEvent={};
        app.told=std::move(alarms);
        app.alarmTeller=&m;
        const RECT r=FrameRect(m);
        const POINT ground=GroundPointOnScreen(m);
        app.alarmChoice.Open(m.hwnd,{(r.left+r.right)/2,ground.y-static_cast<LONG>(ModelHeightPixels(m)*0.12)},
                             T(L"わかった",L"Got it"),T(L"5分後にもう一度",L"Again in 5 min"),OnAlarmAnswer);
    }

    // Once a second: what has come due is told by a character free to talk; one busy is
    // interrupted after a few seconds of waiting (a talk between two ends at once).
    void UpdatePlanner()
    {
        if(app.diagnostic||app.mascots.empty())return;
        if(app.clock>=app.nextPlannerCheck)
        {
            app.nextPlannerCheck=app.clock+1;
            std::vector<Alarm> due=app.planner.TakeDue(Now());
            if(!due.empty())
            {
                app.ringing.insert(app.ringing.end(),due.begin(),due.end());
                if(app.ringingSince<0)app.ringingSince=app.clock;
                SavePlanner();
            }
        }
        if(!app.notices.empty()&&app.noticesSince<0)app.noticesSince=app.clock;
        // Just started: let the characters come on first.
        if(app.updating||app.clock<5)return;
        if(!app.ringing.empty())
        {
            if(app.banter.stage!=App::Banter::Stage::None)EndBanter(L"an alarm");
            if(Mascot* m=PickTeller(app.clock-app.ringingSince))
            {
                TellAlarms(*m,std::exchange(app.ringing,{}));
                app.ringingSince=-1;
            }
            return;
        }
        if(!app.notices.empty())
        {
            if(app.banter.stage!=App::Banter::Stage::None)EndBanter(L"a notice");
            const std::wstring& only=app.notices.front().model;
            if(!only.empty()&&std::none_of(app.mascots.begin(),app.mascots.end(),[&](const auto& c){return c->modelPath==only;}))
            {
                app.notices.erase(app.notices.begin());   // she has been taken off the desktop
                app.noticesSince=app.notices.empty()?-1:app.clock;
                return;
            }
            if(Mascot* m=PickTeller(app.clock-app.noticesSince,only))
            {
                const App::Notice notice=app.notices.front();
                app.notices.erase(app.notices.begin());
                app.noticesSince=app.notices.empty()?-1:app.clock;
                Trace(L"%.1f notice: %s",app.clock,notice.line.c_str());
                if(!notice.album.empty()){m->albumLabel=notice.album;m->albumSince=app.clock;}
                if(m->dozing){m->dozing=false;m->model.SetDozing(false);}
                if(ChatReady(*m,false))SpeakFirst(*m,notice.facts+T(L"。そのことを、あなたの言葉で伝えて",L". Tell them so, in your own words"),notice.line);
                else SayFixed(*m,notice.line);
                PlaySoundW(L"SystemNotification",nullptr,SND_ALIAS|SND_ASYNC|SND_NODEFAULT);
                // A calendar event: わかった／5分後に under her, as for an alarm.
                if(!notice.eventTitle.empty()&&!app.alarmChoice.IsOpen())
                {
                    app.told.clear();
                    app.askedEvent=notice;
                    app.alarmTeller=m;
                    const RECT r=FrameRect(*m);
                    const POINT ground=GroundPointOnScreen(*m);
                    app.alarmChoice.Open(m->hwnd,{(r.left+r.right)/2,ground.y-static_cast<LONG>(ModelHeightPixels(*m)*0.12)},
                                         T(L"わかった",L"Got it"),T(L"5分後にもう一度",L"Again in 5 min"),OnAlarmAnswer);
                }
            }
        }
    }

    // Focus mode's turns: when a work ends, a break is suggested (every fourth one three times
    // as long), and when the break ends, the next work starts. Away for a quarter of an hour
    // in the middle of a work, it ends by itself.
    void UpdateFocus()
    {
        auto& f=app.focus;
        if(!f.on||app.diagnostic)return;
        if(!f.resting&&InputIdleSeconds()>=15*60)
        {
            Trace(L"%.1f focus: ended (the user is away)",app.clock);
            f=App::Focus{};
            app.activeSince=-1;
            return;
        }
        const std::int64_t now=Now();
        if(now<f.phaseEnd)return;
        const std::wstring work=std::to_wstring(app.settings.focusMinutes);
        if(!f.resting)
        {
            ++f.rounds;
            for(const auto& owned:app.mascots)AddBond(*owned,BondAction::Focus);
            const bool longBreak=f.rounds%4==0;
            const int minutes=app.settings.focusBreakMinutes*(longBreak?3:1);
            f.resting=true;
            f.phaseEnd=now+minutes*60;
            const std::wstring rest=std::to_wstring(minutes),rounds=std::to_wstring(f.rounds);
            app.notices.push_back({
                longBreak?Fmt(T(L"{0}回がんばったね！{1}分、ゆっくり休憩しよう。",L"That's {0} rounds! Take a good {1}-minute break."),{rounds,rest})
                         :Fmt(T(L"{0}分たったよ。{1}分休憩しよう！",L"{0} minutes are up. Time for a {1}-minute break!"),{work,rest}),
                Fmt(T(L"集中モードで、{0}分の作業が終わりました（{1}回目）。{2}分の休憩をすすめて",L"In focus mode, {0} minutes of work are done (round {1}). Suggest a {2}-minute break"),{work,rounds,rest})});
        }
        else
        {
            f.resting=false;
            f.phaseEnd=now+app.settings.focusMinutes*60;
            app.notices.push_back({
                Fmt(T(L"休憩おわり！また{0}分がんばろう。",L"Break's over! Another {0} minutes, let's go."),{work}),
                Fmt(T(L"集中モードの休憩が終わりました。次の{0}分の作業を始めるよう、はげまして",L"The focus mode break is over. Cheer them on to start the next {0} minutes of work"),{work})});
        }
    }

    // docs/Bond.md: time at the computer with them there counts for each character, and now
    // and then (one thing a day each) one talks about a day or a stage reached together.
    void UpdateBond(double dt)
    {
        if(!app.settings.bond||app.diagnostic)return;
        if(InputIdleSeconds()>=90)return;
        for(const auto& owned:app.mascots)
            if(owned->bond.AddPresence(dt))
            {
                owned->bond.Save();
                Trace(L"%.1f bond: a day together (%d, %s)",app.clock,owned->bond.DaysTogether(),owned->modelPath.c_str());
            }
        if(app.clock<60||!app.notices.empty()||AnyoneTalking()||(app.focus.on&&!app.focus.resting)||app.banter.stage!=App::Banter::Stage::None)return;
        for(const auto& owned:app.mascots)
        {
            Mascot& m=*owned;
            const std::wstring key=m.bond.DueCelebration();
            if(key.empty())continue;
            const size_t digits=key.find_first_of(L"0123456789");
            const std::wstring kind=key.substr(0,digits),n=key.substr(digits);
            std::wstring line,facts,album;
            if(kind==L"year")
            {
                album=Fmt(T(L"出会って{0}年",L"{0} year(s) together"),{n});
                line=Fmt(T(L"今日で、出会ってから{0}年だね。これからもよろしくね！",L"Today it's {0} year(s) since we met. Here's to many more!"),{n});
                facts=Fmt(T(L"今日は、話し相手と初めて会ってからちょうど{0}年の記念日です",L"Today is exactly {0} year(s) since you first met the person you talk with"),{n});
            }
            else if(kind==L"days")
            {
                album=Fmt(T(L"一緒に{0}日",L"{0} days together"),{n});
                line=Fmt(T(L"一緒に過ごした日が、今日で{0}日になったよ。いつもありがとう！",L"We've now spent {0} days together. Thanks for always being here!"),{n});
                facts=Fmt(T(L"話し相手と一緒に過ごした日（アプリを起動してパソコンを使った日）が、今日で{0}日になりました",
                            L"The days you have spent with the person you talk with (days they used the computer with you there) reached {0} today"),{n});
            }
            else if(kind==L"stage")
            {
                static constexpr const wchar_t* Lines[][2]={{L"",L""},
                    {L"だいぶ慣れてきたかも。これからよろしくね。",L"I think I'm getting used to you. Let's keep this up."},
                    {L"なんだか、すっかり仲良くなれた気がする！",L"I feel like we've really become friends!"},
                    {L"一緒にいると楽しいな。これからもいっぱい話そうね。",L"It's fun being with you. Let's keep talking lots."},
                    {L"もう、相棒って呼んでもいいよね？いつもありがとう。",L"I can call you my partner now, right? Thanks for everything."}};
                const int s=std::clamp(std::stoi(n),1,Bond::Stages-1);
                line=English()?Lines[s][1]:Lines[s][0];
                album=English()?L"became "+std::wstring(BondStages[s].englishName):L"「"+std::wstring(BondStages[s].name)+L"」になった";
                facts=Fmt(T(L"話し相手との仲が深まって、「{0}」になりました（{1}）。そう感じていることを",L"You and the person you talk with have grown closer: you are now \"{0}\" ({1}). Say that you feel so"),
                          {BondStageName(m),English()?BondStages[s].englishTone:BondStages[s].tone});
            }
            else
            {
                album=Fmt(T(L"なかよし度{0}",L"closeness {0}"),{n});
                line=Fmt(T(L"なかよし度が{0}を超えたよ！",L"Our closeness just passed {0}!"),{n});
                facts=Fmt(T(L"話し相手とのなかよし度が{0}を超えました",L"Your closeness with the person you talk with has passed {0}"),{n});
            }
            app.notices.push_back({line,facts,m.modelPath,album});
            m.bond.Told(key);
            m.bond.Save();
            Trace(L"%.1f bond: tell %s (%s)",app.clock,key.c_str(),m.modelPath.c_str());
            return;
        }
    }

    // docs/Album.md: a picture of one character (or all of them) with their bubbles, made from
    // what was drawn (the frames read back, the bubbles' bitmaps), never from the screen.
    bool TakeAlbumShot(Mascot* only,bool automatic,const std::wstring& label)
    {
        if(app.paused||app.diagnostic)return false;
        AlbumShot shot;
        shot.automatic=automatic;
        shot.label=label;
        for(const auto& owned:app.mascots)
        {
            Mascot& m=*owned;
            if((only&&only!=&m)||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)continue;
            AlbumLayer character;
            UINT width=0,height=0;
            if(!m.renderer.ReadLastFrame(character.pixels,width,height))continue;
            const RECT r=FrameRect(m);
            character.rect={r.left,r.top,r.left+static_cast<LONG>(width),r.top+static_cast<LONG>(height)};
            shot.characters.push_back(std::move(character));
            if(AlbumLayer bubble;m.bubble.Picture(bubble.pixels,bubble.rect))
            {
                shot.bubbles.push_back(std::move(bubble));
                if(!m.bubble.Text().empty())shot.words.push_back({m.character.name,m.bubble.Text()});
            }
        }
        if(shot.characters.empty())return false;
        std::wstring error;
        const std::wstring file=SaveAlbumShot(shot,error);
        Trace(L"%.1f album: %s",app.clock,file.empty()?error.c_str():file.c_str());
        return !file.empty();
    }

    // Taken by hand (the menu, the hot key): everyone, with a shutter if it is on, and those
    // standing about make a peace sign after.
    void TakeManualShot()
    {
        if(app.clock-app.lastShotAt<1.0||app.paused)return;
        app.lastShotAt=app.clock;
        if(app.settings.shutterSound)PlayShutter();
        if(!TakeAlbumShot(nullptr,false,{}))return;
        for(const auto& owned:app.mascots)
            if(owned->place==Place::Ground&&owned->travel==Travel::None&&owned->model.CurrentActivity()==Activity::Idle&&!owned->speech.Speaking())
                owned->model.Emote(L"peace");
    }

    // A day or a stage reached, told: its picture once she has said it all (given up after
    // two minutes, if something else came first).
    void UpdateAlbum()
    {
        for(const auto& owned:app.mascots)
        {
            Mascot& m=*owned;
            if(m.albumLabel.empty())continue;
            if(m.bubble.Complete()&&!m.speech.Speaking())TakeAlbumShot(&m,true,std::exchange(m.albumLabel,{}));
            else if(app.clock-m.albumSince>120)m.albumLabel.clear();
        }
    }

    // The album goes to another folder (docs/Album.md): what is in the old one is copied there
    // (never over a file, and nothing is deleted), and the old one is left as it was. A folder
    // that cannot be made, or one inside the old one, keeps the old.
    void MoveAlbum(Settings& current,const std::wstring& chosen)
    {
        namespace fs=std::filesystem;
        const std::wstring from=AlbumFolder(false),to=chosen.empty()?DefaultAlbumFolder():chosen;
        std::error_code ec;
        auto keep=[&](const std::wstring& why){
            ShowMessage(Fmt(T(L"アルバムの保存先を「{0}」にできませんでした（{1}）。いまの保存先のままにします。",
                              L"The album could not be moved to \"{0}\" ({1}). It stays where it is."),{to,why}),MB_ICONWARNING);
        };
        if(!fs::path(to).is_absolute()){keep(T(L"ドライブから始まるフォルダを指定してください",L"give a full path, starting with the drive"));return;}
        if(!fs::create_directories(to,ec)&&!fs::is_directory(to,ec)){keep(T(L"フォルダを作れません",L"the folder cannot be made"));return;}
        const fs::path a=fs::weakly_canonical(from,ec),b=fs::weakly_canonical(to,ec);
        const bool same=fs::equivalent(a,b,ec);
        const auto inside=std::mismatch(a.begin(),a.end(),b.begin(),b.end()).first==a.end();
        if(!same&&inside&&fs::exists(a,ec)){keep(T(L"いまの保存先の中には置けません",L"it cannot be inside the current one"));return;}
        int copied=0;
        if(!same)
        {
            std::wstring error;
            copied=CopyAlbum(from,to,error);
            if(copied<0){Trace(L"%.1f album: %s",app.clock,error.c_str());keep(T(L"写真をコピーできませんでした",L"the pictures could not be copied"));return;}
        }
        current.albumFolder=chosen;
        SetAlbumFolder(chosen);
        Trace(L"%.1f album: now in %s (%d files copied from %s)",app.clock,to.c_str(),copied,from.c_str());
        if(copied>0)
            ShowMessage(Fmt(T(L"これまでの写真（{0}個のファイル）を、新しい保存先にコピーしました。\n\n元のフォルダ（{1}）は、消さずにそのまま残してあります。",
                              L"The pictures so far ({0} files) were copied to the new folder.\n\nThe old folder ({1}) is left as it was, nothing deleted."),
                            {std::to_wstring(copied),from}),MB_ICONINFORMATION);
    }

    // docs/Dungeon.md: her face for the dungeon, cut from what was last drawn of her (around
    // the head, a square about a fifth of her height).
    DungeonHero DungeonHeroOf(Mascot& m)
    {
        DungeonHero hero;
        hero.name=m.character.name;
        std::vector<std::uint8_t> frame;
        UINT width=0,height=0;
        std::array<float,3> head{};
        if(!m.renderer.ReadLastFrame(frame,width,height)||!m.model.HeadPosition(head))return hero;
        const POINT s=m.renderer.Project(head);
        const double unit=ModelHeightPixels(m);
        const int side=std::max(16,static_cast<int>(unit*0.2));
        const int left=s.x-side/2,top=static_cast<int>(s.y-unit*0.07)-side/2;
        hero.faceSize=side;
        hero.face.assign(static_cast<size_t>(side)*side*4,0);
        for(int y=0;y<side;++y)
            for(int x=0;x<side;++x)
            {
                const int fx=left+x,fy=top+y;
                if(fx<0||fy<0||fx>=static_cast<int>(width)||fy>=static_cast<int>(height))continue;
                std::memcpy(hero.face.data()+(static_cast<size_t>(y)*side+x)*4,frame.data()+(static_cast<size_t>(fy)*width+fx)*4,4);
            }
        return hero;
    }

    // docs/Treasures.md: the treasures she brought home from the dungeon (her records), in the
    // order the records list them.
    std::vector<OwnedTreasure> TreasuresOf(const std::wstring& modelPath)
    {
        Dungeon::Record record;
        record.Load(CharacterDataFile(modelPath,L".dungeon.txt",false));
        std::vector<OwnedTreasure> out;
        const auto book=Dungeon::TreasureBook();
        for(size_t i=0;i<book.size();++i)
            if(const auto f=record.treasures.find(book[i].first);f!=record.treasures.end())out.push_back({i,book[i].first,book[i].second,f->second});
        return out;
    }

    // A YYYY-MM-DD date as she says it ("2026年10月27日").
    std::wstring DateText(const std::wstring& date)
    {
        int y=0,mo=0,d=0;
        if(swscanf_s(date.c_str(),L"%d-%d-%d",&y,&mo,&d)!=3)return date;
        if(English())
        {
            static constexpr const wchar_t* Months[]={L"January",L"February",L"March",L"April",L"May",L"June",L"July",L"August",L"September",L"October",L"November",L"December"};
            return std::wstring(Months[std::clamp(mo,1,12)-1])+L" "+std::to_wstring(d)+L", "+std::to_wstring(y);
        }
        return std::to_wstring(y)+L"年"+std::to_wstring(mo)+L"月"+std::to_wstring(d)+L"日";
    }

    // She turns aside toward the middle of the screen (where there is room), holds out a hand
    // palm up with the treasure's picture on it, and says where it came from (in her own
    // words with the LLM). Put away once she has had her say.
    void ShowTreasure(Mascot& m,size_t index)
    {
        const auto owned=TreasuresOf(m.modelPath);
        const auto t=std::find_if(owned.begin(),owned.end(),[&](const OwnedTreasure& o){return o.index==index;});
        if(t==owned.end()||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf||m.place!=Place::Ground)return;
        if(!app.showing.model.empty()){app.picture.Hide();app.showing={};}
        StopGroundActivity(m);
        const RECT work=WorkAreaOfWindow(m);
        const bool right=CenterX(m)<(work.left+work.right)/2.0;
        auto& s=app.showing;
        s={};
        s.model=m.modelPath;
        s.id=t->id;
        // Facing screen right, the right hand is the one toward the viewer (and the reverse).
        s.side=right?1:0;
        s.turn=DirectX::XMConvertToRadians(right?-80.0f:80.0f);
        s.since=app.clock;
        m.model.Present(s.side,60);   // put away by UpdateShowing
        std::wstring name,about;
        Dungeon::TreasureInfo(t->id,name,about);
        const auto& f=t->found;
        const std::wstring place=Dungeon::TreasurePlace(f.where);
        std::wstring line,facts;
        if(f.date.empty())
        {
            line=Fmt(T(L"これは、前にダンジョンで見つけた{0}だよ。",L"This is the {0} we found in the dungeon a while ago."),{name});
            facts=Fmt(T(L"話し相手と一緒にダンジョンを冒険して持ち帰った宝物「{0}」（{1}）を、手のひらに乗せて眺めています。いつ見つけたかは記録にありません",
                        L"You are looking at the treasure \"{0}\" ({1}) on your palm, brought home from an adventure in the dungeon with the person you talk with. When you found it is not recorded"),
                      {name,about});
        }
        else
        {
            const std::wstring date=DateText(f.date),floor=std::to_wstring(f.floor);
            line=Fmt(T(L"これは{1}に、{2}階の{3}で見つけた{0}だよ。",L"This is the {0} we found on {1}, from {3} on floor {2}."),{name,date,floor,place});
            facts=Fmt(T(L"話し相手と一緒にダンジョンを冒険して持ち帰った宝物「{0}」（{1}）を、手のひらに乗せて眺めています。これは{2}に、ダンジョンの{3}階の{4}で手に入れたものです",
                        L"You are looking at the treasure \"{0}\" ({1}) on your palm, brought home from an adventure in the dungeon with the person you talk with. You got it on {2}, from {4} on floor {3}"),
                      {name,about,date,floor,place});
        }
        if(f.count>1)facts+=Fmt(T(L"（{0}個持っています）",L" (you have {0})"),{std::to_wstring(f.count)});
        facts+=T(L"。そのときのことを思い出しながら、いつ・どこで見つけたかにも触れて、話し相手に話しかけて",L". Remembering it, and saying when and where you found it, talk to them about it");
        Trace(L"%.1f treasure: %s on the %s hand",app.clock,t->id.c_str(),s.side?L"right":L"left");
        if(ChatReady(m,false))SpeakFirst(m,facts,line);
        else SayFixed(m,line);
    }

    // Per frame for each character: the treasure she shows, on her palm. It fades in once her
    // hand is out, and away a few seconds after she goes quiet (7 s at least, 30 at most), or
    // at once when she is taken away (picked up, walking, off to the dungeon).
    void UpdateShowing(Mascot& m)
    {
        auto& s=app.showing;
        if(s.model.empty()||s.model!=m.modelPath)return;
        const double age=app.clock-s.since;
        m.nextDecision=std::max(m.nextDecision,app.clock+5);   // no wandering off with it
        const bool talking=m.speech.Active()||m.speech.Speaking()||m.bubble.Talking()||(m.chat&&m.chat->Busy());
        if(talking)s.quietSince=-1;
        else if(s.quietSince<0)s.quietSince=app.clock;
        const bool away=m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf||m.place!=Place::Ground||m.model.CurrentActivity()!=Activity::Idle;
        if(s.endAt<0&&(away||age>30||(age>7&&s.quietSince>=0&&app.clock-s.quietSince>3)))
        {
            s.endAt=app.clock;
            m.model.EndGestures();
        }
        float alpha=static_cast<float>(std::clamp((age-0.9)/0.4,0.0,1.0));
        if(s.endAt>=0)alpha*=static_cast<float>(std::clamp(1-(app.clock-s.endAt)/0.35,0.0,1.0));
        std::array<float,3> palm{};
        if(away||(s.endAt>=0&&app.clock-s.endAt>0.35)||!m.model.PalmPosition(s.side,palm))
        {
            if(s.endAt>=0&&(away||app.clock-s.endAt>0.35)){app.picture.Hide();s={};}
            return;
        }
        const RECT r=FrameRect(m);
        const POINT p=m.renderer.Project(palm);
        const int size=std::max(24,static_cast<int>(ModelHeightPixels(m)*0.2));
        // A little out past the palm, toward where she faces: clear of her arm and body.
        const int out=s.side==1?1:-1;
        const POINT bottom{r.left+p.x+out*size/6,r.top+p.y+size/10};
        s.at={bottom.x,bottom.y-size/2};   // where the others look
        app.picture.Place(s.id,bottom,size,static_cast<BYTE>(alpha*255));
        // Once it is out on her palm, the others standing by lean in to see (and stay put).
        for(const auto& owned:app.mascots)
        {
            Mascot& other=*owned;
            if(&other==&m||other.place!=Place::Ground||other.inDungeon||other.inMahjong||other.inAirHockey||other.inTableTennis||other.inBowling||other.inHanafuda||other.inOthello||other.inGomoku||other.inShogi||other.inHexWar||other.inBlackjack||other.inOldMaid||other.inPoker||other.inGinRummy||other.inBlockTower||other.inPageOne||other.inChess||other.inSolitaire||other.inForts||other.inRuins||other.inGolf)continue;
            other.nextDecision=std::max(other.nextDecision,app.clock+5);
            if(!s.peeked&&age>=1.3&&FreeToTalk(other)&&!InBanter(other))other.model.Emote(L"peek");
        }
        if(age>=1.3)s.peeked=true;
    }

    // The character showing a treasure now (its picture out on her palm), or null.
    Mascot* ShowingTreasure()
    {
        const auto& s=app.showing;
        if(s.model.empty()||s.endAt>=0||app.clock-s.since<1.0)return nullptr;
        for(const auto& owned:app.mascots)if(owned->modelPath==s.model)return owned.get();
        return nullptr;
    }

    // docs/Dungeon.md: a word from her in the dungeon about what just happened (situation, as a
    // stage direction), in her own voice, streamed to the dungeon's bubble (DungeonHeard).
    // False when the LLM is not there or busy with something else: her own line is shown.
    bool DungeonTalk(Mascot& m,const std::wstring& situation)
    {
        if(ExternalChat()||!ChatReady(m,false))return false;
        if(m.chat->Busy()&&!m.gameLine)return false;
        if(m.chat->Busy())m.chat->Cancel();   // her last word there, not finished: this one instead
        const std::wstring& user=app.settings.userName;
        const std::wstring bond=app.settings.bond?BondPrompt(m):std::wstring();
        std::vector<ChatMessage> messages;
        if(English())
            messages.push_back({L"system",
                L"You are \""+m.character.name+L"\".\n"+m.character.persona+L"\n"+bond+L"\n"
                L"You are now exploring a dungeon in a little roguelike game together with "+(user.empty()?std::wstring(L"the person you talk with"):L"\""+user+L"\"")+
                L", who guides you through it. Your words appear in a speech bubble in the game's window. "
                L"Write only your own line, in English, as short casual speech. No names, stage directions, anything in ( ), Markdown, lists, emoji or emoticons.\n"
                L"Begin your line with how you feel, as exactly one of "+FeelingTags()+L"(for example: [surprise] Whoa, look at that!)."});
        else
            messages.push_back({L"system",
                L"あなたは「"+m.character.name+L"」です。\n"+m.character.persona+L"\n"+bond+L"\n"
                L"いま、"+(user.empty()?std::wstring(L"話し相手"):L"話し相手の「"+user+L"」")+L"と一緒に、ローグライクのミニゲームでダンジョンを冒険しています。"
                L"話し相手があなたを操作して進んでいます。あなたのセリフは、ゲームの画面の吹き出しに表示されます。"
                L"あなたのセリフだけを、短い話し言葉で書いてください。名前、ト書き、（ ）書き、Markdown、箇条書き、絵文字、顔文字は使わないでください。\n"
                L"セリフのいちばん最初に、そのときの気持ちを"+FeelingTags()+L"のどれか1つで書いてください（例：［驚き］わっ、見て！）。"});
        messages.push_back({L"user",English()?L"("+situation+L")":L"（"+situation+L"）"});
        m.gameLine=true;
        m.gameChat=false;
        BeginReply(m,std::move(messages));
        return true;
    }

    // The mini games at a table she plays with the user (her words there, the watchers').
    enum class TableGame {Mahjong,AirHockey,TableTennis,Bowling,Hanafuda,Othello,Gomoku,Shogi,HexWar,Blackjack,OldMaid,Poker,GinRummy,PageOne,BlockTower,Chess,Solitaire,Forts,Golf};

    // docs/Mahjong.md (しゃべる麻雀), docs/HoverHockey.md: a word of hers at the table about
    // situation (a stage direction), in her own voice, streamed to the table's bubble
    // (MahjongHeard, AirHockeyHeard).
    bool GameTalk(Mascot& m,TableGame game,const std::wstring& situation)
    {
        if(ExternalChat()||!ChatReady(m,false))return false;
        if(m.chat->Busy()&&!m.gameLine)return false;
        if(m.chat->Busy())m.chat->Cancel();   // her last word there, not finished: this one instead
        const std::wstring& user=app.settings.userName;
        const std::wstring bond=app.settings.bond?BondPrompt(m):std::wstring();
        const bool mahjong=game==TableGame::Mahjong;
        std::vector<ChatMessage> messages;
        if(English())
            messages.push_back({L"system",
                L"You are \""+m.character.name+L"\".\n"+m.character.persona+L"\n"+bond+L"\n"
                L"You are now playing "+(mahjong?L"two-player mahjong":game==TableGame::Hanafuda?L"hanafuda (koi-koi)":game==TableGame::Othello?L"Reversi":game==TableGame::Gomoku?L"gomoku":game==TableGame::Shogi?L"shogi":game==TableGame::HexWar?L"Hex Front (a war game of moving units on a map of hexagons)":game==TableGame::Blackjack?L"blackjack (you are the dealer)":game==TableGame::Solitaire?L"mahjong solitaire":game==TableGame::Chess?L"chess":game==TableGame::Forts?L"Three Forts (a card game of holding forts)":game==TableGame::Golf?L"golf (three holes of stroke play)":game==TableGame::GinRummy?L"gin rummy":game==TableGame::BlockTower?L"the block tower (taking wooden blocks one by one out of a tower by magic and laying them on top; whoever brings it down loses)":game==TableGame::PageOne?L"Page One (a card game: play a card of the suit or rank on the pile; the first to play out all their cards wins the hand)":game==TableGame::Poker?L"poker (Texas hold'em)":game==TableGame::OldMaid?L"Old Maid (babanuki)":game==TableGame::TableTennis?L"table tennis":game==TableGame::Bowling?L"bowling (ten frames each, taking turns frame by frame)":L"hover hockey")+L" at a table against "+(user.empty()?std::wstring(L"the person you talk with"):L"\""+user+L"\"")+
                L", in a little game on their computer. Your words appear in a speech bubble at the table. "
                L"Write only your own line, in English, as short casual speech. No names, stage directions, anything in ( ), Markdown, lists, emoji or emoticons."+
                (mahjong?L" Never tell what tiles you hold or wait on.":game==TableGame::Hanafuda?L" Never tell what cards you hold.":L"")+L"\n"
                L"Begin your line with how you feel, as exactly one of "+FeelingTags()+L"(for example: [smile] Here we go!)."});
        else
            messages.push_back({L"system",
                L"あなたは「"+m.character.name+L"」です。\n"+m.character.persona+L"\n"+bond+L"\n"
                L"いま、"+(user.empty()?std::wstring(L"話し相手"):L"話し相手の「"+user+L"」")+L"と、パソコンのミニゲームで"+(mahjong?L"2人打ちの麻雀を打っています。":game==TableGame::Hanafuda?L"花札（こいこい）をしています。":game==TableGame::Othello?L"リバーシをしています。":game==TableGame::Gomoku?L"五目並べをしています。":game==TableGame::Shogi?L"将棋を指しています。":game==TableGame::HexWar?L"ヘックス戦線（ヘックスの地図でユニットを動かして戦う戦術ゲーム）をしています。":game==TableGame::Blackjack?L"ブラックジャックをしています（あなたがディーラー）。":game==TableGame::Solitaire?L"麻雀ソリティアをしています。":game==TableGame::Chess?L"チェスをしています。":game==TableGame::Forts?L"三つの砦（砦を取り合うカードゲーム）":game==TableGame::Golf?L"ゴルフ（3ホールのストロークプレー）をしています。":game==TableGame::GinRummy?L"ジンラミーをしています。":game==TableGame::BlockTower?L"ブロックタワー（積んだ木のブロックを魔法で1本ずつ抜いて上に積み、崩した人が負け）をしています。":game==TableGame::PageOne?L"トランプのページワン（場札と同じマークか数のカードを出していき、先に手札を出し切った人がその回の勝ち）をしています。":game==TableGame::Poker?L"ポーカー（テキサスホールデム）をしています。":game==TableGame::OldMaid?L"ババ抜きをしています。":game==TableGame::TableTennis?L"卓球をしています。":game==TableGame::Bowling?L"ボウリング（1フレームずつ交代で10フレーム）をしています。":L"ホバーホッケーをしています。")+
                L"あなたのセリフは、台の上の吹き出しに表示されます。"
                L"あなたのセリフだけを、短い話し言葉で書いてください。名前、ト書き、（ ）書き、Markdown、箇条書き、絵文字、顔文字は使わないでください。"+
                (mahjong?L"自分の手牌や待ちは言わないでください。":game==TableGame::Hanafuda?L"自分の手札は言わないでください。":L"")+L"\n"
                L"セリフのいちばん最初に、そのときの気持ちを"+FeelingTags()+L"のどれか1つで書いてください（例：［笑顔］よーし、いくよ！）。"});
        messages.push_back({L"user",English()?L"("+situation+L")":L"（"+situation+L"）"});
        m.gameLine=true;
        m.gameChat=false;
        BeginReply(m,std::move(messages));
        return true;
    }

    // docs/Mahjong.md (観戦者の解説): a watcher's word on the game she is watching, in her own
    // bubble beside its window (through the LLM, or the fallback as it is).
    void WatcherComment(Mascot& c,TableGame game,const std::wstring& facts,const std::wstring& fallback)
    {
        if(ExternalChat()||!ChatReady(c,false))
        {
            if(!fallback.empty()){SayFixed(c,fallback);CommentsSaid()+=L"  "+c.character.name+L": (no LLM) "+fallback+L"\n";}
            return;
        }
        const std::wstring& user=app.settings.userName;
        const bool mahjong=game==TableGame::Mahjong;
        std::vector<ChatMessage> messages;
        if(English())
        {
            messages.push_back({L"system",
                L"You are \""+c.character.name+L"\".\n"+c.character.persona+L"\n\n"
                L"You are standing on the desktop beside "+(mahjong?L"a mahjong":game==TableGame::Hanafuda?L"a hanafuda":game==TableGame::Othello?L"a Reversi":game==TableGame::Gomoku?L"a gomoku":game==TableGame::Shogi?L"a shogi":game==TableGame::HexWar?L"a war game's":game==TableGame::Blackjack?L"a blackjack":game==TableGame::Solitaire?L"a mahjong solitaire":game==TableGame::Chess?L"a chess":game==TableGame::Forts?L"Three Forts (a card game of holding forts)":game==TableGame::Golf?L"a golf":game==TableGame::GinRummy?L"a gin rummy":game==TableGame::BlockTower?L"a block tower":game==TableGame::PageOne?L"a Page One (card game)":game==TableGame::Poker?L"a poker":game==TableGame::OldMaid?L"an Old Maid":game==TableGame::TableTennis?L"a table tennis":game==TableGame::Bowling?L"a bowling":L"a hover hockey")+L" game's window, watching the game between another character and the owner of this computer"+
                (user.empty()?std::wstring():L" (\""+user+L"\")")+L". Your word appears in a speech bubble over your head. "
                L"Write only your own line, in English: one short, casual spoken line, like a friend watching and cheering or commenting. "
                L"No names in front, stage directions, anything in ( ), Markdown, lists, emoji or emoticons.\n"
                L"Begin your line with how you feel, as exactly one of "+FeelingTags()+L"(for example: [surprise] Whoa, nice!)."});
            messages.push_back({L"user",L"("+facts+L" Say a word on it.)"});
        }
        else
        {
            messages.push_back({L"system",
                L"あなたは「"+c.character.name+L"」です。\n"+c.character.persona+L"\n\n"
                L"いま、デスクトップの上で"+(mahjong?L"麻雀":game==TableGame::Hanafuda?L"花札":game==TableGame::Othello?L"リバーシ":game==TableGame::Gomoku?L"五目並べ":game==TableGame::Shogi?L"将棋":game==TableGame::HexWar?L"戦術ゲーム":game==TableGame::Blackjack?L"ブラックジャック":game==TableGame::Solitaire?L"麻雀ソリティア":game==TableGame::Chess?L"チェス":game==TableGame::Forts?L"三つの砦（砦を取り合うカードゲーム）":game==TableGame::Golf?L"ゴルフ":game==TableGame::GinRummy?L"ジンラミー":game==TableGame::BlockTower?L"ブロックタワー":game==TableGame::PageOne?L"ページワン（トランプ）":game==TableGame::Poker?L"ポーカー":game==TableGame::OldMaid?L"ババ抜き":game==TableGame::TableTennis?L"卓球":game==TableGame::Bowling?L"ボウリング":L"ホバーホッケー")+L"のウィンドウの横に立って、ほかのキャラクターとこのパソコンの持ち主"+
                (user.empty()?std::wstring():L"（「"+user+L"」）")+L"の対戦を観戦しています。あなたのセリフは、あなたの頭上の吹き出しに表示されます。"
                L"観戦している友だちとして、応援や実況・解説のひと言を、短い話し言葉で1つだけ書いてください。"
                L"名前、ト書き、（ ）書き、Markdown、箇条書き、絵文字、顔文字は使わないでください。\n"
                L"セリフのいちばん最初に、そのときの気持ちを"+FeelingTags()+L"のどれか1つで書いてください（例：［驚き］おおっ、すごい！）。"});
            messages.push_back({L"user",L"（"+facts+L"それを見て、ひと言）"});
        }
        if(c.chat->Busy())return;
        Trace(L"%.1f comment asked: %s",app.clock,c.character.name.c_str());
        BeginReply(c,std::move(messages));
        c.commentLine=true;
        c.commentFallback=fallback;
    }

    // Something happened at a table (mahjong, hover hockey): one of those watching it (now and
    // then, more often the more it matters) says a word on it.
    void WatchersHear(TableGame game,const std::wstring& facts,int weight,const std::wstring& fallback)
    {
        static double lastAt=-1e9;
        if(app.clock-lastAt<(weight>=7?6.0:15.0))return;
        if(app.Random01()>(weight>=7?0.8f:weight>=5?0.5f:0.3f))return;
        std::vector<Mascot*> free;
        for(const auto& owned:app.mascots)
        {
            Mascot& c=*owned;
            if(!c.watchingMahjong||c.inMahjong||c.inAirHockey||c.inTableTennis||c.inBowling||c.inHanafuda||c.inOthello||c.inGomoku||c.inShogi||c.inHexWar||c.inBlackjack||c.inOldMaid||c.inPoker||c.inGinRummy||c.inBlockTower||c.inPageOne||c.inChess||c.inSolitaire||c.inForts||c.inRuins||c.inGolf||c.dozing||c.chatInput.IsOpen()||InBanter(c)||c.bubble.Visible())continue;
            if(c.chat&&c.chat->Busy())continue;
            free.push_back(&c);
        }
        if(free.empty())return;
        lastAt=app.clock;
        Mascot& c=*free[std::min(free.size()-1,static_cast<size_t>(app.Random01()*free.size()))];
        WatcherComment(c,game,facts,fallback);
    }

    // docs/Dungeon.md: a talk with her by a campfire in the dungeon. said: what the user wrote;
    // facts: the adventure so far; before: the talk there until now (true: the user's).
    bool DungeonChat(Mascot& m,const std::wstring& said,const std::wstring& facts,const std::vector<std::pair<bool,std::wstring>>& before)
    {
        if(ExternalChat()||!ChatReady(m,false))return false;
        if(m.chat->Busy()&&!m.gameLine)return false;
        if(m.chat->Busy())m.chat->Cancel();
        const std::wstring& user=app.settings.userName;
        const std::wstring bond=app.settings.bond?BondPrompt(m):std::wstring();
        std::vector<ChatMessage> messages;
        if(English())
            messages.push_back({L"system",
                L"You are \""+m.character.name+L"\".\n"+m.character.persona+L"\n"+bond+L"\n"
                L"You are exploring a dungeon in a little roguelike game together with "+(user.empty()?std::wstring(L"the person you talk with"):L"\""+user+L"\"")+
                L", who guides you through it. Now the two of you are resting by a campfire, and talk. What has happened so far: "+facts+L"\n"
                L"Answer what they say in your own voice, warmly, in one to three short sentences of casual English (your words appear in a speech bubble). "
                L"No names, stage directions, anything in ( ), Markdown, lists, emoji or emoticons.\n"
                L"Begin with how you feel, as exactly one of "+FeelingTags()+L"."});
        else
            messages.push_back({L"system",
                L"あなたは「"+m.character.name+L"」です。\n"+m.character.persona+L"\n"+bond+L"\n"
                L"いま、"+(user.empty()?std::wstring(L"話し相手"):L"話し相手の「"+user+L"」")+L"と一緒に、ローグライクのミニゲームでダンジョンを冒険しています（話し相手があなたを操作しています）。"
                L"いまは二人で焚き火にあたって休みながら、話をしています。ここまでの冒険："+facts+L"\n"
                L"話し相手の言葉に、あなたらしく、あたたかく、1〜3文の短い話し言葉で答えてください（セリフは吹き出しに表示されます）。"
                L"名前、ト書き、（ ）書き、Markdown、箇条書き、絵文字、顔文字は使わないでください。\n"
                L"いちばん最初に、そのときの気持ちを"+FeelingTags()+L"のどれか1つで書いてください。"});
        for(const auto& [fromUser,text]:before)messages.push_back({fromUser?L"user":L"assistant",text});
        messages.push_back({L"user",said});
        m.gameLine=true;
        m.gameChat=true;
        BeginReply(m,std::move(messages));
        return true;
    }

    // Her little lines for a table game, asked for ahead on a request of their own (the answer
    // goes to MahjongLines or AirHockeyLines, whichever game she is at).
    bool PrefetchLines(Mascot& m,const std::wstring& ask)
    {
        if(ExternalChat()||!ChatReady(m,false))return false;
        if(!m.linesChat)m.linesChat=std::make_unique<LocalChat>(m.hwnd);
        if(m.linesChat->Busy())return false;
        m.linesReply.clear();
        m.linesRequest=m.linesChat->Start(app.settings.chatEndpoint,app.settings.chatModel,{
            {L"system",Fmt(T(L"あなたは「{0}」です。\n{1}\n言われた形だけで答えます。",L"You are \"{0}\".\n{1}\nYou answer only in the form asked."),{m.character.name,m.character.persona})},
            {L"user",ask}});
        return true;
    }

    // Back from a game's window: her last word there, if still coming, is not carried onto the
    // desktop, and its bubble (kept out of sight there) goes.
    // A prepared line of hers in a game's window, in her voice when she speaks aloud (the window
    // shows the words and moves her mouth); an empty line stops it.
    void GameSpeak(Mascot& m,const std::wstring& line)
    {
        if(!m.voice)return;
        if(m.chat&&m.gameLine)m.chat->Cancel();
        m.gameLine=m.gameChat=false;
        m.chatRequest=0;
        m.voice->CancelAll();
        m.speech.Reset();
        if(line.empty())return;
        m.speech.Add(line);
        m.speech.Finish();
    }

    void DropGameWords(Mascot& m)
    {
        if(m.gameLine)
        {
            m.gameLine=m.gameChat=false;
            if(m.chat)m.chat->Cancel();
            m.chatRequest=0;
            if(m.voice)m.voice->CancelAll();
            m.speech.Reset();
        }
        m.bubble.Hide();
    }

    // docs/HoverHockey.md: a game against her in its own window, where she stands at the far end
    // of the table and holds her mallet (off the desktop meanwhile, as at mahjong).
    // Into a game's window: what she was doing on the desktop stops, and she comes in at ease,
    // as she stands: no gesture or clip still playing (an arm held up would be where the game
    // measures her from), awake, the face back to neutral (the main loop that would ease a talk's
    // feeling away does not run for her while she plays). Settled before the window shows her.
    void EnterGame(Mascot& m)
    {
        if(m.chat)m.chat->Cancel();
        if(m.voice)m.voice->CancelAll();
        m.speech.Reset();
        m.bubble.Hide();
        m.chatInput.Close();
        if(m.place==Place::Ground)StopGroundActivity(m);
        m.model.SetLookTarget(0,0,false);
        if(m.dozing){m.dozing=false;m.model.SetDozing(false);}
        m.feelingUntil=-1;
        m.model.SetExpression(Expression::Neutral,false);
        m.model.SettlePose();
        m.model.ResetPose();
        for(int i=0;i<45;++i)m.model.Update(1/30.0);   // the reset's ease (1.5 s)
        m.model.TakeRootDelta();
    }

    // The user's own lines for the mini games (docs/GameLines.md): lines\<PMX file name>.json in
    // the app's folder (or the file given with --own-lines). An update leaves that folder alone.
    std::wstring OwnLinesFile(const std::wstring& modelPath)
    {
        if(!app.ownLines.empty())return app.ownLines;
        if(modelPath.empty())return {};
        wchar_t exe[MAX_PATH]{};
        GetModuleFileNameW(nullptr,exe,MAX_PATH);
        std::wstring folder=exe;
        folder.erase(folder.find_last_of(L"\\/")+1);
        const size_t slash=modelPath.find_last_of(L"\\/");
        std::wstring name=slash==std::wstring::npos?modelPath:modelPath.substr(slash+1);
        if(const size_t dot=name.find_last_of(L'.');dot!=std::wstring::npos)name.erase(dot);
        return folder+L"lines\\"+name+L".json";
    }

    void OpenAirHockey(Mascot& m)
    {
        if(AirHockeyWindowOpen()){ShowAirHockeyWindow(m.hwnd,{},{});return;}
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||BlackjackWindowOpen()||OldMaidWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||DungeonWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f hover hockey: start (%s)",app.clock,model.c_str());
        AirHockeyOpponent her;
        her.name=DungeonHeroOf(m).name;
        her.puckSpeed=app.settings.airHockeyPuck;
        her.onPuckSpeed=[](int level){
            app.settings.airHockeyPuck=level;
            if(!app.diagnostic)app.settings.Save(app.settingsPath);
        };
        her.pieceSize=app.settings.airHockeySize;
        her.onPieceSize=[](int level){
            app.settings.airHockeySize=level;
            if(!app.diagnostic)app.settings.Save(app.settingsPath);
        };
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        // She speaks at the table (lines asked for ahead); those watching now and then say a word on it.
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::AirHockey,facts,weight,fallback);};
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".airhockey.lines.txt",true);
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inAirHockey)GameSpeak(*owned,line);
        };
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inAirHockey)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inAirHockey=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowAirHockeyWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inAirHockey)
                {
                    Mascot& m=*owned;
                    m.inAirHockey=false;
                    DropGameWords(m);
                    // A word on the game, back on the desktop.
                    std::wstring situation,fallback;
                    if(AirHockeyAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                    // Away from the table, standing where she was on the desktop.
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                }
            Trace(L"%.1f hover hockey: end",app.clock);
        });
    }

    // docs/TableTennis.md: table tennis in its own window, she standing at the far end with her racket.
    void OpenTableTennis(Mascot& m)
    {
        if(TableTennisWindowOpen()){ShowTableTennisWindow(m.hwnd,{},{});return;}
        if(BowlingWindowOpen()||MahjongWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||BlackjackWindowOpen()||OldMaidWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f table tennis: start (%s)",app.clock,model.c_str());
        TableTennisOpponent her;
        her.name=DungeonHeroOf(m).name;
        her.level=app.settings.tableTennisLevel;
        her.onLevel=[](int level){
            app.settings.tableTennisLevel=level;
            if(!app.diagnostic)app.settings.Save(app.settingsPath);
        };
        her.leftHanded=app.settings.tableTennisLeftHanded;
        her.onHand=[](bool left){
            app.settings.tableTennisLeftHanded=left;
            if(!app.diagnostic)app.settings.Save(app.settingsPath);
        };
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        // She speaks at the table (lines asked for ahead); those watching now and then say a word on it.
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::TableTennis,facts,weight,fallback);};
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".tabletennis.lines.txt",true);
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inTableTennis)GameSpeak(*owned,line);
        };
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inTableTennis)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inTableTennis=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowTableTennisWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inTableTennis)
                {
                    Mascot& m=*owned;
                    m.inTableTennis=false;
                    DropGameWords(m);
                    // A word on the game, back on the desktop.
                    std::wstring situation,fallback;
                    if(TableTennisAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                    // Away from the table, standing where she was on the desktop.
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                }
            Trace(L"%.1f table tennis: end",app.clock);
        });
    }

    // docs/Bowling.md: a game of bowling in its own window, she bowling her own frames on the same lane.
    void OpenBowling(Mascot& m)
    {
        if(BowlingWindowOpen()){ShowBowlingWindow(m.hwnd,{},{});return;}
        if(TableTennisWindowOpen()||MahjongWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||BlackjackWindowOpen()||OldMaidWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f bowling: start (%s)",app.clock,model.c_str());
        BowlingOpponent her;
        her.name=DungeonHeroOf(m).name;
        her.level=app.settings.bowlingLevel;
        her.onLevel=[](int level){
            app.settings.bowlingLevel=level;
            if(!app.diagnostic)app.settings.Save(app.settingsPath);
        };
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::Bowling,facts,weight,fallback);};
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".bowling.lines.txt",true);
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inBowling)GameSpeak(*owned,line);
        };
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inBowling)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inBowling=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowBowlingWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inBowling)
                {
                    Mascot& m=*owned;
                    m.inBowling=false;
                    DropGameWords(m);
                    std::wstring situation,fallback;
                    if(BowlingAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                }
            Trace(L"%.1f bowling: end",app.clock);
        });
    }

    // docs/Golf.md: three holes of golf in its own window, she playing her own shots on the course.
    void OpenGolf(Mascot& m)
    {
        if(GolfWindowOpen()){ShowGolfWindow(m.hwnd,{},{});return;}
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||BlackjackWindowOpen()||OldMaidWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f golf: start (%s)",app.clock,model.c_str());
        GolfOpponent her;
        her.name=DungeonHeroOf(m).name;
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::Golf,facts,weight,fallback);};
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".golf.lines.txt",true);
        // Golf's progress follows the user, not the character.
        if(wchar_t base[MAX_PATH];!app.diagnostic&&GetEnvironmentVariableW(L"LOCALAPPDATA",base,MAX_PATH))
            her.progressFile=(std::filesystem::path(base)/L"MikuMikuDesktopPerch"/L"golf.progress.txt").wstring();
        if(!app.golfProgress.empty())her.progressFile=app.golfProgress;
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inGolf)GameSpeak(*owned,line);
        };
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inGolf)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inGolf=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowGolfWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inGolf)
                {
                    Mascot& m=*owned;
                    m.inGolf=false;
                    DropGameWords(m);
                    std::wstring situation,fallback;
                    if(GolfAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                }
            Trace(L"%.1f golf: end",app.clock);
        });
    }

    // docs/Ruins.md: she explores the ruins in their own window, running and jumping
    // through them (off the desktop meanwhile, as in the dungeon).
    void OpenRuins(Mascot& m)
    {
        if(RuinsWindowOpen()){ShowRuinsWindow(m.hwnd,{},{});return;}
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||BlackjackWindowOpen()||OldMaidWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||FortsWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||GolfWindowOpen()||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f ruins: start (%s)",app.clock,model.c_str());
        RuinsHero her;
        her.name=DungeonHeroOf(m).name;
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        EnterGame(m);
        m.inRuins=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowRuinsWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inRuins)
                {
                    Mascot& m=*owned;
                    m.inRuins=false;
                    // Back from the ruins, standing where she was on the desktop.
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                }
            Trace(L"%.1f ruins: end",app.clock);
        });
    }

    // docs/Mahjong.md: a game against her in its own window, where she sits at the table (off
    // the desktop meanwhile, as in the dungeon).
    void OpenMahjong(Mascot& m)
    {
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||BlackjackWindowOpen()||OldMaidWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inDungeon||m.inForts||m.inRuins||m.inGolf){if(MahjongWindowOpen())ShowMahjongWindow(m.hwnd,{},{});return;}
        const std::wstring model=m.modelPath;
        Trace(L"%.1f mahjong: start (%s)",app.clock,model.c_str());
        const DungeonHero face=DungeonHeroOf(m);
        MahjongOpponent her;
        her.name=face.name;
        her.face=face.face;
        her.faceSize=face.faceSize;
        her.bond=app.settings.bond?m.bond.Stage():0;
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        // A game played to its end together brings them closer.
        her.onGameOver=[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inMahjong)AddBond(*owned,BondAction::Mahjong);
        };
        // She speaks at the table; those watching now and then say a word on it.
        her.talk=[model](const std::wstring& situation){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inMahjong)return GameTalk(*owned,TableGame::Mahjong,situation);
            return false;
        };
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::Mahjong,facts,weight,fallback);};
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".mahjong.lines.txt",true);
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inMahjong)GameSpeak(*owned,line);
        };
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inMahjong)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inMahjong=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowMahjongWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inMahjong)
                {
                    Mascot& m=*owned;
                    m.inMahjong=false;
                    DropGameWords(m);
                    // Up from the table, standing where she was on the desktop.
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                    // A game played to its end: a word on it, back on the desktop.
                    std::wstring situation,fallback;
                    if(MahjongAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                }
            Trace(L"%.1f mahjong: end",app.clock);
        });
    }

    // docs/Hanafuda.md: koi-koi against her in its own window, where she sits at the mahjong
    // room's table (off the desktop meanwhile, as at mahjong).
    void OpenHanafuda(Mascot& m)
    {
        if(HanafudaWindowOpen()){ShowHanafudaWindow(m.hwnd,{},{});return;}
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||OthelloWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||BlackjackWindowOpen()||OldMaidWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f hanafuda: start (%s)",app.clock,model.c_str());
        const DungeonHero face=DungeonHeroOf(m);
        HanafudaOpponent her;
        her.name=face.name;
        her.face=face.face;
        her.faceSize=face.faceSize;
        her.bond=app.settings.bond?m.bond.Stage():0;
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        // A game played to its end together brings them closer.
        her.onGameOver=[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inHanafuda)AddBond(*owned,BondAction::Hanafuda);
        };
        her.talk=[model](const std::wstring& situation){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inHanafuda)return GameTalk(*owned,TableGame::Hanafuda,situation);
            return false;
        };
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::Hanafuda,facts,weight,fallback);};
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".hanafuda.lines.txt",true);
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inHanafuda)GameSpeak(*owned,line);
        };
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inHanafuda)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inHanafuda=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowHanafudaWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inHanafuda)
                {
                    Mascot& m=*owned;
                    m.inHanafuda=false;
                    DropGameWords(m);
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                    std::wstring situation,fallback;
                    if(HanafudaAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                }
            Trace(L"%.1f hanafuda: end",app.clock);
        });
    }

    // docs/Reversi.md: Othello against her in its own window, where she sits at the mahjong
    // room's table (off the desktop meanwhile, as at mahjong).
    void OpenOthello(Mascot& m)
    {
        if(OthelloWindowOpen()){ShowOthelloWindow(m.hwnd,{},{});return;}
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||HanafudaWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||BlackjackWindowOpen()||OldMaidWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inGomoku||m.inShogi||m.inHexWar||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f othello: start (%s)",app.clock,model.c_str());
        const DungeonHero face=DungeonHeroOf(m);
        OthelloOpponent her;
        her.name=face.name;
        her.face=face.face;
        her.faceSize=face.faceSize;
        her.bond=app.settings.bond?m.bond.Stage():0;
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        // A game played to its end together brings them closer.
        her.onGameOver=[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inOthello)AddBond(*owned,BondAction::Othello);
        };
        her.talk=[model](const std::wstring& situation){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inOthello)return GameTalk(*owned,TableGame::Othello,situation);
            return false;
        };
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::Othello,facts,weight,fallback);};
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".othello.lines.txt",true);
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inOthello)GameSpeak(*owned,line);
        };
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inOthello)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inOthello=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowOthelloWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inOthello)
                {
                    Mascot& m=*owned;
                    m.inOthello=false;
                    DropGameWords(m);
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                    std::wstring situation,fallback;
                    if(OthelloAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                }
            Trace(L"%.1f othello: end",app.clock);
        });
    }

    // docs/Gomoku.md: gomoku against her in its own window, where she sits at the mahjong
    // room's table (off the desktop meanwhile, as at mahjong).
    void OpenGomoku(Mascot& m)
    {
        if(GomokuWindowOpen()){ShowGomokuWindow(m.hwnd,{},{});return;}
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||BlackjackWindowOpen()||OldMaidWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inShogi||m.inHexWar||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f gomoku: start (%s)",app.clock,model.c_str());
        const DungeonHero face=DungeonHeroOf(m);
        GomokuOpponent her;
        her.name=face.name;
        her.face=face.face;
        her.faceSize=face.faceSize;
        her.bond=app.settings.bond?m.bond.Stage():0;
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        // A game played to its end together brings them closer.
        her.onGameOver=[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inGomoku)AddBond(*owned,BondAction::Gomoku);
        };
        her.talk=[model](const std::wstring& situation){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inGomoku)return GameTalk(*owned,TableGame::Gomoku,situation);
            return false;
        };
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::Gomoku,facts,weight,fallback);};
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".gomoku.lines.txt",true);
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inGomoku)GameSpeak(*owned,line);
        };
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inGomoku)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inGomoku=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowGomokuWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inGomoku)
                {
                    Mascot& m=*owned;
                    m.inGomoku=false;
                    DropGameWords(m);
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                    std::wstring situation,fallback;
                    if(GomokuAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                }
            Trace(L"%.1f gomoku: end",app.clock);
        });
    }

    // docs/MahjongSolitaire.md: mahjong solitaire in its own window, where she sits at the mahjong
    // room's table (off the desktop meanwhile, as at mahjong).
    void OpenSolitaire(Mascot& m)
    {
        if(SolitaireWindowOpen()){ShowSolitaireWindow(m.hwnd,{},{});return;}
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||BlackjackWindowOpen()||OldMaidWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||ChessWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inShogi||m.inHexWar||m.inDungeon||m.inMahjong||m.inGomoku||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inForts||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f solitaire: start (%s)",app.clock,model.c_str());
        const DungeonHero face=DungeonHeroOf(m);
        SolitaireOpponent her;
        her.name=face.name;
        her.face=face.face;
        her.faceSize=face.faceSize;
        her.bond=app.settings.bond?m.bond.Stage():0;
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        // A game played to its end together brings them closer.
        her.onGameOver=[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inSolitaire)AddBond(*owned,BondAction::Solitaire);
        };
        her.talk=[model](const std::wstring& situation){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inSolitaire)return GameTalk(*owned,TableGame::Solitaire,situation);
            return false;
        };
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::Solitaire,facts,weight,fallback);};
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".solitaire.lines.txt",true);
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inSolitaire)GameSpeak(*owned,line);
        };
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inSolitaire)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inSolitaire=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowSolitaireWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inSolitaire)
                {
                    Mascot& m=*owned;
                    m.inSolitaire=false;
                    DropGameWords(m);
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                    std::wstring situation,fallback;
                    if(SolitaireAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                }
            Trace(L"%.1f solitaire: end",app.clock);
        });
    }

    // docs/Shogi.md: shogi against her in its own window, where she sits at the mahjong
    // room's table (off the desktop meanwhile, as at mahjong).
    void OpenShogi(Mascot& m)
    {
        if(ShogiWindowOpen()){ShowShogiWindow(m.hwnd,{},{});return;}
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||GomokuWindowOpen()||HexWarWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||BlackjackWindowOpen()||OldMaidWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inGomoku||m.inHexWar||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f shogi: start (%s)",app.clock,model.c_str());
        const DungeonHero face=DungeonHeroOf(m);
        ShogiOpponent her;
        her.name=face.name;
        her.face=face.face;
        her.faceSize=face.faceSize;
        her.bond=app.settings.bond?m.bond.Stage():0;
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        // A game played to its end together brings them closer.
        her.onGameOver=[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inShogi)AddBond(*owned,BondAction::Shogi);
        };
        her.talk=[model](const std::wstring& situation){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inShogi)return GameTalk(*owned,TableGame::Shogi,situation);
            return false;
        };
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::Shogi,facts,weight,fallback);};
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".shogi.lines.txt",true);
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inShogi)GameSpeak(*owned,line);
        };
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inShogi)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inShogi=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowShogiWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inShogi)
                {
                    Mascot& m=*owned;
                    m.inShogi=false;
                    DropGameWords(m);
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                    std::wstring situation,fallback;
                    if(ShogiAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                }
            Trace(L"%.1f shogi: end",app.clock);
        });
    }

    // docs/HexWar.md: the hex war game against her in its own window, where she sits at the
    // mahjong room's table (off the desktop meanwhile, as at mahjong).
    void OpenHexWar(Mascot& m)
    {
        if(HexWarWindowOpen()){ShowHexWarWindow(m.hwnd,{},{});return;}
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||BlackjackWindowOpen()||OldMaidWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inGomoku||m.inHexWar||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f hexwar: start (%s)",app.clock,model.c_str());
        const DungeonHero face=DungeonHeroOf(m);
        HexWarOpponent her;
        her.name=face.name;
        her.face=face.face;
        her.faceSize=face.faceSize;
        her.bond=app.settings.bond?m.bond.Stage():0;
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        // A game played to its end together brings them closer.
        her.onGameOver=[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inHexWar)AddBond(*owned,BondAction::HexWar);
        };
        her.talk=[model](const std::wstring& situation){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inHexWar)return GameTalk(*owned,TableGame::HexWar,situation);
            return false;
        };
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::HexWar,facts,weight,fallback);};
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".hexwar.lines.txt",true);
        her.progressFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".hexwar.progress.txt",true);
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inHexWar)GameSpeak(*owned,line);
        };
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inHexWar)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inHexWar=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowHexWarWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inHexWar)
                {
                    Mascot& m=*owned;
                    m.inHexWar=false;
                    DropGameWords(m);
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                    std::wstring situation,fallback;
                    if(HexWarAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                }
            Trace(L"%.1f hexwar: end",app.clock);
        });
    }

    // docs/Blackjack.md: blackjack in its own window, she dealing at the mahjong
    // room's table (off the desktop meanwhile, as at mahjong).
    void OpenBlackjack(Mascot& m)
    {
        if(BlackjackWindowOpen()){ShowBlackjackWindow(m.hwnd,{},{});return;}
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||OldMaidWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f blackjack: start (%s)",app.clock,model.c_str());
        const DungeonHero face=DungeonHeroOf(m);
        BlackjackOpponent her;
        her.name=face.name;
        her.face=face.face;
        her.faceSize=face.faceSize;
        her.bond=app.settings.bond?m.bond.Stage():0;
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        // A game played to its end together brings them closer.
        her.onGameOver=[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inBlackjack)AddBond(*owned,BondAction::Blackjack);
        };
        her.talk=[model](const std::wstring& situation){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inBlackjack)return GameTalk(*owned,TableGame::Blackjack,situation);
            return false;
        };
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::Blackjack,facts,weight,fallback);};
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".blackjack.lines.txt",true);
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inBlackjack)GameSpeak(*owned,line);
        };
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inBlackjack)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inBlackjack=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowBlackjackWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inBlackjack)
                {
                    Mascot& m=*owned;
                    m.inBlackjack=false;
                    DropGameWords(m);
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                    std::wstring situation,fallback;
                    if(BlackjackAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                }
            Trace(L"%.1f blackjack: end",app.clock);
        });
    }

    // docs/Poker.md: poker in its own window, she sitting at the mahjong
    // room's table (off the desktop meanwhile, as at mahjong).
    void OpenPoker(Mascot& m)
    {
        if(PokerWindowOpen()){ShowPokerWindow(m.hwnd,{},{});return;}
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||OldMaidWindowOpen()||BlackjackWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||SolitaireWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inOldMaid||m.inBlackjack||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f poker: start (%s)",app.clock,model.c_str());
        const DungeonHero face=DungeonHeroOf(m);
        PokerOpponent her;
        her.name=face.name;
        her.face=face.face;
        her.faceSize=face.faceSize;
        her.bond=app.settings.bond?m.bond.Stage():0;
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        // A game played to its end together brings them closer.
        her.onGameOver=[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inPoker)AddBond(*owned,BondAction::Poker);
        };
        her.talk=[model](const std::wstring& situation){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inPoker)return GameTalk(*owned,TableGame::Poker,situation);
            return false;
        };
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::Poker,facts,weight,fallback);};
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".poker.lines.txt",true);
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inPoker)GameSpeak(*owned,line);
        };
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inPoker)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inPoker=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowPokerWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inPoker)
                {
                    Mascot& m=*owned;
                    m.inPoker=false;
                    DropGameWords(m);
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                    std::wstring situation,fallback;
                    if(PokerAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                }
            Trace(L"%.1f poker: end",app.clock);
        });
    }

    // docs/Forts.md: Three Forts in its own window, she sitting at the mahjong
    // room's table (off the desktop meanwhile, as at mahjong).
    void OpenForts(Mascot& m)
    {
        if(FortsWindowOpen()){ShowFortsWindow(m.hwnd,{},{});return;}
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||OldMaidWindowOpen()||BlackjackWindowOpen()||PokerWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inOldMaid||m.inBlackjack||m.inPoker||m.inChess||m.inSolitaire||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f forts: start (%s)",app.clock,model.c_str());
        const DungeonHero face=DungeonHeroOf(m);
        FortsOpponent her;
        her.name=face.name;
        her.face=face.face;
        her.faceSize=face.faceSize;
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        // A game played to its end together brings them closer.
        her.onGameOver=[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inForts)AddBond(*owned,BondAction::Forts);
        };
        her.talk=[model](const std::wstring& situation){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inForts)return GameTalk(*owned,TableGame::Forts,situation);
            return false;
        };
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::Forts,facts,weight,fallback);};
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".forts.lines.txt",true);
        // How hard she plays and the cards collected follow the user, not the character.
        if(wchar_t base[MAX_PATH];!app.diagnostic&&GetEnvironmentVariableW(L"LOCALAPPDATA",base,MAX_PATH))
        {
            her.strengthFile=(std::filesystem::path(base)/L"MikuMikuDesktopPerch"/L"forts.strength.txt").wstring();
            her.collectionFile=(std::filesystem::path(base)/L"MikuMikuDesktopPerch"/L"forts.collection.txt").wstring();
        }
        if(!app.fortsStrength.empty())her.strengthFile=app.fortsStrength;
        if(!app.fortsCollection.empty())her.collectionFile=app.fortsCollection;
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inForts)GameSpeak(*owned,line);
        };
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inForts)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inForts=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowFortsWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inForts)
                {
                    Mascot& m=*owned;
                    m.inForts=false;
                    DropGameWords(m);
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                    std::wstring situation,fallback;
                    if(FortsAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                }
            Trace(L"%.1f forts: end",app.clock);
        });
    }

    // docs/GinRummy.md: gin rummy in its own window, she sitting at the mahjong
    // room's table (off the desktop meanwhile, as at mahjong).
    void OpenGinRummy(Mascot& m)
    {
        if(GinRummyWindowOpen()){ShowGinRummyWindow(m.hwnd,{},{});return;}
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||OldMaidWindowOpen()||BlackjackWindowOpen()||PokerWindowOpen()||PageOneWindowOpen()||BlockTowerWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inOldMaid||m.inBlackjack||m.inPoker||m.inPageOne||m.inBlockTower||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f ginrummy: start (%s)",app.clock,model.c_str());
        const DungeonHero face=DungeonHeroOf(m);
        GinRummyOpponent her;
        her.name=face.name;
        her.face=face.face;
        her.faceSize=face.faceSize;
        her.bond=app.settings.bond?m.bond.Stage():0;
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        // A game played to its end together brings them closer.
        her.onGameOver=[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inGinRummy)AddBond(*owned,BondAction::GinRummy);
        };
        her.talk=[model](const std::wstring& situation){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inGinRummy)return GameTalk(*owned,TableGame::GinRummy,situation);
            return false;
        };
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::GinRummy,facts,weight,fallback);};
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".ginrummy.lines.txt",true);
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inGinRummy)GameSpeak(*owned,line);
        };
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inGinRummy)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inGinRummy=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowGinRummyWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inGinRummy)
                {
                    Mascot& m=*owned;
                    m.inGinRummy=false;
                    DropGameWords(m);
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                    std::wstring situation,fallback;
                    if(GinRummyAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                }
            Trace(L"%.1f ginrummy: end",app.clock);
        });
    }

    // docs/PageOne.md: Page One in its own window, she sitting at the mahjong
    // room's table (off the desktop meanwhile, as at mahjong).
    void OpenPageOne(Mascot& m)
    {
        if(PageOneWindowOpen()){ShowPageOneWindow(m.hwnd,{},{});return;}
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||OldMaidWindowOpen()||BlackjackWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inOldMaid||m.inBlackjack||m.inPoker||m.inGinRummy||m.inBlockTower||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f pageone: start (%s)",app.clock,model.c_str());
        const DungeonHero face=DungeonHeroOf(m);
        PageOneOpponent her;
        her.name=face.name;
        her.face=face.face;
        her.faceSize=face.faceSize;
        her.bond=app.settings.bond?m.bond.Stage():0;
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        // A game played to its end together brings them closer.
        her.onGameOver=[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inPageOne)AddBond(*owned,BondAction::PageOne);
        };
        her.talk=[model](const std::wstring& situation){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inPageOne)return GameTalk(*owned,TableGame::PageOne,situation);
            return false;
        };
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::PageOne,facts,weight,fallback);};
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".pageone.lines.txt",true);
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inPageOne)GameSpeak(*owned,line);
        };
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inPageOne)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inPageOne=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowPageOneWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inPageOne)
                {
                    Mascot& m=*owned;
                    m.inPageOne=false;
                    DropGameWords(m);
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                    std::wstring situation,fallback;
                    if(PageOneAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                }
            Trace(L"%.1f pageone: end",app.clock);
        });
    }

    // docs/BlockTower.md: Page One in its own window, she sitting at the mahjong
    // room's table (off the desktop meanwhile, as at mahjong).
    void OpenBlockTower(Mascot& m)
    {
        if(BlockTowerWindowOpen()){ShowBlockTowerWindow(m.hwnd,{},{});return;}
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||OldMaidWindowOpen()||BlackjackWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||PageOneWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inOldMaid||m.inBlackjack||m.inPoker||m.inGinRummy||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f blocktower: start (%s)",app.clock,model.c_str());
        const DungeonHero face=DungeonHeroOf(m);
        BlockTowerOpponent her;
        her.name=face.name;
        her.face=face.face;
        her.faceSize=face.faceSize;
        her.bond=app.settings.bond?m.bond.Stage():0;
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        // A game played to its end together brings them closer.
        her.onGameOver=[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inBlockTower)AddBond(*owned,BondAction::BlockTower);
        };
        her.talk=[model](const std::wstring& situation){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inBlockTower)return GameTalk(*owned,TableGame::BlockTower,situation);
            return false;
        };
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::BlockTower,facts,weight,fallback);};
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".blocktower.lines.txt",true);
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inBlockTower)GameSpeak(*owned,line);
        };
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inBlockTower)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inBlockTower=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowBlockTowerWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inBlockTower)
                {
                    Mascot& m=*owned;
                    m.inBlockTower=false;
                    DropGameWords(m);
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                    std::wstring situation,fallback;
                    if(BlockTowerAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                }
            Trace(L"%.1f blocktower: end",app.clock);
        });
    }

    // docs/Chess.md: chess in its own window, she sitting at the mahjong
    // room's table (off the desktop meanwhile, as at mahjong).
    void OpenChess(Mascot& m)
    {
        if(ChessWindowOpen()){ShowChessWindow(m.hwnd,{},{});return;}
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||OldMaidWindowOpen()||BlackjackWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inOldMaid||m.inBlackjack||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f chess: start (%s)",app.clock,model.c_str());
        const DungeonHero face=DungeonHeroOf(m);
        ChessOpponent her;
        her.name=face.name;
        her.face=face.face;
        her.faceSize=face.faceSize;
        her.bond=app.settings.bond?m.bond.Stage():0;
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        // A game played to its end together brings them closer.
        her.onGameOver=[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inChess)AddBond(*owned,BondAction::Chess);
        };
        her.talk=[model](const std::wstring& situation){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inChess)return GameTalk(*owned,TableGame::Chess,situation);
            return false;
        };
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::Chess,facts,weight,fallback);};
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".chess.lines.txt",true);
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inChess)GameSpeak(*owned,line);
        };
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inChess)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inChess=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowChessWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inChess)
                {
                    Mascot& m=*owned;
                    m.inChess=false;
                    DropGameWords(m);
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                    std::wstring situation,fallback;
                    if(ChessAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                }
            Trace(L"%.1f chess: end",app.clock);
        });
    }

    // docs/OldMaid.md: Old Maid in its own window, she at the mahjong room's
    // table (off the desktop meanwhile, as at mahjong).
    void OpenOldMaid(Mascot& m)
    {
        if(OldMaidWindowOpen()){ShowOldMaidWindow(m.hwnd,{},{});return;}
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||BlackjackWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen()||m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inBlackjack||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)return;
        const std::wstring model=m.modelPath;
        Trace(L"%.1f oldmaid: start (%s)",app.clock,model.c_str());
        const DungeonHero face=DungeonHeroOf(m);
        OldMaidOpponent her;
        her.name=face.name;
        her.face=face.face;
        her.faceSize=face.faceSize;
        her.bond=app.settings.bond?m.bond.Stage():0;
        her.model=&m.model;
        her.toonDir=app.settings.toonDir;
        her.edgeScale=app.settings.edgeScale;
        her.msaa=std::min(app.settings.msaa,4);
        her.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        her.light=app.settings.dungeonLight;
        her.linesFile=app.diagnostic?std::wstring():CharacterDataFile(m.modelPath,L".oldmaid.txt",true);
        her.styleKey=m.character.name+L"\n"+m.character.persona;
        her.ownLinesFile=OwnLinesFile(m.modelPath);
        her.speak=[model](const std::wstring& line){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inOldMaid)GameSpeak(*owned,line);
        };
        // A game played to its end together brings them closer.
        her.onGameOver=[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inOldMaid)AddBond(*owned,BondAction::OldMaid);
        };
        her.talk=[model](const std::wstring& situation){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inOldMaid)return GameTalk(*owned,TableGame::OldMaid,situation);
            return false;
        };
        her.onEvent=[](const std::wstring& facts,int weight,const std::wstring& fallback){WatchersHear(TableGame::OldMaid,facts,weight,fallback);};
        her.prefetch=[model](const std::wstring& ask){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inOldMaid)return PrefetchLines(*owned,ask);
            return false;
        };
        EnterGame(m);
        m.inOldMaid=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowOldMaidWindow(m.hwnd,her,[model]{
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inOldMaid)
                {
                    Mascot& m=*owned;
                    m.inOldMaid=false;
                    DropGameWords(m);
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                    std::wstring situation,fallback;
                    if(OldMaidAfterword(situation,fallback))SpeakFirst(m,situation,fallback);
                }
            Trace(L"%.1f oldmaid: end",app.clock);
        });
    }

    void OpenDungeon(Mascot& m)
    {
        if(m.inMahjong||MahjongWindowOpen()||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||AirHockeyWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||BlackjackWindowOpen()||OldMaidWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||ChessWindowOpen()||SolitaireWindowOpen()||m.inForts||m.inRuins||m.inGolf||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen())return;
        if(DungeonWindowOpen()||app.diagnostic){ShowDungeonWindow(m.hwnd,{},{});return;}
        const std::wstring model=m.modelPath;
        Trace(L"%.1f dungeon: start (%s)",app.clock,model.c_str());
        DungeonHero hero=DungeonHeroOf(m);
        hero.model=&m.model;
        hero.toonDir=app.settings.toonDir;
        hero.edgeScale=app.settings.edgeScale;
        // As rich as the desktop is drawn, but no more than 4x MSAA and 1024 textures (she is
        // smaller there); light when the settings say so.
        hero.msaa=std::min(app.settings.msaa,4);
        hero.maxTexture=app.settings.maxTextureSize>0?std::min(static_cast<unsigned>(app.settings.maxTextureSize),1024u):1024u;
        hero.light=app.settings.dungeonLight;
        hero.bond=app.settings.bond?m.bond.Stage():0;
        hero.recordPath=CharacterDataFile(model,L".dungeon.txt",true);
        hero.shutter=app.settings.shutterSound;
        hero.talk=[model](const std::wstring& situation){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inDungeon)return DungeonTalk(*owned,situation);
            return false;
        };
        hero.chat=[model](const std::wstring& said,const std::wstring& facts,const std::vector<std::pair<bool,std::wstring>>& before){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inDungeon)return DungeonChat(*owned,said,facts,before);
            return false;
        };
        // She goes into the dungeon: off the desktop, standing, looking where her model faces.
        EnterGame(m);
        m.inDungeon=true;
        ShowWindow(m.hwnd,SW_HIDE);
        ShowDungeonWindow(m.hwnd,hero,[model](const DungeonResult& r){
            for(const auto& owned:app.mascots)
                if(owned->modelPath==model&&owned->inDungeon)
                {
                    Mascot& m=*owned;
                    m.inDungeon=false;
                    // Her last word there, if still coming, is not carried onto the desktop.
                    if(m.gameLine)
                    {
                        m.gameLine=m.gameChat=false;
                        if(m.chat)m.chat->Cancel();
                        m.chatRequest=0;
                        if(m.voice)m.voice->CancelAll();
                        m.speech.Reset();
                    }
                    m.bubble.Hide();
                    // Back to walking as on the desktop, standing where she was.
                    m.model.SetFacingWalk(false);
                    m.model.SetActivity(Activity::Idle);
                    m.model.TakeRootDelta();
                    if(!app.paused)ShowWindow(m.hwnd,SW_SHOWNOACTIVATE);
                    // An adventure together, and each campfire shared, bring them closer.
                    if(r.turns>=30)AddBond(m,BondAction::Dungeon);
                    for(int i=0;i<r.rested;++i)AddBond(m,BondAction::Dungeon);
                }
            const bool record=r.deepest;
            Trace(L"%.1f dungeon: floor %d, %s, %d defeated, %d turns, %d titles",app.clock,r.floor,r.died?L"defeated":L"came back",r.kills,r.turns,static_cast<int>(r.titles.size()));
            const std::wstring floor=std::to_wstring(r.floor),kills=std::to_wstring(r.kills);
            std::wstring line=r.died?Fmt(T(L"うう、{0}階でやられちゃった…。次はもっと深くまで行こうね。",L"Ugh, I got beaten on floor {0}... Let's go deeper next time."),{floor})
                                    :Fmt(T(L"ただいま！{0}階まで行ってきたよ。",L"I'm back! We made it to floor {0}."),{floor});
            if(record)line+=T(L"いちばん深くまで行けた！",L" That's our deepest yet!");
            std::wstring titles;
            for(const auto& t:r.titles)titles+=(titles.empty()?L"":T(L"、",L", "))+(English()?L"\""+t+L"\"":L"「"+t+L"」");
            if(!titles.empty())line+=Fmt(T(L"称号{0}ももらえたよ。",L" We got the title {0}, too."),{titles});
            std::wstring facts=Fmt(r.died?T(L"話し相手と一緒にダンジョンを冒険して、{0}階でモンスターにやられてデスクトップに戻ってきました（倒したモンスター{1}匹）",
                                                  L"You explored the dungeon with the person you talk with and were beaten on floor {0}, back on the desktop now ({1} monsters defeated)")
                                                :T(L"話し相手と一緒にダンジョンを冒険して、{0}階まで行ってデスクトップに戻ってきました（倒したモンスター{1}匹）",
                                                  L"You explored the dungeon with the person you talk with, reached floor {0} and came back to the desktop ({1} monsters defeated)"),
                                         {floor,kills})+(record?T(L"。これまででいちばん深い階です",L". It is the deepest you have been"):L"");
            if(r.daily)facts+=T(L"。今日だけのダンジョンでした",L". It was today's dungeon");
            if(!titles.empty())facts+=Fmt(T(L"。称号{0}を手に入れました",L". You earned the title {0}"),{titles});
            app.notices.push_back({line,facts,model,{}});
        });
    }

    // The album's hot key, on the control window (docs/Album.md). False if another program
    // has it already.
    bool RegisterAlbumHotkey()
    {
        UnregisterHotKey(app.hwnd,1);
        const int key=app.settings.albumHotkey;
        if(!key||app.diagnostic)return true;
        const UINT flags=HIBYTE(key);
        const UINT modifiers=((flags&HOTKEYF_SHIFT)?MOD_SHIFT:0)|((flags&HOTKEYF_CONTROL)?MOD_CONTROL:0)|((flags&HOTKEYF_ALT)?MOD_ALT:0);
        const bool ok=RegisterHotKey(app.hwnd,1,modifiers|MOD_NOREPEAT,LOBYTE(key))!=FALSE;
        Trace(L"%.1f album: hot key 0x%04x %s",app.clock,key,ok?L"registered":L"taken by another program");
        return ok;
    }

    // Long at the computer without a break (five minutes away counts as one): a break is
    // suggested, then again after as long once more. Not in focus mode, which has its own.
    void UpdateRest()
    {
        if(app.diagnostic)return;
        const double idle=InputIdleSeconds();
        if(idle>=5*60){app.activeSince=-1;return;}
        if(app.activeSince<0){app.activeSince=app.clock-idle;app.nextRestAt=-1;}
        const int every=app.settings.restMinutes;
        if(every<=0||app.focus.on||app.paused)return;
        const double due=app.nextRestAt>=0?app.nextRestAt:app.activeSince+every*60.0;
        if(app.clock<due)return;
        app.nextRestAt=app.clock+every*60.0;
        const int used=static_cast<int>((app.clock-app.activeSince)/60+0.5)*60;
        app.notices.push_back({
            Fmt(T(L"{0}、休まずにパソコンを使ってるよ。少し休憩しない？目を休めたり、体を伸ばしたりしよう。",
                  L"You've been at the computer for {0} without a break. How about a short rest? Rest your eyes, stretch a little."),{DurationText(used)}),
            Fmt(T(L"話し相手が{0}ほど、休まずにパソコンを使い続けています。少し休憩するよう、やさしくすすめて",
                  L"The person you talk with has been using the computer for about {0} without a break. Gently suggest a short rest"),{DurationText(used)})});
    }

    // Anti-aliasing asked for but turned off for an old Intel graphics driver (see
    // MascotRenderer::OldDriver): one character tells the user to update it, once per driver.
    void MaybeTellOldDriver()
    {
        if(app.diagnostic||app.clock<10||app.mascots.empty()||app.settings.msaa<=1||!app.notices.empty())return;
        const std::wstring& driver=app.mascots.front()->renderer.OldDriver();
        if(driver.empty()||app.settings.oldDriverTold==driver||InputIdleSeconds()>90)return;
        app.settings.oldDriverTold=driver;
        app.settings.Save(app.settingsPath);
        Trace(L"%.1f old graphics driver %s: telling",app.clock,driver.c_str());
        app.notices.push_back({
            T(L"グラフィックドライバが古いみたいだから、私が消えちゃわないようにアンチエイリアスを切っておいたよ。インテルのサイトからドライバを更新してみてね。",
              L"Your graphics driver looks old, so I turned anti-aliasing off so I wouldn't vanish. Try updating it from Intel's website."),
            Fmt(T(L"このパソコンのインテルのグラフィックドライバ（{0}）が古いため、あなたの姿が消えないようにアンチエイリアスを自動で切りました。話し相手に、グラフィックドライバを更新するとよいと伝えて",
                  L"This computer's Intel graphics driver ({0}) is old, so anti-aliasing was turned off so that you don't vanish. Tell the person you talk with that updating the graphics driver would be good"),
                {driver.substr(driver.find(L' ')+1)})});   // the version, without the GPU's id
    }

    // To-dos due tomorrow, today or already: told once a day, when the user is at the computer
    // (in the morning, the morning summary tells them; in focus mode, at a break).
    void UpdateDeadlines()
    {
        if(app.diagnostic||app.clock<20||!app.notices.empty())return;
        SYSTEMTIME local{};
        GetLocalTime(&local);
        if(local.wHour<7||(app.settings.morningSummary&&local.wHour<10)||InputIdleSeconds()>90||(app.focus.on&&!app.focus.resting))return;
        const std::int64_t now=Now();
        const auto items=DeadlinesToTell(now);
        if(items.empty())return;
        std::vector<std::wstring> labels;
        for(const TodoItem* t:items)labels.push_back(TodoLabel(*t,now));
        MarkDeadlinesTold(now);
        app.notices.push_back({
            Fmt(T(L"やることの期限が近いよ。{0}。",L"Deadlines coming up: {0}."),{Listing(labels)}),
            Fmt(T(L"やることリストの期限が近づいています：{0}。忘れないよう知らせて",L"Deadlines on the to-do list are close: {0}. Remind them so they don't forget"),{Listing(labels)})});
    }

    // What she says of an event: it starts in some minutes, or has started.
    App::Notice EventNotice(const std::wstring& title,std::int64_t start,std::int64_t now)
    {
        App::Notice n;
        const std::wstring clock=TimeText(start,now);
        if(start>now)
        {
            const std::wstring minutes=std::to_wstring(std::max<std::int64_t>(1,(start-now+30)/60));
            n.line=Fmt(T(L"あと{0}分で{1}だよ（{2}から）。",L"{1} starts in {0} minutes ({2})."),{minutes,Quoted(title),clock});
            n.facts=Fmt(T(L"カレンダーの予定{0}が、あと{1}分（{2}）で始まります。そのことを知らせて",L"The calendar event {0} starts in {1} minutes ({2}). Let them know"),{Quoted(title),minutes,clock});
        }
        else
        {
            n.line=Fmt(T(L"{0}は、{1}から始まってるよ。",L"{0} started at {1}."),{Quoted(title),clock});
            n.facts=Fmt(T(L"カレンダーの予定{0}は、{1}にもう始まっています。そのことを知らせて",L"The calendar event {0} already started at {1}. Let them know"),{Quoted(title),clock});
        }
        n.eventTitle=title;
        n.eventStart=start;
        return n;
    }

    // Every half hour (with its address set), the calendar is read again; a few minutes before
    // an event (not all-day ones), she says so.
    void UpdateCalendar()
    {
        if(app.diagnostic||app.settings.calendarAddress.empty())return;
        if(app.clock>=app.nextCalendarFetch)
        {
            app.nextCalendarFetch=app.clock+30*60;
            if(!app.calendar)app.calendar=std::make_unique<CalendarFeed>(app.hwnd);
            app.calendar->Fetch(app.settings.calendarAddress,false);
        }
        const int lead=app.settings.calendarLeadMinutes;
        if(lead<=0)return;
        const std::int64_t now=Now();
        for(const CalendarEvent& e:app.events)
        {
            if(e.allDay||e.start<=now||e.start-now>lead*60||app.eventsTold.count(e.key))continue;
            app.eventsTold.insert(e.key);
            app.notices.push_back(EventNotice(e.title,e.start,now));
        }
        // Those answered 5分後に: told again, as long as the event is not long past.
        for(size_t i=0;i<app.snoozedEvents.size();)
        {
            if(app.clock<app.snoozedEvents[i].at){++i;continue;}
            const App::Snoozed s=app.snoozedEvents[i];
            app.snoozedEvents.erase(app.snoozedEvents.begin()+i);
            if(s.start>now-30*60)app.notices.push_back(EventNotice(s.title,s.start,now));
        }
    }

    void OnCalendarFetched(CalendarResult* fetched)
    {
        std::unique_ptr<CalendarResult> result(fetched);
        if(app.settings.calendarAddress.empty())return;   // taken off meanwhile
        // Never the address in the log: only what came of it.
        Trace(L"%.1f calendar: %s",app.clock,result->error.empty()?(std::to_wstring(result->events.size())+L" events").c_str():result->error.c_str());
        if(!result->error.empty())
        {
            if(result->report)ShowMessage(T(L"Googleカレンダーを読み込めませんでした。\n\n",L"Could not read Google Calendar.\n\n")+result->error,MB_ICONWARNING);
            return;   // the events read last time stay
        }
        app.events=std::move(result->events);
        if(result->report)
        {
            const std::int64_t now=Now();
            const size_t soon=EventLabels(now,DayEnd(DayEnd(now)+3600),1000).size();
            app.notices.push_back({
                Fmt(T(L"Googleカレンダーを読み込んだよ。今日と明日の予定は{0}件だね。",L"I've read your Google Calendar: {0} events today and tomorrow."),{std::to_wstring(soon)}),
                Fmt(T(L"話し相手のGoogleカレンダーを読み込めるようになりました（今日と明日の予定は{0}件）。これからは予定の前に知らせます",
                      L"You can now read their Google Calendar ({0} events today and tomorrow). From now on you will tell them before events"),{std::to_wstring(soon)})});
        }
    }

    // The first morning greeting tells today's reminders and to-dos (with them, the greeting
    // is this, in place of the usual one; without the LLM, in fixed words).
    void MaybeMorningSummary()
    {
        if(!app.settings.morningSummary||app.clock<8||app.diagnostic||app.banter.stage!=App::Banter::Stage::None)return;
        SYSTEMTIME now{};
        GetLocalTime(&now);
        if(now.wHour<5||now.wHour>=10||InputIdleSeconds()>90)return;
        wchar_t key[40]{};
        swprintf_s(key,L"%04d-%02d-%02d morning",now.wYear,now.wMonth,now.wDay);
        if(app.settings.lastGreeting==key)return;
        std::wstring line,facts;
        if(!TodaySummary(line,facts))return;   // the usual greeting, if any
        Mascot* m=PickTeller(0);
        if(!m)return;
        app.settings.lastGreeting=key;
        app.settings.Save(app.settingsPath);
        app.nextChatterAt=std::max(app.nextChatterAt,app.clock+20*60);
        Trace(L"%.1f morning: %s",app.clock,line.c_str());
        MarkDeadlinesTold(Now());
        if(ChatReady(*m,false))
            SpeakFirst(*m,T(L"朝です。話し相手がパソコンを使い始めました。朝のあいさつをして、今日の予定を伝えて。",
                            L"It is morning. The person you talk with has started using the computer. Say good morning, and tell them today's plans. ")+facts,
                       T(L"おはよう！",L"Good morning! ")+line);
        else SayFixed(*m,T(L"おはよう！",L"Good morning! ")+line);
    }

    // Once the conversation has paused (or grown long), ask the LLM what in it is worth
    // remembering. It runs in the background on its own request, never during a reply.
    void MaybeMemorize(Mascot& m)
    {
        if(!app.settings.chatMemory||m.unmemorized.empty()||app.settings.chatModel.empty())return;
        if((m.chat&&m.chat->Busy())||(m.memoryChat&&m.memoryChat->Busy()))return;
        if(app.clock-m.lastReplyAt<20&&m.unmemorized.size()<8)return;
        if(!CheckLocalEndpoint(app.settings.chatEndpoint).empty()){m.unmemorized.clear();return;}
        if(!m.memoryChat)m.memoryChat=std::make_unique<LocalChat>(m.hwnd);
        const std::wstring& name=m.character.name;
        const std::wstring partner=app.settings.userName.empty()?std::wstring(T(L"話し相手",L"the user"))
                                                                 :Fmt(T(L"話し相手（{0}）",L"the user ({0})"),{app.settings.userName});
        std::wstring dialogue;
        for(const auto& said:m.unmemorized)dialogue+=(said.role==L"user"?std::wstring(T(L"話し相手：",L"User: ")):name+T(L"：",L": "))+said.content+L"\n";
        std::wstring known;
        for(const auto& e:m.memory.Entries())known+=L"- "+e.text+L"\n";
        if(known.size()>3000)known=known.substr(known.size()-3000);
        SYSTEMTIME now{};
        GetLocalTime(&now);
        wchar_t today[32]{};
        swprintf_s(today,English()?L"%04d-%02d-%02d":L"%d年%d月%d日",now.wYear,now.wMonth,now.wDay);
        std::vector<ChatMessage> messages;
        messages.push_back({L"system",T(L"あなたは会話の記録係です。指示されたことだけを、指示された形で書きます。",
                                        L"You keep the record of conversations. You write only what you are asked, in the form asked.")});
        if(English())messages.push_back({L"user",
            L"Below is a conversation between \""+name+L"\" and "+partner+L". Today is "+today+L".\n"
            L"Write down new things about the user that \""+name+L"\" should remember in future conversations.\n"
            L"What to remember: what the user likes and dislikes, plans and events, family and pets, work, school and hobbies, promises between the two, "
            L"and anything the user asked to be remembered.\n"
            L"How to write:\n"
            L"- One per line, a short sentence with its subject, like \"The user ...\", three at most.\n"
            L"- Turn \"tomorrow\", \"next week\" and the like into dates, from today's date.\n"
            L"- Do not write greetings, passing small talk, or what "+name+L" said.\n"
            L"- Do not repeat what is already remembered.\n"
            L"- If there is nothing to write, write only \"none\".\n\n"
            L"Already remembered:\n"+(known.empty()?std::wstring(L"(nothing yet)\n"):known)+L"\n"
            L"Conversation:\n"+dialogue});
        else messages.push_back({L"user",
            L"次は「"+name+L"」と"+partner+L"の会話です。今日は"+today+L"です。\n"
            L"この先の会話で「"+name+L"」が覚えておくとよい、話し相手についての新しいことを書き出してください。\n"
            L"覚えること：話し相手の好きなもの・苦手なもの、予定や出来事、家族やペット、仕事や学校や趣味、二人の約束、話し相手が「覚えておいて」と言ったこと。\n"
            L"書き方：\n"
            L"・1行に1つ、「話し相手は〜」のように主語をつけた短い一文で、多くても3つまで。\n"
            L"・「明日」「来週」などは今日の日付をもとに日付に直す。\n"
            L"・あいさつ、その場かぎりの雑談、"+name+L"自身の発言は書かない。\n"
            L"・すでに覚えていることと同じ内容は書かない。\n"
            L"・書くことがなければ「なし」とだけ書く。\n\n"
            L"すでに覚えていること：\n"+(known.empty()?std::wstring(L"（まだない）\n"):known)+L"\n"
            L"会話：\n"+dialogue});
        m.unmemorized.clear();
        m.memoryReply.clear();
        m.memoryRequest=m.memoryChat->Start(app.settings.chatEndpoint,app.settings.chatModel,std::move(messages));
        Trace(L"%.1f memory: request %d",app.clock,m.memoryRequest);
    }

    void OnMemoryDone(Mascot& m,const std::wstring& error)
    {
        Trace(L"%.1f memory: done %s",app.clock,error.c_str());
        if(!error.empty())return;   // the exchanges are dropped: nothing to retry with later
        bool added=false;
        std::wstringstream lines(CleanReply(m.memoryReply+L"\n"));
        for(std::wstring line;std::getline(lines,line);)
        {
            // Bullets and numbering the model adds anyway.
            const size_t start=line.find_first_not_of(L" \t\r-*・•●0123456789.．)）、");
            if(start==std::wstring::npos)continue;
            line=line.substr(start);
            while(!line.empty()&&std::iswspace(line.back()))line.pop_back();
            if(line.empty()||line.find(L"なし")==0||_wcsnicmp(line.c_str(),L"none",4)==0||line.size()>CharacterMemory::MaxLength)continue;
            if(line.back()==L'：'||line.back()==L':')continue;   // a heading
            if(m.memory.Add(line,TodayDate())){added=true;Trace(L"%.1f memory: + %s",app.clock,line.c_str());}
        }
        if(added)
        {
            m.memory.Save();
            RefreshMemoryWindow();
        }
    }

    // Per frame: the bubble follows the head (its tail points at the top of the head) and the
    // mouth moves while the text is being revealed.
    void UpdateChatBubble(Mascot& m,double dt)
    {
        if(!m.bubble.Visible())
        {
            if(m.speech.Active())m.speech.Reset();
            m.model.SetMouth({},false);
            return;
        }
        m.speech.Tick(dt);
        if(m.speech.Active())m.bubble.SetReveal(m.speech.RevealedChars());
        // Clear of the other characters (head to feet, about a shoulder's width each way) and
        // of their bubbles that came up earlier (a later one makes room, never both).
        std::vector<RECT> avoid;
        for(const auto& owned:app.mascots)
        {
            Mascot& other=*owned;
            if(&other==&m)continue;
            const RECT f=FrameRect(other);
            const double unit=ModelHeightPixels(other),cx=CenterX(other);
            LONG top=f.top;
            if(std::array<float,3> head{};other.model.HeadPosition(head))top=f.top+other.renderer.Project(head).y-static_cast<LONG>(unit*0.12);
            avoid.push_back({static_cast<LONG>(cx-unit*0.18),top,static_cast<LONG>(cx+unit*0.18),static_cast<LONG>(FeetLine(other))});
            if(RECT bubble{};other.bubble.Placed(bubble)&&other.bubble.Age()>m.bubble.Age())avoid.push_back(bubble);
        }
        m.bubble.SetAvoid(std::move(avoid));
        const RECT r=FrameRect(m);
        const double unit=ModelHeightPixels(m);
        POINT anchor{(r.left+r.right)/2,r.top};
        if(std::array<float,3> head{};m.model.HeadPosition(head))
        {
            const POINT h=m.renderer.Project(head);
            anchor={r.left+h.x,r.top+h.y-static_cast<LONG>(unit*0.13)};
        }
        m.bubble.Tick(dt,anchor,static_cast<int>(unit*0.08),WorkAreaOfWindow(m),app.paused);
        m.model.SetMouth(m.speech.Mouth(),m.speech.Speaking()&&!app.paused);
        // A line said to the end (not one cut off by the next): the programs listening hear it.
        const bool talking=m.speech.Speaking()||m.bubble.Talking();
        if(m.talking&&!talking)Emit("spoke",m,"\"text\":"+Net::JsonString(m.bubble.Text()));
        m.talking=talking;
    }

    // A model can be on the desktop once (its persona and memory are kept per model), and must
    // load as a humanoid: checked before anything is replaced.
    bool ModelUsable(const std::wstring& path)
    {
        for(const auto& c:app.settings.characters)
            if(_wcsicmp(c.modelPath.c_str(),path.c_str())==0)
            {
                ShowMessage(T(L"このモデルは、すでにデスクトップにいます。",L"This model is already on the desktop."),MB_ICONINFORMATION);
                return false;
            }
        MascotModel probe;
        std::wstring error;
        if(!probe.Load(path,{},false,app.settings.physicsFps,error))
        {
            ShowMessage(error,MB_ICONWARNING);
            return false;
        }
        return true;
    }

    // The menu's reset: the motion playing over what she does fades out (an opened one waiting
    // to start no longer does), and hair and skirt ease back to their modelled shape.
    void ResetPose(Mascot& m)
    {
        m.motionRequested=false;
        m.model.ResetPose();
        Trace(L"%.1f reset pose and physics",app.clock);
    }

    // ---- Visiting (a prototype; Visit.hpp) ------------------------------------------------

    bool InGame(const Mascot& m)
    {
        return m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||
               m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf;
    }

    // listen: where to wait ("50505", "127.0.0.1:50505"); otherwise the address to join.
    // code: the pairing code (empty within the home: Link::HomeCode; tests may give one).
    void StartVisit(bool listen,const std::wstring& address,const std::wstring& code)
    {
        if(app.mascots.empty())return;
        Mascot& me=*app.mascots.front();
        if(!visit.link)visit.link=std::make_unique<Visit::Link>();
        visit.link->SetVideo(Visit::VideoAvailable());
        std::wstring error;
        const std::wstring name=me.character.name.empty()?me.model.ModelName():me.character.name;
        const bool ok=listen?visit.link->Listen(address,code,name,error):visit.link->Join(address,code,name,error);
        if(!ok){me.bubble.ShowNotice(error);return;}
        visit.told=visit.link->State();
        visit.lastAt=-1;
        visit.number=0;
        if(listen)me.bubble.ShowNotice(Fmt(T(L"{0} で待っています。家の中のパソコンから「遊びに行く」で来られます。",L"Waiting on {0}. Others in the home can come with \"Go visiting\"."),
                                           {visit.link->Where()}));
    }

    // ---- Games together: Reversi, gomoku, shogi, chess ----------------------------------
    // Messages: what (GameOp), then for an invitation the game and whether the inviter starts,
    // for an acceptance the game, for a move the game's own few bytes (Reversi: the square as
    // the sender numbers it; GameRemote.hpp for the others).
    enum GameOp:std::uint8_t {GameInvite=1,GameAccept,GameDecline,GameMove,GameAgain,GameLeave};

    std::wstring GameTitle(std::uint8_t game)
    {
        switch(game)
        {
        case GameOthello:return T(L"リバーシ",L"Reversi");
        case GameGomoku:return T(L"五目並べ",L"Gomoku");
        case GameShogi:return T(L"将棋",L"Shogi");
        case GameChess:return T(L"チェス",L"Chess");
        case GameMahjong:return T(L"麻雀（二人打ち）",L"Mahjong (two players)");
        case GameForts:return T(L"三つの砦",L"Three Forts");
        case GameHanafuda:return T(L"花札（こいこい）",L"Hanafuda (koi-koi)");
        case GameOldMaid:return T(L"ババ抜き",L"Old Maid");
        case GamePageOne:return T(L"ページワン",L"Page One");
        case GameGinRummy:return T(L"ジンラミー",L"Gin rummy");
        case GamePoker:return T(L"ポーカー",L"Poker");
        }
        return {};
    }

    std::uint8_t GameByName(const std::wstring& name)
    {
        if(name==L"othello")return GameOthello;
        if(name==L"gomoku")return GameGomoku;
        if(name==L"shogi")return GameShogi;
        if(name==L"chess")return GameChess;
        if(name==L"mahjong")return GameMahjong;
        if(name==L"forts")return GameForts;
        if(name==L"hanafuda")return GameHanafuda;
        if(name==L"oldmaid")return GameOldMaid;
        if(name==L"pageone")return GamePageOne;
        if(name==L"ginrummy")return GameGinRummy;
        if(name==L"poker")return GamePoker;
        return 0;
    }

    void SendGame(std::initializer_list<std::uint8_t> bytes)
    {
        if(visit.link)visit.link->SendGame(std::vector<std::uint8_t>(bytes));
    }

    // Anything that keeps the board from opening: another game's window, or ours away.
    bool GameBusy()
    {
        if(TableTennisWindowOpen()||BowlingWindowOpen()||MahjongWindowOpen()||HanafudaWindowOpen()||OthelloWindowOpen()||GomokuWindowOpen()||ShogiWindowOpen()||HexWarWindowOpen()||
           BlackjackWindowOpen()||OldMaidWindowOpen()||PokerWindowOpen()||GinRummyWindowOpen()||BlockTowerWindowOpen()||PageOneWindowOpen()||ChessWindowOpen()||
           SolitaireWindowOpen()||DungeonWindowOpen()||AirHockeyWindowOpen()||FortsWindowOpen()||RuinsWindowOpen()||GolfWindowOpen())return true;
        for(const auto& m:app.mascots)if(InGame(*m))return true;
        return false;
    }

    // Our character's face drawn sharp for their name plates: her model seen from the front,
    // close round her head, in a hidden window of its own (side pixels square; false when it
    // could not be drawn). Done once a visit, when the line is up.
    bool RenderOwnFace(Mascot& m,int side,std::vector<std::uint8_t>& face)
    {
        std::array<float,3> head{};
        if(!m.model.HeadPosition(head))return false;
        HWND hidden=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,L"STATIC",L"",WS_POPUP,0,0,side,side,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!hidden)return false;
        bool ok=false;
        {
            MascotRenderer r;
            std::wstring error;
            if(r.Initialize(hidden,static_cast<unsigned>(side),static_cast<unsigned>(side),app.settings.msaa,false,error)&&
               r.LoadModel(m.model,app.settings.toonDir,static_cast<unsigned>(app.settings.maxTextureSize),error))
            {
                r.SetSelfShadow(app.settings.selfShadow);
                r.SetLight(static_cast<float>(app.settings.lightAzimuth),static_cast<float>(app.settings.lightElevation));
                // The same square round her head as the faces cut from her picture: a fifth of
                // her height, a little above the head bone.
                const float height=ModelFrameOf(m).height;
                const float fovY=DirectX::XMConvertToRadians(20.0f);
                const float cy=head[1]+0.05f*height,distance=0.1f*height/std::tan(fovY*0.5f);
                r.SetCamera(DirectX::XMVectorSet(head[0],cy,head[2]-distance,1),DirectX::XMVectorSet(head[0],cy,head[2],1),fovY);
                r.Render(m.model,app.settings.edgeScale);
                UINT w=0,h=0;
                ok=r.ReadLastFrame(face,w,h)&&w==static_cast<UINT>(side)&&h==static_cast<UINT>(side);
                if(!ok)Trace(L"%.1f visit: own face not read",app.clock);
            }
            else Trace(L"%.1f visit: own face not drawn (%s)",app.clock,error.c_str());
        }
        DestroyWindow(hidden);
        return ok;
    }

    // Her face for the board's name plate: the one she sent, drawn sharp, or else cut from her
    // latest picture (round her head).
    void VisitorFace(std::vector<std::uint8_t>& face,int& size)
    {
        if(visit.link&&visit.link->PeerFace(face,size))return;
        const Visit::Picture& p=visit.last;
        face.clear();size=0;
        if(p.width<=0||p.pixels.empty())return;
        const double side=0.32*p.pixelsPerMetre,cx=p.headX,cy=p.headY+0.14*p.pixelsPerMetre;
        constexpr int Size=128;
        face.assign(static_cast<size_t>(Size)*Size*4,0);
        for(int y=0;y<Size;++y)
            for(int x=0;x<Size;++x)
            {
                const int sx=static_cast<int>(cx-side/2+(x+0.5)*side/Size),sy=static_cast<int>(cy-side/2+(y+0.5)*side/Size);
                if(sx<0||sy<0||sx>=p.width||sy>=p.height)continue;
                std::memcpy(&face[(static_cast<size_t>(y)*Size+x)*4],&p.pixels[(static_cast<size_t>(sy)*p.width+sx)*4],4);
            }
        size=Size;
    }

    // Our board for a game with them: Reversi in 2D, "her" being them. black: who lays first.
    void OpenTogetherOthello(int black)
    {
        if(app.mascots.empty()||!visit.link)return;
        Mascot& me=*app.mascots.front();
        OthelloOpponent them;
        them.name=visit.link->PeerName().empty()?T(L"相手",L"The other"):visit.link->PeerName();
        VisitorFace(them.face,them.faceSize);
        them.remote.on=true;
        them.remote.black=black;
        them.remote.autoplay=visit.autoPlay;
        // Their side of the board is ours turned round: square s there is 63-s here.
        them.remote.sendMove=[](int square){SendGame({GameMove,static_cast<std::uint8_t>(63-square)});};
        them.remote.sendAgain=[]{SendGame({GameAgain});};
        them.remote.onResult=[](int winner){
            if(app.mascots.empty())return;
            Mascot& m=*app.mascots.front();
            const wchar_t* how=winner==Othello::You?L"thumbsup":winner==Othello::Her?L"oops":L"nod";
            if(!m.model.Emote(how))m.model.EmoteSeated(how,2.5);
            Trace(L"%.1f visit: Reversi over (%s)",app.clock,winner==Othello::You?L"won":winner==Othello::Her?L"lost":L"tie");
        };
        visit.gameOpen=true;
        visit.game=GameOthello;
        Trace(L"%.1f visit: Reversi with %s, %s first",app.clock,them.name.c_str(),black==Othello::You?L"we lay":L"they lay");
        ShowOthelloWindow(me.hwnd,them,[]{
            visit.gameOpen=false;
            visit.game=0;
            SendGame({GameLeave});
            Trace(L"%.1f visit: left the Reversi board",app.clock);
        });
    }

    // A board game with them other than Reversi (GameRemote): first, who starts the first game.
    // A card game's seed from the two halves (the inviter's first): the same on both sides.
    std::uint32_t SharedSeed(std::uint32_t inviter,std::uint32_t accepter)
    {
        std::uint32_t x=inviter^(accepter*0x85EBCA6Bu+0x7F4A7C15u);
        x^=x>>16;x*=0x7FEB352Du;x^=x>>15;x*=0x846CA68Bu;x^=x>>16;
        return x;
    }

    std::vector<std::uint8_t> Le32(std::uint32_t v){return {static_cast<std::uint8_t>(v),static_cast<std::uint8_t>(v>>8),static_cast<std::uint8_t>(v>>16),static_cast<std::uint8_t>(v>>24)};}
    std::uint32_t ReadLe32(const std::vector<std::uint8_t>& m,size_t at){return m.size()<at+4?0:m[at]|m[at+1]<<8|m[at+2]<<16|static_cast<std::uint32_t>(m[at+3])<<24;}

    void SendGameBytes(std::vector<std::uint8_t> body)
    {
        if(visit.link)visit.link->SendGame(body);
    }

    void OpenTogether(std::uint8_t game,int first,std::uint32_t seed=0,bool swapped=false)
    {
        if(game==GameOthello){OpenTogetherOthello(first);return;}
        if(app.mascots.empty()||!visit.link)return;
        Mascot& me=*app.mascots.front();
        const std::wstring title=GameTitle(game);
        auto fill=[&](auto& them){
            them.name=visit.link->PeerName().empty()?T(L"相手",L"The other"):visit.link->PeerName();
            VisitorFace(them.face,them.faceSize);
            them.remote.on=true;
            them.remote.first=first;
            them.remote.seed=seed;
            them.remote.swapped=swapped;
            them.remote.autoplay=visit.autoPlay;
            them.remote.sendMove=[](const std::vector<std::uint8_t>& move){
                if(!visit.link)return;
                std::vector<std::uint8_t> body{GameMove};
                body.insert(body.end(),move.begin(),move.end());
                visit.link->SendGame(body);
            };
            them.remote.sendAgain=[]{SendGame({GameAgain});};
            them.remote.onResult=[title](int winner){
                if(app.mascots.empty())return;
                Mascot& m=*app.mascots.front();
                const wchar_t* how=winner==0?L"thumbsup":winner==1?L"oops":L"nod";   // You 0, Her 1 in every game
                if(!m.model.Emote(how))m.model.EmoteSeated(how,2.5);
                Trace(L"%.1f visit: %s over (%s)",app.clock,title.c_str(),winner==0?L"won":winner==1?L"lost":L"draw");
            };
        };
        auto onEnd=[title]{
            visit.gameOpen=false;
            visit.game=0;
            SendGame({GameLeave});
            Trace(L"%.1f visit: left the %s board",app.clock,title.c_str());
        };
        visit.gameOpen=true;
        visit.game=game;
        Trace(L"%.1f visit: %s with %s, %s first",app.clock,title.c_str(),visit.link->PeerName().c_str(),first==0?L"we":L"they");
        switch(game)
        {
        case GameGomoku:{GomokuOpponent them;fill(them);ShowGomokuWindow(me.hwnd,them,onEnd);break;}
        case GameShogi:{ShogiOpponent them;fill(them);ShowShogiWindow(me.hwnd,them,onEnd);break;}
        case GameChess:{ChessOpponent them;fill(them);ShowChessWindow(me.hwnd,them,onEnd);break;}
        case GameMahjong:{MahjongOpponent them;fill(them);ShowMahjongWindow(me.hwnd,them,onEnd);break;}
        case GameForts:{FortsOpponent them;fill(them);ShowFortsWindow(me.hwnd,them,onEnd);break;}
        case GameHanafuda:{HanafudaOpponent them;fill(them);ShowHanafudaWindow(me.hwnd,them,onEnd);break;}
        case GameOldMaid:{OldMaidOpponent them;fill(them);ShowOldMaidWindow(me.hwnd,them,onEnd);break;}
        case GamePageOne:{PageOneOpponent them;fill(them);ShowPageOneWindow(me.hwnd,them,onEnd);break;}
        case GameGinRummy:{GinRummyOpponent them;fill(them);ShowGinRummyWindow(me.hwnd,them,onEnd);break;}
        case GamePoker:{PokerOpponent them;fill(them);ShowPokerWindow(me.hwnd,them,onEnd);break;}
        default:visit.gameOpen=false;visit.game=0;break;
        }
    }

    // Their leaving (or the line's), told on whichever board is open with them.
    void GamesGone(const std::wstring& why)
    {
        OthelloRemoteGone(why);
        GomokuRemoteGone(why);
        ShogiRemoteGone(why);
        ChessRemoteGone(why);
        MahjongRemoteGone(why);
        FortsRemoteGone(why);
        HanafudaRemoteGone(why);
        OldMaidRemoteGone(why);
        PageOneRemoteGone(why);
        GinRummyRemoteGone(why);
        PokerRemoteGone(why);
    }

    void InviteToGame(std::uint8_t game)
    {
        if(!visit.link||visit.link->State()!=Visit::Status::Connected||visit.invited||visit.gameOpen||GameBusy()||GameTitle(game).empty())return;
        std::random_device device;
        visit.inviterBlack=device()%2==0;
        visit.invited=true;
        visit.game=game;
        visit.seedHalf=device();
        std::vector<std::uint8_t> invite{GameInvite,game,static_cast<std::uint8_t>(visit.inviterBlack?1:0)};
        const auto half=Le32(visit.seedHalf);
        invite.insert(invite.end(),half.begin(),half.end());
        SendGameBytes(invite);
        if(!app.mascots.empty())app.mascots.front()->bubble.ShowNotice(Fmt(T(L"{0}を{1}に誘いました。",L"Invited {0} to {1}."),{visit.link->PeerName(),GameTitle(game)}));
        Trace(L"%.1f visit: invited to %s",app.clock,GameTitle(game).c_str());
    }

    // Their game messages, in order.
    void UpdateGames()
    {
        if(!visit.link||app.mascots.empty())return;
        Mascot& me=*app.mascots.front();
        for(const auto& m:visit.link->TakeGame())
        {
            const std::wstring peer=visit.link->PeerName();
            switch(m[0])
            {
            case GameInvite:
            {
                if(m.size()<3||GameTitle(m[1]).empty()||visit.gameOpen||visit.answering||visit.invited||GameBusy()){SendGame({GameDecline});break;}
                const std::uint8_t game=m[1];
                const int black=m[2]?1:0;   // the inviter is "her" here (You 0, Her 1)
                // A card game's seed: theirs and ours (sent with the acceptance); our seats swapped.
                const std::uint32_t theirHalf=ReadLe32(m,3),ourHalf=std::random_device{}();
                const std::uint32_t seed=SharedSeed(theirHalf,ourHalf);
                auto accept=[game,ourHalf]{std::vector<std::uint8_t> a{GameAccept,game};const auto h=Le32(ourHalf);a.insert(a.end(),h.begin(),h.end());SendGameBytes(a);};
                if(visit.autoPlay){accept();OpenTogether(game,black,seed,true);break;}
                visit.answering=true;
                me.bubble.ShowNotice(Fmt(T(L"{0}から{1}のお誘いです。",L"{0} invites you to {1}."),{peer,GameTitle(game)}));
                const RECT r=FrameRect(me);
                const POINT ground=GroundPointOnScreen(me);
                visit.answer.Open(me.hwnd,{(r.left+r.right)/2,ground.y-static_cast<LONG>(ModelHeightPixels(me)*0.12)},T(L"受ける",L"Accept"),T(L"断る",L"Decline"),[black,game,seed,accept](bool yes){
                    visit.answering=false;
                    if(!yes||GameBusy()||visit.gameOpen){SendGame({GameDecline});return;}
                    accept();
                    OpenTogether(game,black,seed,true);
                });
                break;
            }
            case GameAccept:
                if(!visit.invited||m.size()<2||m[1]!=visit.game)break;
                visit.invited=false;
                if(GameBusy()){SendGame({GameLeave});break;}
                OpenTogether(visit.game,visit.inviterBlack?0:1,SharedSeed(visit.seedHalf,ReadLe32(m,2)),false);
                break;
            case GameDecline:
                if(!visit.invited)break;
                visit.invited=false;
                me.bubble.ShowNotice(Fmt(T(L"{0}は今は遊べないそうです。",L"{0} can't play now."),{peer}));
                break;
            case GameMove:
                if(!visit.gameOpen)break;
                if(visit.game==GameOthello){if(m.size()>=2&&m[1]<64)OthelloRemoteMove(63-m[1]);break;}
                {
                    const std::vector<std::uint8_t> move(m.begin()+1,m.end());
                    if(visit.game==GameGomoku)GomokuRemoteMove(move);
                    else if(visit.game==GameShogi)ShogiRemoteMove(move);
                    else if(visit.game==GameChess)ChessRemoteMove(move);
                    else if(visit.game==GameMahjong)MahjongRemoteMove(move);
                    else if(visit.game==GameForts)FortsRemoteMove(move);
                    else if(visit.game==GameHanafuda)HanafudaRemoteMove(move);
                    else if(visit.game==GameOldMaid)OldMaidRemoteMove(move);
                    else if(visit.game==GamePageOne)PageOneRemoteMove(move);
                    else if(visit.game==GameGinRummy)GinRummyRemoteMove(move);
                    else if(visit.game==GamePoker)PokerRemoteMove(move);
                }
                break;
            case GameAgain:
                if(visit.game==GameOthello)OthelloRemoteAgain();
                else if(visit.game==GameGomoku)GomokuRemoteAgain();
                else if(visit.game==GameShogi)ShogiRemoteAgain();
                else if(visit.game==GameChess)ChessRemoteAgain();
                else if(visit.game==GameMahjong)MahjongRemoteAgain();
                else if(visit.game==GameForts)FortsRemoteAgain();
                else if(visit.game==GameHanafuda)HanafudaRemoteAgain();
                else if(visit.game==GameOldMaid)OldMaidRemoteAgain();
                else if(visit.game==GamePageOne)PageOneRemoteAgain();
                else if(visit.game==GameGinRummy)GinRummyRemoteAgain();
                else if(visit.game==GamePoker)PokerRemoteAgain();
                break;
            case GameLeave:
                GamesGone(Fmt(T(L"{0}が席を立ちました。",L"{0} has left the board."),{peer}));
                break;
            }
        }
        if(!visit.autoGame.empty()&&visit.link->State()==Visit::Status::Connected&&!visit.invited&&!visit.gameOpen&&app.clock>4)
        {
            const std::uint8_t game=GameByName(visit.autoGame);
            visit.autoGame.clear();
            InviteToGame(game);
        }
    }

    void EndVisit()
    {
        if(visit.answer.IsOpen())visit.answer.Close();
        visit.answering=false;
        visit.invited=false;
        GamesGone(T(L"訪問が終わりました。",L"The visit has ended."));
        if(visit.link)visit.link->Close();
        visit.link.reset();
        visit.shown.Hide();
        visit.bubble.Hide();
        visit.turn=0;
        visit.lastAt=-1;
        visit.floorHalf=0;
        visit.told=Visit::Status::Off;
        for(const auto& m:app.mascots)m->renderer.SetCapture(false);
    }

    // A picture into a video frame: her feet at one point of the frame (the middle, a little
    // above the bottom), so what is drawn moves in it only as she moves; marks: its marks
    // moved with it. Only what would not fit that way is cut out, scaled down and centred.
    bool VisitFrame(const Visit::Picture& p,Visit::VideoFrame& frame,Visit::Picture& marks)
    {
        constexpr int W=Visit::VideoFrame::Width,H=Visit::VideoFrame::Height,Margin=2,FeetRoom=16;
        int x0=p.width,y0=p.height,x1=-1,y1=-1;
        for(int y=0;y<p.height;++y)
        {
            const std::uint8_t* row=p.pixels.data()+static_cast<size_t>(y)*p.width*4;
            for(int x=0;x<p.width;++x)
                if(row[x*4+3]){x0=std::min(x0,x);x1=std::max(x1,x);y0=std::min(y0,y);y1=std::max(y1,y);}
        }
        if(x1<0)return false;   // nothing drawn
        ++visit.fitFrames;
        if(x1-x0<W&&y1-y0<H)
        {
            // Off its point only as far as it must to fit: moved whole pixels, never scaled.
            const int ox=std::clamp(static_cast<int>(std::lround(W*0.5-p.feetX)),-x0,W-1-x1);
            const int oy=std::clamp(static_cast<int>(std::lround(H-FeetRoom-p.feetY)),-y0,H-1-y1);
            {
                frame.pixels.assign(static_cast<size_t>(W)*H*4,0);
                for(int y=y0;y<=y1;++y)
                    std::memcpy(frame.pixels.data()+(static_cast<size_t>(y+oy)*W+x0+ox)*4,p.pixels.data()+(static_cast<size_t>(y)*p.width+x0)*4,static_cast<size_t>(x1-x0+1)*4);
                marks=p;
                marks.pixels.clear();
                marks.width=W;marks.height=H;
                marks.feetX+=ox;marks.feetY+=oy;marks.headX+=ox;marks.headY+=oy;
                visit.widest=std::max(visit.widest,x1-x0+1);
                if(ox!=std::lround(W*0.5-p.feetX)||oy!=std::lround(H-FeetRoom-p.feetY))++visit.movedFrames;
                return true;
            }
        }
        x0=std::max(0,x0-Margin);y0=std::max(0,y0-Margin);x1=std::min(p.width-1,x1+Margin);y1=std::min(p.height-1,y1+Margin);
        Visit::Picture cut;
        cut.width=x1-x0+1;cut.height=y1-y0+1;
        cut.pixels.resize(static_cast<size_t>(cut.width)*cut.height*4);
        for(int y=0;y<cut.height;++y)
            std::memcpy(cut.pixels.data()+static_cast<size_t>(y)*cut.width*4,p.pixels.data()+(static_cast<size_t>(y0+y)*p.width+x0)*4,static_cast<size_t>(cut.width)*4);
        cut.feetX=p.feetX-x0;cut.feetY=p.feetY-y0;cut.headX=p.headX-x0;cut.headY=p.headY-y0;
        cut.pixelsPerMetre=p.pixelsPerMetre;cut.x=p.x;cut.floorHalf=p.floorHalf;cut.number=p.number;
        const double fit=std::min({1.0,static_cast<double>(W-2*Margin)/cut.width,static_cast<double>(H-2*Margin)/cut.height});
        ++visit.cutFrames;
        visit.widest=std::max(visit.widest,cut.width);
        if(fit<1){++visit.fitShrunk;visit.fitLeast=std::min(visit.fitLeast,fit);}
        if(fit<1)Visit::Shrink(cut,std::max(1,static_cast<int>(cut.height*fit)));
        const int ox=(W-cut.width)/2,oy=H-Margin-cut.height;
        frame.pixels.assign(static_cast<size_t>(W)*H*4,0);
        for(int y=0;y<cut.height;++y)
            std::memcpy(frame.pixels.data()+(static_cast<size_t>(oy+y)*W+ox)*4,cut.pixels.data()+static_cast<size_t>(y)*cut.width*4,static_cast<size_t>(std::min(cut.width,W))*4);
        marks=cut;
        marks.pixels.clear();
        marks.width=W;marks.height=H;
        marks.feetX+=ox;marks.feetY+=oy;marks.headX+=ox;marks.headY+=oy;
        return true;
    }

    // A line typed in the one-line box under ours (the same box as talking).
    void AskUnderHer(const std::wstring& notice,std::function<void(const std::wstring&)> done)
    {
        Mascot& me=*app.mascots.front();
        const RECT r=FrameRect(me);
        const POINT ground=GroundPointOnScreen(me);
        me.bubble.ShowNotice(notice);
        me.chatInput.Open(me.hwnd,{(r.left+r.right)/2,ground.y-static_cast<LONG>(ModelHeightPixels(me)*0.12)},std::move(done));
    }

    // When the one waiting is not found (another network part, a firewall that drops the ask):
    // the address typed.
    void AskVisitAddress()
    {
        AskUnderHer(T(L"相手のアドレスを入れてください（例: 192.168.1.10）。家の中のアドレスにだけ行けます。",
                      L"Enter the other side's address (e.g. 192.168.1.10). Only addresses in this home can be visited."),
                    [](const std::wstring& typed){if(!typed.empty())StartVisit(false,typed,{});});
    }

    void StartFinding()
    {
        if(app.mascots.empty()||visit.finding)return;
        if(visit.link&&visit.link->State()!=Visit::Status::Off&&visit.link->State()!=Visit::Status::Closed)return;
        visit.finding=true;
        visit.finder.Start(visit.findAuto>0?static_cast<unsigned short>(visit.findAuto):Visit::Link::DefaultPort);
        app.mascots.front()->bubble.ShowNotice(T(L"家の中で待っている人を探しています...",L"Looking for someone waiting in the home..."));
        Trace(L"%.1f visit: looking around the home",app.clock);
    }

    // The search over: the list to choose from, by ours.
    void UpdateFinding()
    {
        if(!visit.finding||visit.finder.Searching()||app.mascots.empty())return;
        visit.finding=false;
        visit.found=visit.finder.Hosts();
        Trace(L"%.1f visit: %d found waiting",app.clock,static_cast<int>(visit.found.size()));
        Mascot& me=*app.mascots.front();
        if(visit.findAuto>0)
        {
            // Tests: the first found, with the code given.
            if(!visit.found.empty())StartVisit(false,visit.found.front().address,visit.findCode);
            return;
        }
        enum {Again=1000,ByAddress=1001};
        HMENU list=CreatePopupMenu();
        if(visit.found.empty())
            AppendMenuW(list,MF_STRING|MF_GRAYED,0,T(L"待っている人は見つかりませんでした",L"No one waiting was found"));
        for(size_t i=0;i<visit.found.size();++i)
        {
            const Visit::Host& h=visit.found[i];
            AppendMenuW(list,MF_STRING,1+i,Fmt(L"{0}（{1}、{2}）",{h.character.empty()?T(L"名前なし",L"no name"):h.character,h.computer,h.address}).c_str());
        }
        AppendMenuW(list,MF_SEPARATOR,0,nullptr);
        AppendMenuW(list,MF_STRING,Again,T(L"もう一度探す",L"Look again"));
        AppendMenuW(list,MF_STRING,ByAddress,T(L"アドレスを入れて行く...",L"Enter an address..."));
        const RECT r=FrameRect(me);
        const POINT ground=GroundPointOnScreen(me);
        SetForegroundWindow(me.hwnd);
        const int chosen=TrackPopupMenu(list,TPM_RETURNCMD|TPM_RIGHTBUTTON|TPM_CENTERALIGN|TPM_BOTTOMALIGN,(r.left+r.right)/2,
                                        ground.y-static_cast<LONG>(ModelHeightPixels(me)*0.5),0,me.hwnd,nullptr);
        DestroyMenu(list);
        me.bubble.Hide();
        if(chosen==Again)StartFinding();
        else if(chosen==ByAddress)AskVisitAddress();
        else if(chosen>=1&&chosen<=static_cast<int>(visit.found.size()))StartVisit(false,visit.found[chosen-1].address,{});
    }

    // Each frame: our picture out (at SendRate), hers in and shown on our floor line, her
    // lines in her bubble, ours turned toward her when she is near or after a line.
    void UpdateVisit(double dt)
    {
        if(!visit.link||app.mascots.empty())return;
        Visit::Link& link=*visit.link;
        Mascot& me=*app.mascots.front();
        const Visit::Status status=link.State();
        if(status!=visit.told)
        {
            visit.told=status;
            const std::wstring peer=link.PeerName().empty()?T(L"相手",L"The other side"):link.PeerName();
            if(status==Visit::Status::Connected)
            {
                // Our face for their name plates, drawn sharp once.
                {
                    const ULONGLONG t0=GetTickCount64();
                    std::vector<std::uint8_t> face;
                    const bool drawn=RenderOwnFace(me,Visit::Link::FaceMost,face);
                    if(drawn)link.SendFace(face,Visit::Link::FaceMost);
                    Trace(L"%.1f visit: own face %s in %.0f ms",app.clock,drawn?L"sent":L"not drawn",static_cast<double>(GetTickCount64()-t0));
                }
                Trace(L"%.1f visit: connected to %s",app.clock,link.Where().c_str());
                // A new run each connection: the coders start over, ours with a key frame.
                visit.video=false;
                std::wstring error;
                if(link.PeerVideo()&&Visit::VideoAvailable())
                {
                    visit.video=visit.encoder.Start(static_cast<int>(visit.SendRate),visit.VideoBitsPerSecond,error);
                    if(!visit.video)Trace(L"%.1f visit: no H.264 encoder (%s), pictures as they are",app.clock,error.c_str());
                }
                visit.keyNext=true;
                visit.codingMarks.clear();
                visit.decodingMarks.clear();
                visit.ready.clear();
                if(Visit::VideoAvailable()&&!visit.decoder.Start(error))Trace(L"%.1f visit: no H.264 decoder (%s)",app.clock,error.c_str());
                Trace(L"%.1f visit: ours goes %s",app.clock,visit.video?L"as H.264":L"as pictures");
            }
            if(status==Visit::Status::Closed)
            {
                if(visit.answer.IsOpen())visit.answer.Close();
                visit.answering=false;
                visit.invited=false;
                GamesGone(T(L"接続が切れました。",L"The connection was lost."));
                const std::wstring problem=link.Problem();
                Trace(L"%.1f visit: closed (%s)",app.clock,problem.c_str());
                if(!InGame(me))me.bubble.ShowNotice(problem.empty()?T(L"訪問が終わりました。",L"The visit ended."):problem);
            }
        }
        const bool connected=status==Visit::Status::Connected;
        const bool home=!InGame(me);
        UpdateGames();

        LARGE_INTEGER stageStart{},stageHz{};
        QueryPerformanceFrequency(&stageHz);
        QueryPerformanceCounter(&stageStart);
        auto stage=[&](double& total){LARGE_INTEGER now{};QueryPerformanceCounter(&now);total+=static_cast<double>(now.QuadPart-stageStart.QuadPart)/stageHz.QuadPart;stageStart=now;};
        // Ours, out. This frame (just drawn) measured first.
        if(connected&&home)
        {
            VisitState::Marks k;
            k.frame=me.renderer.FramesRendered();
            const POINT feet=me.renderer.Project(GroundAnchor(me));
            k.feetX=static_cast<float>(feet.x);k.feetY=static_cast<float>(feet.y);
            k.headX=k.feetX;k.headY=0;
            if(std::array<float,3> head{};me.model.HeadPosition(head))
            {
                const POINT at=me.renderer.Project(head);
                k.headX=static_cast<float>(at.x);
                k.headY=static_cast<float>(at.y-ModelHeightPixels(me)*0.13);
            }
            k.pixelsPerMetre=me.pixelsPerUnit/0.08f;   // 1 MMD unit = 8 cm
            // The frame is drawn at windowX rounded and shifted by the fraction left (PlaceFrame):
            // what is in the picture sits that much further over than Project's whole pixels say.
            {
                const POINT whole=WindowPixel(me);
                const float shiftX=static_cast<float>(me.windowX-whole.x),shiftY=static_cast<float>(me.windowY-whole.y);
                k.feetX+=shiftX;k.headX+=shiftX;
                k.feetY+=shiftY;k.headY+=shiftY;
            }
            const RECT floor=WorkAreaOfWindow(me);
            k.x=static_cast<float>((me.windowX+feet.x-(floor.left+floor.right)*0.5)/k.pixelsPerMetre);
            k.floorHalf=static_cast<float>((floor.right-floor.left)*0.5/k.pixelsPerMetre);
            if(visit.floorLimit>0)k.floorHalf=std::min(k.floorHalf,visit.floorLimit);
            if(visit.marks.empty()||visit.marks.back().frame!=k.frame)visit.marks.push_back(k);
            while(visit.marks.size()>16)visit.marks.pop_front();
        }
        else visit.marks.clear();
        me.renderer.SetCapture(connected&&home&&app.clock>=visit.sendAt-0.05);
        if(connected&&home&&app.clock>=visit.sendAt)
        {
            std::vector<std::uint8_t> pixels;
            UINT w=0,h=0;
            std::uint64_t frame=0;
            if(me.renderer.TakeCapture(pixels,w,h,frame)&&w>0&&h>0)
            {
                auto k=std::find_if(visit.marks.begin(),visit.marks.end(),[frame](const VisitState::Marks& m){return m.frame==frame;});
                if(visit.lateMarks&&!visit.marks.empty())k=visit.marks.end()-1;   // the way it was: this frame's marks
                if(k==visit.marks.end())++visit.unmatched;
                else
                {
                    visit.sendAt=std::max(visit.sendAt+1.0/visit.SendRate,app.clock);
                    Visit::Picture p;
                    p.pixels=std::move(pixels);
                    p.width=static_cast<int>(w);p.height=static_cast<int>(h);
                    p.feetX=k->feetX;p.feetY=k->feetY;p.headX=k->headX;p.headY=k->headY;
                    p.pixelsPerMetre=k->pixelsPerMetre;p.x=k->x;p.floorHalf=k->floorHalf;
                    p.number=++visit.number;
                    // One factor for her (her height on the screen), not one per frame.
                    if(const double factor=visit.ModelHeight/std::max(1.0,ModelHeightPixels(me));factor<1)Visit::ShrinkBy(p,factor);
                    Visit::Picture marks;
                    Visit::VideoFrame frame;
                    if(!visit.video)link.SendPicture(p);
                    else if(link.VideoBacklog()>visit.VideoBacklogLimit)++visit.skipped;   // the line is behind: this one is left out
                    else if(VisitFrame(p,frame,marks))
                    {
                        if(visit.logging&&visit.sentLog.size()<20000)
                        {
                            auto middleOf=[](const std::vector<std::uint8_t>& px,int w,int h){
                                double sum=0,weighted=0;
                                for(int y=0;y<h;y+=2)for(int x=0;x<w;++x)
                                    if(const int a=px[(static_cast<size_t>(y)*w+x)*4+3]){sum+=a;weighted+=static_cast<double>(a)*x;}
                                return sum>0?weighted/sum:0.0;};
                            visit.sentLog.push_back({app.clock,marks.number,marks.x,marks.feetX,
                                static_cast<float>(middleOf(frame.pixels,Visit::VideoFrame::Width,Visit::VideoFrame::Height)),marks.pixelsPerMetre,
                                p.feetX,static_cast<float>(middleOf(p.pixels,p.width,p.height))});
                        }
                        // How much it changed since the frame before (every 4th pixel each way).
                        std::vector<std::uint8_t> sample;
                        sample.reserve(static_cast<size_t>(Visit::VideoFrame::Width/4)*(Visit::VideoFrame::Height/4)*4);
                        for(int y=0;y<Visit::VideoFrame::Height;y+=4)
                            for(int x=0;x<Visit::VideoFrame::Width;x+=4)
                            {
                                const std::uint8_t* q=frame.pixels.data()+(static_cast<size_t>(y)*Visit::VideoFrame::Width+x)*4;
                                sample.insert(sample.end(),q,q+4);
                            }
                        // Over the samples drawn in either frame: the frame's empty part would thin it.
                        double motion=255;
                        if(visit.previousSample.size()==sample.size())
                        {
                            std::uint64_t sum=0,drawn=0;
                            for(size_t i=0;i<sample.size();i+=4)
                            {
                                if(!sample[i+3]&&!visit.previousSample[i+3])continue;
                                ++drawn;
                                for(size_t c=0;c<4;++c)sum+=static_cast<std::uint64_t>(std::abs(sample[i+c]-visit.previousSample[i+c]));
                            }
                            motion=drawn?static_cast<double>(sum)/(drawn*4):0.0;
                        }
                        visit.previousSample.swap(sample);
                        // Walking across moves her without much change inside the frame.
                        if(visit.encoded>0&&std::abs(marks.x-visit.lastSentX)*marks.pixelsPerMetre>1.5)motion=std::max(motion,visit.StillBelow*2);
                        visit.motions.push_back(motion);
                        if(motion>=visit.StillBelow)visit.movingAt=app.clock;
                        const bool still=app.clock-visit.movingAt>=visit.StillAfter;
                        if(still!=visit.slow)
                        {
                            visit.slow=still;
                            visit.encoder.SetBitRate(still?visit.StillBitsPerSecond:visit.VideoBitsPerSecond);
                            Trace(L"%.1f visit: %s",app.clock,still?L"still: fewer frames":L"moving: every frame");
                        }
                        const bool due=!still||app.clock>=visit.stillSendAt;
                        if(still&&due)visit.stillSendAt=app.clock+1.0/visit.StillRate;
                        if(visit.startedAt<0)visit.startedAt=app.clock;
                        if(still)visit.slowSeconds+=1.0/visit.SendRate;
                        if(due)
                    {
                        visit.lastSentX=marks.x;
                        if(link.TakeKeyRequest())visit.keyNext=true;
                        std::vector<std::vector<std::uint8_t>> coded;
                        LARGE_INTEGER t0{},t1{},hz{};
                        QueryPerformanceCounter(&t0);
                        visit.codingMarks.push_back(marks);
                        const bool ok=visit.encoder.Encode(frame,visit.keyNext,app.clock,coded);
                        QueryPerformanceCounter(&t1);QueryPerformanceFrequency(&hz);
                        visit.encodeSeconds+=static_cast<double>(t1.QuadPart-t0.QuadPart)/hz.QuadPart;
                        if(!ok)
                        {
                            // The coder gave up: pictures as they are from now on.
                            Trace(L"%.1f visit: H.264 encoding failed, pictures as they are",app.clock);
                            visit.video=false;
                            link.SendPicture(p);
                        }
                        else
                        {
                            visit.keyNext=false;
                            for(auto& bytes:coded)
                            {
                                if(visit.codingMarks.empty())break;
                                link.SendVideo(visit.codingMarks.front(),bytes);
                                visit.codingMarks.pop_front();
                                visit.codedBytes+=bytes.size();
                                ++visit.encoded;
                                (visit.slow?visit.slowBytes:visit.fastBytes)+=bytes.size();
                                ++(visit.slow?visit.slowFrames:visit.fastFrames);
                            }
                            while(visit.codingMarks.size()>8)visit.codingMarks.pop_front();
                        }
                    }
                    }
                }
            }
        }

        stage(visit.outSeconds);
        // Hers, in: a picture as it is, or coded frames.
        if(Visit::Picture p;link.TakePicture(p)){visit.last=std::move(p);visit.lastAt=app.clock;visit.fresh=true;}
        if(link.TakeVideoGap())
        {
            // Frames were let go on the way in (too many, too fast): decode afresh from a key frame.
            std::wstring error;
            visit.decoder.Start(error);
            visit.decodingMarks.clear();
            link.AskForKey();
        }
        bool badVideo=false;
        for(auto& c:link.TakeVideo())
        {
            // Only the shapes our encoder makes reach the decoder (VideoLooksRight).
            if(!Visit::VideoLooksRight(c.bytes.data(),c.bytes.size())){badVideo=true;break;}
            if(!visit.decoder.Started())
            {
                if(std::wstring error;!visit.decoder.Start(error))break;
            }
            std::vector<Visit::VideoFrame> frames;
            LARGE_INTEGER t0{},t1{},hz{};
            QueryPerformanceCounter(&t0);
            visit.decodingMarks.push_back(std::move(c.marks));
            const bool ok=visit.decoder.Decode(c.bytes.data(),c.bytes.size(),frames);
            QueryPerformanceCounter(&t1);QueryPerformanceFrequency(&hz);
            visit.decodeSeconds+=static_cast<double>(t1.QuadPart-t0.QuadPart)/hz.QuadPart;
            if(!ok||visit.decodingMarks.size()>16)
            {
                // Unreadable (or running away): start over from the other side's next key frame.
                ++visit.decodeErrors;
                Trace(L"%.1f visit: H.264 decoding failed, asking for a key frame",app.clock);
                std::wstring error;
                visit.decoder.Start(error);
                visit.decodingMarks.clear();
                link.AskForKey();
                break;
            }
            for(auto& f:frames)
            {
                if(visit.decodingMarks.empty())break;
                Visit::Picture shown=std::move(visit.decodingMarks.front());
                visit.decodingMarks.pop_front();
                shown.pixels=std::move(f.pixels);
                shown.width=Visit::VideoFrame::Width;shown.height=Visit::VideoFrame::Height;
                visit.ready.push_back(std::move(shown));
                ++visit.decoded;
            }
        }
        if(badVideo)
        {
            Trace(L"%.1f visit: video not of our shape came, closing",app.clock);
            EndVisit();
            if(!InGame(me))me.bubble.ShowNotice(T(L"相手から読めない映像が届いたので、切断しました。",L"Video that could not be read came from the other side, so the line was closed."));
            return;
        }
        // Late ones that came together are shown a little faster until caught up, not dropped
        // (a dropped frame shows as a small jump); only a long backlog is let go.
        if(!visit.ready.empty()&&app.clock-visit.readyShownAt>=(visit.ready.size()>1?0.6:0.9)/visit.SendRate)
        {
            while(visit.ready.size()>8)visit.ready.pop_front();
            visit.last=std::move(visit.ready.front());
            visit.ready.pop_front();
            visit.lastAt=app.clock;
            visit.readyShownAt=app.clock;
            visit.fresh=true;
        }
        const float mine=me.pixelsPerUnit/0.08f;
        const RECT work=WorkAreaOfWindow(me);
        const double middle=(work.left+work.right)*0.5;
        if(connected&&visit.lastAt>=0&&visit.last.floorHalf>0)
            visit.floorHalf=std::min({static_cast<float>((work.right-work.left)*0.5/mine),visit.last.floorHalf,visit.floorLimit>0?visit.floorLimit:1e9f});
        else visit.floorHalf=0;
        // Whatever her numbers say, she is never shown taller than the screen is high, nor far
        // off it: such a picture is passed over.
        if(visit.fresh)
        {
            const double scale=mine/visit.last.pixelsPerMetre,at=middle+(visit.last.x+visit.shift)*mine;
            if(visit.last.height*scale>(work.bottom-work.top)*1.2||at<work.left-2*mine||at>work.right+2*mine){visit.fresh=false;++visit.refused;}
        }
        // No picture for a while, but her line says she is there: her app is held (a menu is
        // open there), so her last picture stays.
        if(!connected||visit.lastAt<0||(app.clock-visit.lastAt>3&&!link.PeerHere())||app.paused)
        {
            if(connected&&visit.lastAt>=0&&!app.paused)++visit.hiddenFrames;
            visit.shown.Hide();
            if(visit.bubble.Visible())visit.bubble.Hide();
        }
        else if(visit.fresh)
        {
            visit.fresh=false;
            visit.ppmLeast=std::min(visit.ppmLeast,visit.last.pixelsPerMetre);visit.ppmMost=std::max(visit.ppmMost,visit.last.pixelsPerMetre);
            const double feetAt=middle+(visit.last.x+visit.shift)*mine;
            const POINT feet{static_cast<LONG>(std::lround(feetAt)),work.bottom};
            if(visit.feetX!=0)
            {
                const double step=feet.x-visit.feetX;
                visit.largestStep=std::max(visit.largestStep,std::abs(step));
                if(std::abs(step)>=2&&std::abs(visit.previousStep)>=2&&(step>0)!=(visit.previousStep>0))++visit.backSteps;
                if(std::abs(step)>=2)visit.previousStep=step;
                ++visit.steps;
            }
            visit.feetX=feet.x;
            if(visit.logging)
            {
                // The drawn part's middle, weighted by alpha, on this screen (diagnostics).
                const Visit::Picture& q=visit.last;
                double sum=0,weighted=0;
                for(int y=0;y<q.height;y+=2)
                    for(int x=0;x<q.width;++x)
                        if(const int a=q.pixels[(static_cast<size_t>(y)*q.width+x)*4+3]){sum+=a;weighted+=static_cast<double>(a)*x;}
                if(sum>0)
                {
                    const double scale=mine/q.pixelsPerMetre;
                    visit.shown.Show(visit.last,feetAt,work.bottom,static_cast<float>(scale));
                    const double body=visit.shown.Left()+(weighted/sum)*scale;
                    if(visit.shownLog.size()<20000)
                        visit.shownLog.push_back({app.clock,q.number,q.x,q.feetX,static_cast<float>(weighted/sum),q.pixelsPerMetre,body});
                    if(visit.shownAt>=0&&visit.bodyAt0>=0)
                    {
                        const double g1=visit.shownAt-visit.bodyAt0,g2=app.clock-visit.shownAt;
                        if(std::abs(g1-g2)<0.006&&std::abs(body-visit.bodyX0)>2)
                            visit.jitter.push_back(std::abs(body-2*visit.bodyX+visit.bodyX0));
                    }
                    visit.bodyX0=visit.bodyX;
                    visit.bodyAt0=visit.shownAt;
                    if(visit.shownAt>=0)
                    {
                        const double step=body-visit.bodyX;
                        if(std::abs(step)>=2&&std::abs(visit.previousBodyStep)>=2&&(step>0)!=(visit.previousBodyStep>0))++visit.bodyBack;
                        if(std::abs(step)>=2)visit.previousBodyStep=step;
                        visit.bodySteps.push_back(std::abs(step));
                        visit.gaps.push_back(app.clock-visit.shownAt);
                    }
                    visit.bodyX=body;
                    visit.shownAt=app.clock;
                }
                else visit.shown.Show(visit.last,feetAt,work.bottom,mine/visit.last.pixelsPerMetre);
            }
            else visit.shown.Show(visit.last,feetAt,work.bottom,mine/visit.last.pixelsPerMetre);
        }

        stage(visit.inSeconds);
        ++visit.updates;
        // Her lines.
        for(const auto& line:link.TakeChats())
        {
            if(!visit.bubble.Handle())visit.bubble.Create(app.hwnd);
            visit.bubble.Begin(link.PeerName());
            visit.bubble.Append(line);
            visit.bubble.Finish();
            visit.faceUntil=app.clock+8;
            ++visit.linesHeard;
            Trace(L"%.1f visit: heard %s",app.clock,line.c_str());
        }
        if(visit.bubble.Handle())
        {
            const RECT r=visit.shown.Rect();
            const int half=static_cast<int>((r.bottom-visit.shown.Head().y)*0.08);
            if(RECT own{};me.bubble.Placed(own)&&me.bubble.Age()>visit.bubble.Age())visit.bubble.SetAvoid({own});
            else visit.bubble.SetAvoid({});
            visit.bubble.Tick(dt,visit.shown.Head(),half,work,!visit.shown.Visible());
        }

        // Facing her: near (within 1.6 m), or a while after a line either way.
        float turn=0;
        if(visit.shown.Visible()&&me.place==Place::Ground&&!InGame(me))
        {
            const double ours=me.windowX+me.renderer.Project(GroundAnchor(me)).x;
            const double apart=std::abs(visit.feetX-ours)/mine;
            if(apart>0.05&&(apart<1.6||app.clock<visit.faceUntil))
                turn=DirectX::XMConvertToRadians(visit.feetX>ours?-25.0f:25.0f);
        }
        visit.turn=turn;

        // On the shared floor: off it (dragged there, or there before she came), she walks back.
        if(visit.floorHalf>0&&me.place==Place::Ground&&!me.surfaceWindow&&me.travel==Travel::None&&home&&
           me.model.CurrentActivity()==Activity::Idle&&!MotionBusy(me)&&app.clock>=visit.backAt)
        {
            double left,right;
            SurfaceRange(me,left,right);
            const double c=CenterX(me);
            if(c<left-2||c>right+2)
            {
                const double inside=std::min(0.3*mine,(right-left)*0.5);   // a little way in, not just to the edge
                StartWalk(me,c<left?left+inside:right-inside);
                visit.backAt=app.clock+2;
                ++visit.walkedBack;
                Trace(L"%.1f visit: off the shared floor at x=%.0f, walking back (%.0f-%.0f)",app.clock,c,left,right);
            }
        }
    }

    void OnCommand(Mascot& m,UINT id)
    {
        if(id>=IdTreasure&&id<IdTreasure+100){ShowTreasure(m,id-IdTreasure);return;}
        if(id>IdTimerMinutes&&id<=IdTimerMinutes+120)
        {
            PlanRequest r;
            r.kind=PlanRequest::Kind::Timer;
            r.seconds=static_cast<int>(id-IdTimerMinutes)*60;
            r.due=Now()+r.seconds;
            DoPlan(m,r,{});
            return;
        }
        switch(id)
        {
        case IdTalk:
            OpenChatInput(VisitTalking(*app.mascots.front())?*app.mascots.front():m);
            break;
        case IdVisitListen:
            StartVisit(true,std::to_wstring(Visit::Link::DefaultPort),{});
            break;
        case IdVisitJoin:
            StartFinding();
            break;
        case IdVisitLeave:
            EndVisit();
            break;
        case IdVisitOthello:InviteToGame(GameOthello);break;
        case IdVisitGomoku:InviteToGame(GameGomoku);break;
        case IdVisitShogi:InviteToGame(GameShogi);break;
        case IdVisitChess:InviteToGame(GameChess);break;
        default:
            if(id>=IdVisitCards&&id<IdVisitCards+std::size(VisitCardGames)){InviteToGame(VisitCardGames[id-IdVisitCards]);break;}
            break;
        case IdVisitWave:case IdVisitNod:case IdVisitClap:case IdVisitPeace:case IdVisitSurprised:case IdVisitThumbsUp:
        {
            // Done by ours here: the other side sees it in her picture.
            Mascot& me=*app.mascots.front();
            const wchar_t* name=id==IdVisitWave?L"wave":id==IdVisitNod?L"nod":id==IdVisitClap?L"clap":id==IdVisitPeace?L"peace":id==IdVisitSurprised?L"surprised":L"thumbsup";
            const bool done=me.model.Emote(name)||me.model.EmoteSeated(name,2.5);
            Trace(L"%.1f visit: %s %s",app.clock,name,done?L"done":L"not now");
            visit.faceUntil=app.clock+6;
            break;
        }
        case IdPlanner:
            ShowPlannerWindow(m.hwnd,app.planner,[](int done){
                for(int i=0;i<done;++i)for(const auto& owned:app.mascots)AddBond(*owned,BondAction::Todo);
            });
            break;
        case IdCancelTimers:
        case IdFocus:
        {
            PlanRequest r;
            r.kind=id==IdCancelTimers?PlanRequest::Kind::CancelTimers:app.focus.on?PlanRequest::Kind::FocusStop:PlanRequest::Kind::FocusStart;
            DoPlan(m,r,{});
            break;
        }
        case IdOpenModel:
            if(m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)break;   // her model is in use in the dungeon or at a table
        {
            auto path=OpenFileDialog(m.hwnd,T(L"PMX モデル (*.pmx)\0*.pmx\0",L"PMX model (*.pmx)\0*.pmx\0"),Own(m).modelPath);
            if(path.empty()||!ModelUsable(path))break;
            // The window size follows the model's proportions: the character is made afresh
            // with the new model, where it stands now.
            SaveWindowPosition(m);
            app.changes.push_back({Change::Load,m.slot,Own(m).modelPath});
            Own(m).modelPath=path;
            break;
        }
        case IdAddCharacter:
        {
            if(app.settings.characters.size()>=Settings::MaxCharacters)break;
            auto path=OpenFileDialog(m.hwnd,T(L"PMX モデル (*.pmx)\0*.pmx\0",L"PMX model (*.pmx)\0*.pmx\0"),Own(m).modelPath);
            if(path.empty()||!ModelUsable(path))break;
            CharacterSettings added;
            added.modelPath=path;
            app.settings.characters.push_back(std::move(added));
            app.changes.push_back({Change::Load,app.settings.characters.size()-1});
            break;
        }
        case IdRemoveCharacter:
            if(m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)break;   // her model is in use in the dungeon or at a table
            if(app.mascots.size()>1)app.changes.push_back({Change::Remove,m.slot});
            break;
        case IdOpenMotion:
        {
            auto path=OpenFileDialog(m.hwnd,T(L"VMD モーション (*.vmd)\0*.vmd\0",L"VMD motion (*.vmd)\0*.vmd\0"),Own(m).motionPath.empty()?Own(m).modelPath:Own(m).motionPath);
            if(path.empty())break;
            std::wstring error;
            if(!m.model.SetMotion(path,error))
            {
                ShowMessage(error,MB_ICONERROR);
                break;
            }
            Own(m).motionPath=path;
            app.settings.Save(app.settingsPath);
            m.apiMotion=false;
            m.motionRequested=true;   // play it once now
            m.motionClosePending=false;
            break;
        }
        case IdCloseMotion:
            // Blend out first if it is playing; dropped once it has.
            Own(m).motionPath.clear();
            app.settings.Save(app.settingsPath);
            m.apiMotion=false;
            m.motionRequested=false;
            if(m.model.MotionPlaying()){m.model.StopMotion();m.motionClosePending=true;}
            else {std::wstring error;m.model.SetMotion({},error);}
            break;
        case IdOpenWalkMotion:
        case IdOpenRunMotion:
        {
            // A walk or run in place (the kind moved by 全ての親) replaces the generated gait.
            const int which=id==IdOpenWalkMotion?0:1;
            std::wstring& setting=which==0?Own(m).walkMotionPath:Own(m).runMotionPath;
            const auto path=OpenFileDialog(m.hwnd,T(L"VMD モーション (*.vmd)\0*.vmd\0",L"VMD motion (*.vmd)\0*.vmd\0"),setting.empty()?Own(m).modelPath:setting);
            if(path.empty())break;
            if(std::wstring error;!m.model.SetGaitMotion(which,path,error)){ShowMessage(error,MB_ICONERROR);break;}
            setting=path;
            app.settings.Save(app.settingsPath);
            break;
        }
        case IdCloseGaitMotion:
        {
            std::wstring error;
            m.model.SetGaitMotion(0,{},error);
            m.model.SetGaitMotion(1,{},error);
            Own(m).walkMotionPath.clear();
            Own(m).runMotionPath.clear();
            app.settings.Save(app.settingsPath);
            break;
        }
        case IdOpenFaceMotion:
        {
            const auto path=OpenFileDialog(m.hwnd,T(L"VMD モーション (*.vmd)\0*.vmd\0",L"VMD motion (*.vmd)\0*.vmd\0"),Own(m).faceMotionPath.empty()?Own(m).modelPath:Own(m).faceMotionPath);
            if(path.empty())break;
            if(std::wstring error;!m.model.SetBaseFace(path,error)){ShowMessage(error,MB_ICONERROR);break;}
            Own(m).faceMotionPath=path;
            app.settings.Save(app.settingsPath);
            break;
        }
        case IdCloseFaceMotion:
        {
            std::wstring error;
            m.model.SetBaseFace({},error);
            Own(m).faceMotionPath.clear();
            app.settings.Save(app.settingsPath);
            break;
        }
        case IdOpenClickMotion:
        case IdCloseClickMotion:
        {
            // Open replaces the list; Close empties it (back to the built-in reactions).
            std::vector<std::wstring> paths;
            if(id==IdOpenClickMotion)
            {
                const auto& list=Own(m).clickMotionPaths;
                paths=OpenFilesDialog(m.hwnd,T(L"VMD モーション (*.vmd)\0*.vmd\0",L"VMD motion (*.vmd)\0*.vmd\0"),list.empty()?Own(m).modelPath:list.back());
                if(paths.empty())break;
            }
            if(std::wstring error;!m.model.SetClickMotions(paths,error))
            {
                ShowMessage(error,MB_ICONERROR);
                break;
            }
            Own(m).clickMotionPaths=paths;
            app.settings.Save(app.settingsPath);
            break;
        }
        case IdOpenIdleMotion:
        case IdAddIdleMotion:
        case IdCloseIdleMotion:
        {
            // Open replaces the list, Add appends to it (skipping ones already there), Close
            // empties it (back to the generated standing pose).
            std::vector<std::wstring> paths;
            if(id!=IdCloseIdleMotion)
            {
                const auto& list=Own(m).idleMotionPaths;
                auto picked=OpenFilesDialog(m.hwnd,T(L"VMD モーション (*.vmd)\0*.vmd\0",L"VMD motion (*.vmd)\0*.vmd\0"),list.empty()?Own(m).modelPath:list.back());
                if(picked.empty())break;
                if(id==IdAddIdleMotion)paths=list;
                for(auto& p:picked)
                    if(std::find(paths.begin(),paths.end(),p)==paths.end())paths.push_back(std::move(p));
            }
            if(std::wstring error;!m.model.SetIdleMotions(paths,error))
            {
                ShowMessage(error,MB_ICONERROR);
                break;
            }
            Own(m).idleMotionPaths=paths;
            app.settings.Save(app.settingsPath);
            break;
        }
        case IdOpenWindowMotion:
        case IdAddWindowMotion:
        case IdCloseWindowMotion:
        {
            // As idle motions: Open replaces the list, Add appends, Close empties it (back to the
            // built-in ones and the generated sitting and hanging). Taken at her next rest.
            std::vector<std::wstring> paths;
            if(id!=IdCloseWindowMotion)
            {
                const auto& list=Own(m).windowMotionPaths;
                auto picked=OpenFilesDialog(m.hwnd,T(L"VMD モーション (*.vmd)\0*.vmd\0",L"VMD motion (*.vmd)\0*.vmd\0"),list.empty()?Own(m).modelPath:list.back());
                if(picked.empty())break;
                if(id==IdAddWindowMotion)paths=list;
                for(auto& p:picked)
                    if(std::find(paths.begin(),paths.end(),p)==paths.end())paths.push_back(std::move(p));
            }
            if(std::wstring error;!m.model.SetWindowMotions(paths,error))
            {
                ShowMessage(error,MB_ICONERROR);
                break;
            }
            Own(m).windowMotionPaths=paths;
            app.settings.Save(app.settingsPath);
            Log(L"%s",m.model.DescribeWindowMotions().c_str());
            break;
        }
        case IdWindowMode:
            SetWindowMode(!app.settings.windowMode);
            app.settings.Save(app.settingsPath);
            break;
        case IdStayPut:
            SetStayPut(!app.settings.stayPut);
            app.settings.Save(app.settingsPath);
            break;
        case IdWalkLeft:
        case IdWalkRight:
            if(m.place==Place::Ground)
            {
                m.model.StopMotion();
                StartWalk(m,m.windowX+m.windowSize.cx*0.5+(id==IdWalkLeft?-300:300));
            }
            break;
        case IdResetPose:
            ResetPose(m);
            break;
        case IdAlbumShot:
            TakeManualShot();
            break;
        case IdMahjong:
            OpenMahjong(m);
            break;
        case IdHanafuda:
            OpenHanafuda(m);
            break;
        case IdOthello:
            OpenOthello(m);
            break;
        case IdSolitaire:
            OpenSolitaire(m);
            break;
        case IdGomoku:
            OpenGomoku(m);
            break;
        case IdShogi:
            OpenShogi(m);
            break;
        case IdHexWar:
            OpenHexWar(m);
            break;
        case IdBlackjack:
            OpenBlackjack(m);
            break;
        case IdOldMaid:
            OpenOldMaid(m);
            break;
        case IdPoker:
            OpenPoker(m);
            break;
        case IdForts:
            OpenForts(m);
            break;
        case IdPageOne:
            OpenPageOne(m);
            break;
        case IdBlockTower:
            OpenBlockTower(m);
            break;
        case IdGinRummy:
            OpenGinRummy(m);
            break;
        case IdChess:
            OpenChess(m);
            break;
        case IdAirHockey:
            OpenAirHockey(m);
            break;
        case IdBowling:
            OpenBowling(m);
            break;
        case IdTableTennis:
            OpenTableTennis(m);
            break;
        case IdGolf:
        case IdGolf3:
        case IdGolf3Random:
        case IdGolf6:
            if(!GolfWindowOpen())SetGolfRound(id==IdGolf3||id==IdGolf3Random?3:id==IdGolf6?6:9,id==IdGolf3Random);
            OpenGolf(m);
            break;
        case IdRuins:
            OpenRuins(m);
            break;
        case IdDungeon:
            OpenDungeon(m);
            break;
        case IdOpenAlbum:
            if(const std::wstring folder=AlbumFolder(true);!folder.empty())ShellExecuteW(nullptr,L"open",folder.c_str(),nullptr,nullptr,SW_SHOWNORMAL);
            break;
        case IdResetPoseAll:
            for(const auto& each:app.mascots)ResetPose(*each);
            break;
        case IdSettings:
            ShowSettingsWindow(m.hwnd,{app.settings,StartupRegistered(),Own(m),m.character,&m.memory,MascotModel::IdleGestureChoices(),MascotRenderer::Gpus(),m.renderer.AdapterName()},
                               [&m](const SettingsChoice& choice){ApplySettings(m,choice);},
                               [](int azimuth,int elevation){
                                   for(const auto& each:app.mascots)each->renderer.SetLight(static_cast<float>(azimuth),static_cast<float>(elevation));},
                               []{CheckForUpdateNow();});
            break;
        case IdExit:
            DestroyWindow(app.hwnd);
            break;
        }
    }

    // A character's window: the Mascot is its user data (set from CreateWindowEx's parameter,
    // cleared just before the window goes).
    LRESULT CALLBACK WindowProc(HWND hwnd,UINT message,WPARAM wParam,LPARAM lParam)
    {
        if(message==WM_NCCREATE)
            SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams));
        auto* mascot=reinterpret_cast<Mascot*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(!mascot)return DefWindowProcW(hwnd,message,wParam,lParam);
        Mascot& m=*mascot;
        switch(message)
        {
        case WM_LBUTTONDOWN:
        {
            // A press only becomes a grab once the cursor moves a little.
            GetCursorPos(&m.pressCursor);
            m.dragOffset={static_cast<LONG>(m.pressCursor.x-m.windowX),static_cast<LONG>(m.pressCursor.y-m.windowY)};
            m.pressed=true;
            SetCapture(hwnd);
            return 0;
        }
        case WM_MOUSEMOVE:
            // The stage is large: let clicks through at once when the cursor leaves the frame,
            // without waiting for the next alpha sample.
            if(!m.pressed&&m.place!=Place::Held)
            {
                POINT cursor{};
                GetCursorPos(&cursor);
                const RECT frame=FrameRect(m);
                if(!PtInRect(&frame,cursor))SetClickThrough(m,true);
            }
            if(m.pressed||m.place==Place::Held)
            {
                POINT cursor{};
                GetCursorPos(&cursor);
                if(m.place!=Place::Held&&(std::abs(cursor.x-m.pressCursor.x)>DragThreshold||std::abs(cursor.y-m.pressCursor.y)>DragThreshold))
                {
                    m.place=Place::Held;
                    m.pressed=false;
                    // Lifted off whatever it stood on; any trip in progress is abandoned.
                    m.surfaceWindow=nullptr;
                    m.travel=Travel::None;
                    m.restPoseAt=-1;
                    m.renderer.SetModelTransform(DirectX::XMMatrixIdentity());
                    m.previousWindowX=m.windowX;m.previousWindowY=m.windowY;
                    m.carryVelocity=m.carryAcceleration={};
                    m.model.StopMotion();
                    m.model.SetActivity(Activity::Grabbed);
                    Emit("held",m,"\"held\":true");
                    // Picked up: over the other characters.
                    if(app.settings.topmost)SetWindowPos(m.hwnd,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
                    RaiseOverlays();
                }
                if(m.place==Place::Held)MoveWindowTo(m,cursor.x-m.dragOffset.x,cursor.y-m.dragOffset.y);
            }
            return 0;
        case WM_LBUTTONUP:
        case WM_CAPTURECHANGED:
            if(m.place==Place::Held)
            {
                // Let go: fall to the ground line (or settle at once if already there or below).
                m.place=Place::Falling;
                m.fallSpeed=std::max(0.0f,m.carryVelocity.y*0.5f);
                m.model.SetActivity(Activity::Fall);
                Emit("held",m,"\"held\":false");
            }
            if(m.pressed||message==WM_LBUTTONUP)
            {
                if(m.pressed&&message==WM_LBUTTONUP&&m.place!=Place::Held)
                {
                    m.pendingClick=m.pressCursor;
                    m.pendingClickAt=app.clock+GetDoubleClickTime()/1000.0;
                }
                m.pressed=false;
                if(GetCapture()==hwnd)ReleaseCapture();
            }
            return 0;
        case WM_LBUTTONDBLCLK:
            // Double-click: talk to her (the first click's reaction is called off).
            m.pendingClick.reset();
            OpenChatInput(m);
            return 0;
        case WM_MOUSEACTIVATE:
            // Hanging behind a window: a click must not raise the mascot over it.
            if(m.behindSurface)return MA_NOACTIVATE;
            break;
        case WM_MOUSEWHEEL:
        {
            // Over the mascot (clicks elsewhere pass through, so the wheel does too): one notch
            // is one 10% size step, up to grow. Smooth-scrolling wheels send smaller deltas.
            if(m.place==Place::Held)return 0;
            m.wheelDelta+=GET_WHEEL_DELTA_WPARAM(wParam);
            int steps=0;
            while(m.wheelDelta>=WHEEL_DELTA){m.wheelDelta-=WHEEL_DELTA;++steps;}
            while(m.wheelDelta<=-WHEEL_DELTA){m.wheelDelta+=WHEEL_DELTA;--steps;}
            if(steps!=0)
            {
                const int percent=std::clamp(app.settings.scale+steps*10,Settings::MinScale,Settings::MaxScale);
                if(percent!=app.settings.scale)ApplyScale(percent);
            }
            return 0;
        }
        case WM_RBUTTONUP:
        {
            POINT p{GET_X_LPARAM(lParam),GET_Y_LPARAM(lParam)};
            ClientToScreen(hwnd,&p);
            ShowMenu(m,p);
            return 0;
        }
        case LocalChat::TextMessage:
            if(m.linesRequest&&static_cast<int>(lParam)==m.linesRequest)
            {
                std::unique_ptr<std::wstring> text(reinterpret_cast<std::wstring*>(wParam));
                if(m.linesReply.size()<4000)m.linesReply+=*text;
                return 0;
            }
            if(m.planRequest&&static_cast<int>(lParam)==m.planRequest)
            {
                std::unique_ptr<std::wstring> text(reinterpret_cast<std::wstring*>(wParam));
                if(m.planReply.size()<2000)m.planReply+=*text;
                return 0;
            }
            if(m.memoryRequest&&static_cast<int>(lParam)==m.memoryRequest)
            {
                std::unique_ptr<std::wstring> text(reinterpret_cast<std::wstring*>(wParam));
                if(m.memoryReply.size()<8000)m.memoryReply+=*text;
                return 0;
            }
            OnChatText(m,reinterpret_cast<std::wstring*>(wParam),static_cast<int>(lParam));
            return 0;
        case VoiceEngine::DoneMessage:
            Trace(L"%.1f voice: %d %s",app.clock,static_cast<int>(lParam),wParam?L"made":L"failed");
            m.speech.Voiced(static_cast<int>(lParam),reinterpret_cast<VoiceClip*>(wParam));
            return 0;
        case LocalChat::DoneMessage:
            if(m.linesRequest&&static_cast<int>(lParam)==m.linesRequest)
            {
                std::unique_ptr<std::wstring> error(reinterpret_cast<std::wstring*>(wParam));
                m.linesRequest=0;
                Trace(L"%.1f table lines: %s",app.clock,error->empty()?L"ready":error->c_str());
                if(m.inAirHockey)AirHockeyLines(error->empty()?m.linesReply:std::wstring());
                else if(m.inTableTennis)TableTennisLines(error->empty()?m.linesReply:std::wstring());
                else if(m.inBowling)BowlingLines(error->empty()?m.linesReply:std::wstring());
                else if(m.inGolf)GolfLines(error->empty()?m.linesReply:std::wstring());
                else if(m.inHanafuda)HanafudaLines(error->empty()?m.linesReply:std::wstring());
                else if(m.inOthello)OthelloLines(error->empty()?m.linesReply:std::wstring());
                else if(m.inGomoku)GomokuLines(error->empty()?m.linesReply:std::wstring());
                else if(m.inSolitaire)SolitaireLines(error->empty()?m.linesReply:std::wstring());
                else if(m.inShogi)ShogiLines(error->empty()?m.linesReply:std::wstring());
                else if(m.inHexWar)HexWarLines(error->empty()?m.linesReply:std::wstring());
                else if(m.inBlackjack)BlackjackLines(error->empty()?m.linesReply:std::wstring());
                else if(m.inPoker)PokerLines(error->empty()?m.linesReply:std::wstring());
                else if(m.inGinRummy)GinRummyLines(error->empty()?m.linesReply:std::wstring());
                else if(m.inPageOne)PageOneLines(error->empty()?m.linesReply:std::wstring());
                else if(m.inBlockTower)BlockTowerLines(error->empty()?m.linesReply:std::wstring());
                else if(m.inForts)FortsLines(error->empty()?m.linesReply:std::wstring());
                else if(m.inChess)ChessLines(error->empty()?m.linesReply:std::wstring());
                else if(m.inOldMaid)OldMaidLines(error->empty()?m.linesReply:std::wstring());
                else MahjongLines(error->empty()?m.linesReply:std::wstring());
                return 0;
            }
            if(m.planRequest&&static_cast<int>(lParam)==m.planRequest)
            {
                std::unique_ptr<std::wstring> error(reinterpret_cast<std::wstring*>(wParam));
                m.planRequest=0;
                OnPlanDone(m,*error);
                return 0;
            }
            if(m.memoryRequest&&static_cast<int>(lParam)==m.memoryRequest)
            {
                std::unique_ptr<std::wstring> error(reinterpret_cast<std::wstring*>(wParam));
                m.memoryRequest=0;
                OnMemoryDone(m,*error);
                return 0;
            }
            OnChatDone(m,reinterpret_cast<std::wstring*>(wParam),static_cast<int>(lParam));
            return 0;
        case WM_COMMAND:
            OnCommand(m,LOWORD(wParam));
            return 0;
        }
        return DefWindowProcW(hwnd,message,wParam,lParam);
    }

    // Takes a character off the desktop: what it was told since its last notes is kept for the
    // next start to look through, and its window goes.
    void Retire(Mascot& m)
    {
        if(app.settings.chatMemory)
        {
            std::vector<std::pair<bool,std::wstring>> pending;
            for(const auto& said:m.unmemorized)pending.push_back({said.role==L"user",said.content});
            SavePendingExchanges(m.modelPath,pending);
        }
        m.chat.reset();
        m.memoryChat.reset();
        m.linesChat.reset();
        m.planChat.reset();
        m.speech.SetVoice(nullptr);
        m.voice.reset();
        m.chatInput.Close();
        m.bubble.Hide();
        m.renderer.WaitIdle();
        if(m.hwnd)
        {
            SetWindowLongPtrW(m.hwnd,GWLP_USERDATA,0);
            DestroyWindow(m.hwnd);
            m.hwnd=nullptr;
        }
    }

    // ---- Other programs (the HTTP API, see ApiServer.hpp) ----------------------------------

    const char* ActivityName(Activity a)
    {
        switch(a)
        {
        case Activity::Walk:return "walk";
        case Activity::Run:return "run";
        case Activity::Jump:return "jump";
        case Activity::Sit:return "sit";
        case Activity::Lie:return "lie";
        case Activity::Hang:return "hang";
        case Activity::Grabbed:return "grabbed";
        case Activity::Fall:return "fall";
        default:return "idle";
        }
    }

    std::string ApiError(const std::wstring& text){return "{\"ok\":false,\"error\":"+Net::JsonString(text)+"}";}

    std::string ApiState()
    {
        auto flag=[](bool on){return on?"true":"false";};
        std::string out="{\"ok\":true,\"version\":"+Net::JsonString(CurrentVersion())+",\"externalChat\":"+flag(ExternalChat())+",\"characters\":[";
        for(size_t i=0;i<app.mascots.size();++i)
        {
            Mascot& m=*app.mascots[i];
            const bool talking=(m.chat&&m.chat->Busy())||m.speech.Speaking()||m.bubble.Talking();
            if(i)out+=",";
            out+="{\"character\":"+std::to_string(i+1)+",\"name\":"+Net::JsonString(m.character.name)+
                 ",\"model\":"+Net::JsonString(m.modelPath)+",\"activity\":\""+ActivityName(m.model.CurrentActivity())+"\""+
                 ",\"onWindow\":"+flag(m.surfaceWindow!=nullptr)+",\"held\":"+flag(m.place==Place::Held)+
                 ",\"talking\":"+flag(talking)+",\"motionPlaying\":"+flag(m.model.MotionPlaying())+",\"dozing\":"+flag(m.dozing)+
                 ",\"x\":"+std::to_string(std::lround(CenterX(m)))+",\"feetY\":"+std::to_string(std::lround(FeetLine(m)))+"}";
        }
        return out+"]}";
    }

    std::string ApiGestures()
    {
        std::string out="{\"ok\":true,\"gestures\":[";
        bool first=true;
        for(const auto& [key,label]:MascotModel::IdleGestureChoices())
        {
            if(key.rfind(L"clip:",0)==0)continue;
            out+=std::string(first?"":",")+"{\"name\":"+Net::JsonString(key)+",\"label\":"+Net::JsonString(label)+"}";
            first=false;
        }
        out+="],\"feelings\":[";
        for(size_t i=0;i<std::size(Feelings);++i)out+=std::string(i?",":"")+Net::JsonString(Feelings[i].english);
        return out+"]}";
    }

    // One request from another program, done on the window's thread: the character it names
    // ("character": 1 to 6, the first when left out) says, does or answers what it asks.
    void OnApiRequest(ApiServer::Request& r)
    {
        auto answer=[&r](int status,std::string json){r.status=status;r.response=std::move(json);};
        const bool get=r.method=="GET",post=r.method=="POST";
        if(r.path=="/state"||r.path=="/gestures")
        {
            if(!get){answer(405,ApiError(L"use GET"));return;}
            answer(200,r.path=="/state"?ApiState():ApiGestures());
            return;
        }
        static constexpr std::string_view Actions[]={"/say","/talk","/gesture","/motion","/motion/stop","/walk"};
        if(std::find(std::begin(Actions),std::end(Actions),r.path)==std::end(Actions)){answer(404,ApiError(L"no such command"));return;}
        if(!post){answer(405,ApiError(L"use POST"));return;}
        // POST /motion may send a VMD as it is (its character then goes in the query).
        const bool rawMotion=r.path=="/motion"&&r.contentType=="application/octet-stream";
        Net::Json body;
        if(!rawMotion&&!r.body.empty()&&(!Net::JsonParser(r.body).Parse(body)||body.type!=Net::Json::Type::Object))
        {
            answer(400,ApiError(L"the body must be a JSON object"));
            return;
        }
        auto text=[&body](const char* name){
            const Net::Json* v=body.Member(name);
            return v&&v->type==Net::Json::Type::String?Net::Wide(v->text):std::wstring();
        };
        // From the body, or else from the query (name=value&...).
        auto number=[&body,&r](const char* name)->std::optional<double>{
            if(const Net::Json* v=body.Member(name))
                return v->type==Net::Json::Type::Number?std::optional<double>(std::strtod(v->text.c_str(),nullptr)):std::nullopt;
            const std::string key=std::string(name)+"=",query="&"+r.query;
            const size_t at=query.find("&"+key);
            if(at==std::string::npos)return std::nullopt;
            const char* start=query.c_str()+at+1+key.size();
            char* end=nullptr;
            const double value=std::strtod(start,&end);
            return end!=start?std::optional<double>(value):std::nullopt;
        };
        auto flag=[&body](const char* name){const Net::Json* v=body.Member(name);return v&&v->type==Net::Json::Type::Bool&&v->text=="true";};
        const double character=number("character").value_or(1);
        if(character<1||character>static_cast<double>(app.mascots.size())){answer(404,ApiError(L"no such character"));return;}
        Mascot& m=*app.mascots[static_cast<size_t>(character)-1];
        const std::string ok="{\"ok\":true}";

        if(r.path=="/say"||r.path=="/talk")
        {
            const std::wstring said=text("text");
            if(said.empty()){answer(400,ApiError(L"\"text\" is missing"));return;}
            // The sound to say it with (/say): its bytes in base64, or a file on this computer.
            std::string sound;
            if(r.path=="/say")
            {
                std::string bytes;
                if(const Net::Json* audio=body.Member("audio"))
                {
                    if(audio->type!=Net::Json::Type::String||!Net::Base64Decode(audio->text,bytes)||bytes.empty())
                    {
                        answer(400,ApiError(L"\"audio\" must be the sound's bytes in base64"));
                        return;
                    }
                }
                else if(const std::wstring file=text("audioFile");!file.empty())
                {
                    std::error_code ec;
                    const auto size=std::filesystem::file_size(file,ec);
                    std::ifstream in(std::filesystem::path(file),std::ios::binary);
                    if(ec||!in||size>64*1024*1024){answer(400,ApiError(L"could not read \"audioFile\" (64 MB at most)"));return;}
                    bytes.resize(static_cast<size_t>(size));
                    in.read(bytes.data(),static_cast<std::streamsize>(bytes.size()));
                }
                if(!bytes.empty())
                    if(const std::wstring error=DecodeAudio(bytes,sound);!error.empty()){answer(400,ApiError(error));return;}
            }
            if(said.size()>1000){answer(400,ApiError(L"\"text\" is too long"));return;}
            // Waiting for the user's answer (an update, an alarm): that question stays.
            if(&m==app.asker||&m==app.alarmTeller){answer(409,ApiError(L"she is waiting for the user's answer"));return;}
            if(r.path=="/talk")
            {
                // As if the user had said it: the reply comes from the LLM, in her own words.
                Trace(L"%.1f api: talk",app.clock);
                Talk(m,said);
                answer(200,ok);
                return;
            }
            const Feeling* feeling=nullptr;
            if(const std::wstring name=text("feeling");!name.empty())
            {
                for(const auto& f:Feelings)if(name==f.english||name==f.japanese)feeling=&f;
                if(!feeling){answer(400,ApiError(L"unknown feeling (see /gestures)"));return;}
            }
            if(InBanter(m))EndBanter(L"another program has her say something");
            Trace(L"%.1f api: say%s",app.clock,sound.empty()?L"":L" with a sound");
            SayFixed(m,said,std::move(sound));
            if(feeling)
            {
                m.model.SetExpression(feeling->expression,false);
                m.replyFeelingSet=true;
            }
            answer(200,ok);
            return;
        }
        if(r.path=="/gesture")
        {
            const std::wstring name=text("name");
            if(name.empty()){answer(400,ApiError(L"\"name\" is missing"));return;}
            if(!m.model.Emote(name)){answer(409,ApiError(L"unknown gesture (see /gestures), or she cannot now (only standing still, in the app's own standing pose)"));return;}
            Trace(L"%.1f api: gesture %s",app.clock,name.c_str());
            answer(200,ok);
            return;
        }
        if(r.path=="/motion")
        {
            std::wstring path=rawMotion?std::wstring():text("path");
            if(!rawMotion&&path.empty()){answer(400,ApiError(L"\"path\" is missing (or send the VMD itself as application/octet-stream)"));return;}
            if(rawMotion&&r.body.empty()){answer(400,ApiError(L"the VMD is empty"));return;}
            if(m.model.MotionPlaying()){answer(409,ApiError(L"a motion is playing (POST /motion/stop first)"));return;}
            // A VMD sent as it is goes through a file of its own in %TEMP%, read in full and
            // removed at once: it is checked and loaded like any other.
            if(rawMotion)
            {
                wchar_t temp[MAX_PATH]{};
                GetTempPathW(MAX_PATH,temp);
                path=std::wstring(temp)+L"MikuMikuDesktopPerch-api-"+std::to_wstring(GetCurrentProcessId())+L".vmd";
                std::ofstream file(std::filesystem::path(path),std::ios::binary|std::ios::trunc);
                file.write(r.body.data(),static_cast<std::streamsize>(r.body.size()));
                if(!file){answer(503,ApiError(L"could not keep the VMD in a temporary file"));return;}
            }
            std::wstring error;
            const bool loaded=m.model.SetMotion(path,error);
            if(rawMotion)
            {
                std::error_code ignored;
                std::filesystem::remove(path,ignored);
                if(const size_t at=error.find(path);at!=std::wstring::npos)error.replace(at,path.size(),T(L"（送られたデータ）",L"(the data sent)"));
                path=Fmt(L"({0} bytes sent)",{std::to_wstring(r.body.size())});
            }
            if(!loaded)
            {
                std::wstring ignored;
                m.model.SetMotion(Own(m).motionPath,ignored);   // hers stays
                answer(400,ApiError(error));
                return;
            }
            // Played once as soon as she can (standing up first), then her own comes back.
            Trace(L"%.1f api: motion %s",app.clock,path.c_str());
            m.apiMotion=true;
            m.motionRequested=true;
            m.motionClosePending=false;
            answer(200,ok);
            return;
        }
        if(r.path=="/motion/stop")
        {
            if(m.model.MotionPlaying())m.model.StopMotion();   // blends out; hers comes back once it has
            else if(m.apiMotion)
            {
                std::wstring error;
                m.model.SetMotion(Own(m).motionPath,error);
                m.apiMotion=false;
                m.motionRequested=false;
            }
            answer(200,ok);
            return;
        }
        // /walk: by dx pixels (- to the left), or to the screen x of "x"; "run": true runs.
        const auto dx=number("dx"),x=number("x");
        if(!dx&&!x){answer(400,ApiError(L"\"dx\" or \"x\" is missing"));return;}
        if(m.place!=Place::Ground||m.travel!=Travel::None){answer(409,ApiError(L"she is not standing on anything now"));return;}
        m.model.StopMotion();
        StartWalk(m,x?*x:CenterX(m)+*dx,flag("run")?Activity::Run:Activity::Walk);
        Trace(L"%.1f api: walk to %.0f",app.clock,m.walkTargetX);
        answer(200,"{\"ok\":true,\"targetX\":"+std::to_string(std::lround(m.walkTargetX))+"}");
    }

    // The hidden control window: the tray icon (it stands for the first character) and quitting.
    LRESULT CALLBACK ControlProc(HWND hwnd,UINT message,WPARAM wParam,LPARAM lParam)
    {
        switch(message)
        {
        case TrayMessage:
            if(app.mascots.empty())return 0;
            if(LOWORD(lParam)==WM_LBUTTONDBLCLK)OpenChatInput(*app.mascots.front());
            if(LOWORD(lParam)==WM_RBUTTONUP||LOWORD(lParam)==WM_CONTEXTMENU)
            {
                POINT p{};
                GetCursorPos(&p);
                ShowMenu(*app.mascots.front(),p,true);
            }
            return 0;
        case WM_HOTKEY:
            if(wParam==1)TakeManualShot();
            return 0;
        case Updater::CheckedMessage:
            OnUpdateChecked(reinterpret_cast<Release*>(wParam),lParam!=0);
            return 0;
        case Updater::DownloadedMessage:
            OnUpdateDownloaded(reinterpret_cast<std::wstring*>(wParam));
            return 0;
        case CalendarFeed::FetchedMessage:
            OnCalendarFetched(reinterpret_cast<CalendarResult*>(wParam));
            return 0;
        case ApiServer::RequestMessage:
        {
            std::unique_ptr<std::shared_ptr<ApiServer::Request>> request(reinterpret_cast<std::shared_ptr<ApiServer::Request>*>(wParam));
            OnApiRequest(**request);
            ApiServer::Answered(**request);
            return 0;
        }
        case WM_DESTROY:
            app.api.reset();
            EndBanter(L"quitting");
            app.updateChoice.Close();
            app.alarmChoice.Close();
            for(const auto& m:app.mascots)
            {
                Own(*m).x=static_cast<int>(m->windowX);
                Retire(*m);
            }
            if(!app.diagnostic)app.settings.Save(app.settingsPath);
            Shell_NotifyIconW(NIM_DELETE,&app.tray);
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(hwnd,message,wParam,lParam);
    }

    // Brings the character in settings.characters[slot] onto the desktop: its model and
    // motions, its window and renderer, its persona and memory. At start-up, when one is added,
    // and when its model changes (the window size follows the model's proportions): the
    // character in that slot, if any, is replaced, and left as it was on failure.
    bool CreateMascot(size_t slot,std::wstring& error)
    {
        CharacterSettings& own=app.settings.characters[slot];
        auto mascot=std::make_unique<Mascot>();
        Mascot& m=*mascot;
        m.slot=slot;
        m.modelPath=own.modelPath;
        m.model.SetFrameRate(app.settings.fps);
        m.model.SetPhysicsIterations(app.settings.physicsIterations);
        // A missing idle motion is dropped rather than blocking the model.
        std::erase_if(own.idleMotionPaths,[](const std::wstring& p){return !std::filesystem::exists(p);});
        if(!m.model.Load(own.modelPath,own.idleMotionPaths,app.settings.physics,app.settings.physicsFps,error))
        {
            // So is one that does not load: the model comes up on the built-in idle instead.
            std::wstring plainError;
            if(own.idleMotionPaths.empty()||!m.model.Load(own.modelPath,{},app.settings.physics,app.settings.physicsFps,plainError))return false;
            if(!app.diagnostic)ShowMessage(T(L"待機モーションを読み込めなかったため、外しました。\n\n",L"The idle motions could not be loaded, so they were taken off.\n\n")+error,MB_ICONWARNING);
            own.idleMotionPaths.clear();
            error.clear();
        }

        m.extent=BaseExtent(m);
        const SIZE size=WindowSizeFor(m,app.settings.scale);
        // On the monitor she stands on when her model is changed; otherwise on the one under the
        // cursor (with several monitors, the one the user is at when the app starts).
        POINT anchor{};
        if(slot<app.mascots.size()){const RECT r=FrameRect(*app.mascots[slot]);anchor={(r.left+r.right)/2,(r.top+r.bottom)/2};}
        else GetCursorPos(&anchor);
        const RECT work=WorkAreaAt(anchor);
        // Placed where it was when that is on this monitor; otherwise at the bottom right, to the
        // left of those before it.
        int x=own.x,y=work.bottom-size.cy;
        if(x==-1||x+size.cx/2<work.left||x+size.cx/2>work.right)
            x=std::max(static_cast<int>(work.left),static_cast<int>(work.right-size.cx-static_cast<int>(slot*ModelFrameOf(m).width*1.6f*m.pixelsPerUnit)));
        m.windowX=x;m.windowY=y;m.windowSize=size;

        // NOREDIRECTIONBITMAP + DirectComposition gives per-pixel alpha;
        // LAYERED is only there so WS_EX_TRANSPARENT can pass clicks through.
        const DWORD exStyle=WS_EX_NOREDIRECTIONBITMAP|WS_EX_LAYERED|WS_EX_TOOLWINDOW|(app.settings.topmost?WS_EX_TOPMOST:0);
        m.stage=StageRectAt({x+size.cx/2,y+size.cy/2});
        const RECT& st=m.stage;
        m.hwnd=CreateWindowExW(exStyle,WindowClass,L"MikuMikuDesktopPerch",WS_POPUP,st.left,st.top,st.right-st.left,st.bottom-st.top,
                               nullptr,nullptr,GetModuleHandleW(nullptr),&m);
        if(!m.hwnd){error=T(L"ウィンドウを作成できませんでした。",L"Could not create the window.");return false;}
        // Alpha 254, not 255: Chromium-based apps treat an opaque window covering theirs as occluding
        // and stop painting; a not-quite-opaque layered window is ignored (and looks the same).
        SetLayeredWindowAttributes(m.hwnd,0,254,LWA_ALPHA);

        m.renderer.SetFrameRate(app.settings.fps);
        if(!m.renderer.Initialize(m.hwnd,size.cx,size.cy,app.settings.msaa,app.settings.motionBlur,error)||
           !m.renderer.LoadModel(m.model,app.settings.toonDir,static_cast<unsigned>(app.settings.maxTextureSize),error))
        {
            Retire(m);
            return false;
        }
        ApplyProceduralSettings(m);
        UpdateCamera(m);
        MoveWindowTo(m,m.windowX,GroundedWindowY(m));
        {
            const ModelFrame frame=ModelFrameOf(m);
            const POINT feet=GroundPointOnScreen(m);
            Log(L"character %zu: height %.1f, scale %d%%, %.1f px/unit (%.0f px tall), frame %ldx%ld, feet at %ld,%ld on work area %ld,%ld-%ld,%ld",
                slot,frame.height,app.settings.scale,m.pixelsPerUnit,ModelHeightPixels(m),size.cx,size.cy,feet.x,feet.y,work.left,work.top,work.right,work.bottom);
            Trace(L"%.1f character %zu placed: frame x=%.0f width %ld, feet at %ld,%ld",app.clock,slot,m.windowX,size.cx,feet.x,feet.y);
        }
        m.nextDecision=app.clock+8+app.Random01()*10;
        m.nextMotionAt=app.clock+60+app.Random01()*120;
        m.foregroundSince=app.clock;
        if(std::wstring motionError;!m.model.SetMotion(own.motionPath,motionError))own.motionPath.clear();
        std::erase_if(own.clickMotionPaths,[](const std::wstring& p){return !std::filesystem::exists(p);});
        if(std::wstring clickError;!m.model.SetClickMotions(own.clickMotionPaths,clickError))own.clickMotionPaths.clear();
        std::erase_if(own.windowMotionPaths,[](const std::wstring& p){return !std::filesystem::exists(p);});
        if(std::wstring windowError;!m.model.SetWindowMotions(own.windowMotionPaths,windowError))own.windowMotionPaths.clear();
        for(int which=0;which<2;++which)
        {
            std::wstring& path=which==0?own.walkMotionPath:own.runMotionPath;
            if(std::wstring gaitError;!path.empty()&&(!std::filesystem::exists(path)||!m.model.SetGaitMotion(which,path,gaitError)))path.clear();
        }
        // Kept when it just has nothing for this model: the model may be changed back.
        if(!own.faceMotionPath.empty()&&!std::filesystem::exists(own.faceMotionPath))own.faceMotionPath.clear();
        if(std::wstring faceError;!m.model.SetBaseFace(own.faceMotionPath,faceError))Trace(L"usual face: %s",faceError.c_str());

        m.bubble.Create(m.hwnd);
        m.character=CharacterProfile::Load(own.modelPath,m.model.ModelName());
        m.memory.Load(own.modelPath);
        if(std::wstring problem;m.bond.Load(own.modelPath,problem),!problem.empty())Trace(L"%.1f bond: %s",app.clock,problem.c_str());
        if(m.bond.Fresh()&&!app.diagnostic)
        {
            // Had before closeness was counted: since her oldest memory, or since the settings
            // were first written. Saved at once, so that next time she is not taken for one.
            std::wstring since;
            for(const auto& e:m.memory.Entries())if(!e.date.empty()&&(since.empty()||e.date<since))since=e.date;
            if(since.empty()&&app.modelsBefore.count(own.modelPath))since=app.usingSince;
            if(!since.empty())
            {
                m.bond.CarryOver(since);
                Trace(L"%.1f bond: carried over since %s (%lld)",app.clock,since.c_str(),m.bond.Points());
            }
            m.bond.Save();
        }
        for(const auto& [user,text]:TakePendingExchanges(own.modelPath))
            m.unmemorized.push_back({user?L"user":L"assistant",text});
        ApplyVoiceSettings(m);
        ShowWindow(m.hwnd,app.paused?SW_HIDE:SW_SHOWNOACTIVATE);

        if(slot<app.mascots.size())
        {
            Retire(*app.mascots[slot]);
            app.mascots[slot]=std::move(mascot);
        }
        else app.mascots.push_back(std::move(mascot));
        Trace(L"%.1f character %zu: %s",app.clock,slot,own.modelPath.c_str());
        return true;
    }

    // Between frames: bring on and take off the characters asked for.
    void ApplyChanges()
    {
        if(!app.changes.empty())
        {
            EndBanter(L"the characters change");
            // The one asking about the update may go: ask again later.
            if(app.asker&&!app.updating){app.updateChoice.Close();app.asker=nullptr;}
            // So may the one telling the time: taken as heard.
            if(app.alarmTeller){app.alarmChoice.Close();app.alarmTeller=nullptr;app.told.clear();}
        }
        for(const Change& change:std::exchange(app.changes,{}))
        {
            if(change.kind==Change::Remove)
            {
                if(change.slot>=app.mascots.size()||app.mascots.size()<=1)continue;
                Retire(*app.mascots[change.slot]);
                app.mascots.erase(app.mascots.begin()+static_cast<std::ptrdiff_t>(change.slot));
                app.settings.characters.erase(app.settings.characters.begin()+static_cast<std::ptrdiff_t>(change.slot));
                for(size_t i=0;i<app.mascots.size();++i)app.mascots[i]->slot=i;
            }
            else if(std::wstring error;change.slot<app.settings.characters.size()&&!CreateMascot(change.slot,error))
            {
                ShowMessage(error,MB_ICONERROR);
                // A new character that did not come up is dropped; a changed model goes back.
                if(change.slot>=app.mascots.size())app.settings.characters.erase(app.settings.characters.begin()+static_cast<std::ptrdiff_t>(change.slot));
                else app.settings.characters[change.slot].modelPath=change.previousModel;
            }
            if(!app.diagnostic)app.settings.Save(app.settingsPath);
        }
    }

    // Another program's window over the whole of a monitor. The desktop itself, windows not on
    // screen, overlays (clicks pass through, or never activated) and maximized windows don't count.
    BOOL CALLBACK FindCoveringWindow(HWND window,LPARAM found)
    {
        if(!IsWindowVisible(window)||IsIconic(window))return TRUE;
        if(window==GetShellWindow()||window==GetDesktopWindow())return TRUE;
        DWORD process=0;
        GetWindowThreadProcessId(window,&process);
        if(process==GetCurrentProcessId())return TRUE;
        // NVIDIA's overlay lies over the whole screen all the time (a user's log): one is never
        // activated, which a game or a presentation is.
        if(GetWindowLongPtrW(window,GWL_EXSTYLE)&(WS_EX_TRANSPARENT|WS_EX_NOACTIVATE))return TRUE;
        // On a monitor without a taskbar a maximized window reaches past every edge.
        if(IsZoomed(window)&&(GetWindowLongPtrW(window,GWL_STYLE)&WS_CAPTION)==WS_CAPTION)return TRUE;
        DWORD cloaked=0;   // on another virtual desktop, or a suspended app's
        if(SUCCEEDED(DwmGetWindowAttribute(window,DWMWA_CLOAKED,&cloaked,sizeof(cloaked)))&&cloaked)return TRUE;
        wchar_t name[32]{};
        GetClassNameW(window,name,static_cast<int>(std::size(name)));
        // The desktop's other window, behind the icons; and the overlay by name, whatever its styles.
        if(!wcscmp(name,L"Progman")||!wcscmp(name,L"WorkerW")||!wcscmp(name,L"CEF-OSC-WIDGET"))return TRUE;
        RECT rect{};
        MONITORINFO info{sizeof(info)};
        const HMONITOR monitor=MonitorFromWindow(window,MONITOR_DEFAULTTONULL);
        if(!monitor||!GetWindowRect(window,&rect)||!GetMonitorInfoW(monitor,&info))return TRUE;
        const RECT& screen=info.rcMonitor;
        if(rect.left>screen.left||rect.top>screen.top||rect.right<screen.right||rect.bottom<screen.bottom)return TRUE;
        *reinterpret_cast<HWND*>(found)=window;
        return FALSE;
    }

    // `covering` gets the window the answer rests on, when it rests on one.
    bool IsFullscreenAppActive(HWND& covering)
    {
        covering=nullptr;
        // With no other window open, one of ours comes to the front, and a character's window
        // spans the screen: Windows then reports it as a full-screen app, and she hid from herself.
        if(HWND front=GetForegroundWindow())
        {
            DWORD process=0;
            GetWindowThreadProcessId(front,&process);
            if(process==GetCurrentProcessId())return false;
        }
        QUERY_USER_NOTIFICATION_STATE state{};
        if(FAILED(SHQueryUserNotificationState(&state)))return false;
        if(state==QUNS_RUNNING_D3D_FULL_SCREEN||state==QUNS_PRESENTATION_MODE)return true;
        if(state!=QUNS_BUSY)return false;
        // Windows also says "busy" with only the desktop or the taskbar in front, with nothing
        // full-screen to be seen (a user's report: closing a window hid her).
        EnumWindows(FindCoveringWindow,reinterpret_cast<LPARAM>(&covering));
        return covering!=nullptr;
    }

    // For the log: a window's class, program and place.
    std::wstring DescribeWindow(HWND window)
    {
        wchar_t name[64]{},path[MAX_PATH]{};
        GetClassNameW(window,name,static_cast<int>(std::size(name)));
        DWORD process=0,length=static_cast<DWORD>(std::size(path));
        GetWindowThreadProcessId(window,&process);
        if(HANDLE handle=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,process))
        {
            if(!QueryFullProcessImageNameW(handle,0,path,&length))path[0]=0;
            CloseHandle(handle);
        }
        RECT rect{};
        GetWindowRect(window,&rect);
        const std::wstring program=std::filesystem::path(path).filename().wstring();
        return std::wstring(name)+L" of "+(program.empty()?L"?":program)+L" at "+std::to_wstring(rect.left)+L","+std::to_wstring(rect.top)
            +L"-"+std::to_wstring(rect.right)+L","+std::to_wstring(rect.bottom);
    }

    double Seconds(LARGE_INTEGER a,LARGE_INTEGER b,LARGE_INTEGER frequency)
    {
        return static_cast<double>(b.QuadPart-a.QuadPart)/frequency.QuadPart;
    }
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int)
{
    // Diagnostic runs must never block on a CRT assertion or abort dialog.
    if(const std::wstring line=GetCommandLineW();line.find(L"--snapshot")!=std::wstring::npos||line.find(L"--check-list")!=std::wstring::npos)
    {
        _CrtSetReportHook2(_CRT_RPTHOOK_INSTALL,[](int,char* message,int*)->int{
            // Print the call stack of the failing assertion, then stop.
            fputs(message,stderr);
            HANDLE process=GetCurrentProcess();
            SymSetOptions(SYMOPT_LOAD_LINES|SYMOPT_UNDNAME);
            SymInitialize(process,nullptr,TRUE);
            void* frames[48]{};
            const USHORT count=CaptureStackBackTrace(0,48,frames,nullptr);
            for(USHORT i=0;i<count;++i)
            {
                alignas(SYMBOL_INFO) char buffer[sizeof(SYMBOL_INFO)+256]{};
                auto* symbol=reinterpret_cast<SYMBOL_INFO*>(buffer);
                symbol->SizeOfStruct=sizeof(SYMBOL_INFO);symbol->MaxNameLen=255;
                IMAGEHLP_LINE64 source{sizeof(source)};
                DWORD64 offset=0;DWORD column=0;
                const auto address=reinterpret_cast<DWORD64>(frames[i]);
                const bool named=SymFromAddr(process,address,&offset,symbol)!=FALSE;
                const bool lined=SymGetLineFromAddr64(process,address,&column,&source)!=FALSE;
                fprintf(stderr,"  %s  %s:%lu\n",named?symbol->Name:"?",lined?source.FileName:"?",lined?source.LineNumber:0ul);
            }
            fflush(stderr);
            TerminateProcess(process,99);
            return TRUE;
        });
        _CrtSetReportMode(_CRT_ASSERT,_CRTDBG_MODE_FILE);
        _CrtSetReportFile(_CRT_ASSERT,_CRTDBG_FILE_STDERR);
        _CrtSetReportMode(_CRT_ERROR,_CRTDBG_MODE_FILE);
        _CrtSetReportFile(_CRT_ERROR,_CRTDBG_FILE_STDERR);
        _set_abort_behavior(0,_WRITE_ABORT_MSG|_CALL_REPORTFAULT);
        SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX);
    }

    // Diagnostics: MikuMikuDesktopPerch.exe --snapshot <out.png> [frames] renders, saves one frame and exits.
    // --look <x> <y> pins the look-at cursor to that client-area point (for snapshot checks).
    std::wstring snapshotPath;
    bool snapshotMahjong=false;   // --mahjong [moves]: the snapshot is the mahjong table's 3D view
    double snapshotMahjongAfter=0;   // --mahjong-after <seconds>: on the desktop that long first, as when asked for from the menu
    int snapshotMahjongLater=0;   // --mahjong-later n: n more moves played 20 seconds in (the watchers in place by then)
    bool snapshotGolf=false;      // --golf: the snapshot is the golf window, your shots played for you
    float snapshotGolfSwing=-1,snapshotGolfYaw=0,snapshotGolfPower=1;   // --golf-swing stage [yaw [power [putter]]]: she stands frozen at that stage of her swing
    bool snapshotGolfPutter=false;
    bool snapshotGolfBones=false;
    int snapshotGolfSpecial=0;
    bool snapshotGolfAce=false;
    int snapshotGolfWeather=-1;   // --golf-weather 0-4: the day's conditions
    std::wstring snapshotGolfRound;   // --golf-round 3|3r|6|9: the round's holes (r: drawn at random)   // --golf-special 1|2: your autoplayed shots boost or meteor
    int snapshotGolfHole=0;   // --golf-hole n: the round starts at hole n   // --golf-bones: her skeleton instead of her
    std::wstring snapshotGolfVmd;   // --golf-swing-vmd out.vmd [power [putter]]: her swing written as a VMD
    std::uint32_t snapshotGolfSeed=0;               // --golf-seed n: the first hole's seed
    std::wstring snapshotGolfGauge;                 // --golf-gauge power,at[,flags]: your gauge held there
    bool snapshotAirHockey=false; // --airhockey: the snapshot is the hover hockey window, your side played for you
    bool snapshotTableTennis=false;   // --tabletennis: the snapshot is the table tennis window, your side played for you
    std::wstring snapshotTableTennisCamera;   // --tabletennis-camera pitch,distance,yaw
    float snapshotTableTennisAim=9;   // --tabletennis-aim x: your strokes all sent there across the table (metres)
    bool snapshotBowling=false;      // --bowling [stage]: the snapshot is the bowling window, your balls thrown for you
    int snapshotBowlingStage=0;      // (PlayBowlingForTest's: 1 her backswing's top, 2 her release, 3 her follow-through, 4 your ball drawn back)
    std::wstring snapshotBowlingCamera;   // --bowling-camera pitch,distance,yaw
    int snapshotBowlingLevel=0;      // --bowling-level 1-3
    int snapshotTableTennisLevel=0;   // --tabletennis-level 1-3: how strong she is (the ini's otherwise)
    bool snapshotHanafuda=false;  // --hanafuda [moves]: the snapshot is the hanafuda table's 3D view
    int snapshotHanafudaMoves=0;
    bool snapshotOthello=false;   // --othello [moves]: the snapshot is the Othello table's 3D view
    int snapshotOthelloMoves=0;
    bool snapshotSolitaire=false;   // --solitaire [pairs] [together] [layout]: the snapshot is mahjong solitaire's 3D view
    int snapshotSolitaireMoves=-1,snapshotSolitaireLayout=0;
    bool snapshotSolitaireTogether=false;
    bool snapshotGomoku=false;    // --gomoku [moves]: the snapshot is the gomoku table's 3D view
    int snapshotGomokuMoves=0;    // after this many moves played for both (12 seconds in)
    bool snapshotShogi=false;     // --shogi [moves]: the snapshot is the shogi table's 3D view
    int snapshotShogiMoves=0;     // after this many moves played for both (12 seconds in)
    bool snapshotHexWar=false;    // --hexwar [turns]: the snapshot is the hex war game's 3D view
    int snapshotHexWarTurns=0;    // after this many turns played for both (12 seconds in)
    bool snapshotChess=false;     // --chess [moves]: the snapshot is the chess table's 3D view
    int snapshotChessMoves=0;     // after this many moves played for both (12 seconds in)
    bool snapshotChessGoOn=false; // --chess-go: then both sides go on playing, live
    float snapshotChessPitch=-9,snapshotChessDistance=3.25f,snapshotChessUp=0;   // --chess-pitch <radians> [distance] [up]: the camera so (12 seconds in)
    std::wstring snapshotChessFen;      // --chess-fen <fen>: the game goes on from there (12 seconds in)
    std::wstring snapshotChessFrames;   // --chess-frames <folder> [every]: frames saved there while the men move
    double snapshotChessEvery=0.2;
    int snapshotChessPoint=-1,snapshotChessChosen=-1;   // --chess-point <square> <chosen>
    bool snapshotForts=false;     // --forts [moves]: the snapshot is the Three Forts table's 3D view
    int snapshotFortsMoves=0;     // after this many actions played for both (12 seconds in)
    bool snapshotBlockTower=false;   // --blocktower [turns [stage]]: the snapshot is the block tower's 3D view
    int snapshotBlockTowerTurns=0,snapshotBlockTowerStage=0;   // turns played for both (12 seconds in), then a stage (PlayBlockTowerMoves)
    bool snapshotPageOne=false;   // --pageone [moves]: the snapshot is the Page One table's 3D view
    int snapshotPageOneMoves=0;   // after this many steps played for both (12 seconds in)
    bool snapshotGinRummy=false;  // --ginrummy [moves]: the snapshot is the gin rummy table's 3D view
    int snapshotGinRummyMoves=0;  // after this many steps played for both (12 seconds in)
    bool snapshotPoker=false;     // --poker [moves]: the snapshot is the poker table's 3D view
    int snapshotPokerMoves=0;     // after this many steps played for both (12 seconds in)
    bool snapshotBlackjack=false; // --blackjack [moves]: the snapshot is the blackjack table's 3D view
    int snapshotBlackjackMoves=0; // after this many steps played for both (12 seconds in)
    bool snapshotOldMaid=false;   // --oldmaid [draws]: the snapshot is the Old Maid table's 3D view
    int snapshotOldMaidMoves=0;   // after this many draws made for both (12 seconds in)
    std::wstring snapshotAirHockeyCamera;   // --airhockey-camera pitch,distance,yaw
    int snapshotAirHockeySize=0;            // --airhockey-size 1-4: the pieces' size (the ini's otherwise)
    double snapshotAirHockeyAt=0;           // --airhockey-at <seconds>: the table opens then (a gesture under way first)
    bool snapshotRuins=false;   // --ruins [room]: the snapshot is the ruins' window, she starts in that room
    int snapshotRuinsRoom=0;
    std::wstring snapshotRuinsKeys;   // --ruins-play "R1.0 RZ0.3": the keys held in turn (PlayRuinsForTest)
    int snapshotMahjongMoves=0;   // after this many moves of a simple player
    std::wstring snapshotMahjongCamera;   // --mahjong-camera pitch,distance,y,z[,yaw]
    bool snapshotMahjongReach=false;      // --mahjong-reach [far]: she reaches for her river once seated
    bool snapshotMahjongReachFar=false;
    float snapshotSolidLift=0;            // --mahjong-solid-lift x: the table's solids raised by x (her upper body's lengths)
    std::wstring snapshotMahjongGesture;  // --mahjong-gesture name: she plays it once seated
    int snapshotFrames=60;
    std::optional<POINT> snapshotLook;
    std::wstring snapshotModel;   // --model <pmx>: model for this run only
    std::vector<std::wstring> snapshotWatchers;   // --watcher <pmx> (again for more): characters more, in the middle of the screen (they watch with --mahjong)
    int snapshotScale=0;          // --scale <percent>: resize through the menu path after start-up
    std::wstring snapshotActivity;   // --activity walk|sit|grab|fall: hold that generated activity
    std::wstring snapshotGesture;    // --gesture hip|wave|peace|...: hold that standing gesture
    // --clearance: step the gesture through its timeline (0.1 s a frame after 40 frames) and
    // write how close the forearms and hands come to the body at each step.
    bool snapshotClearance=false;
    std::wstring snapshotGaitTrace;   // --gait-trace <file>: the first character's GaitTrace each frame
    std::wstring snapshotOnlyGestures;   // --only-gestures a,b,...: leave every other gesture out
    // --character-gestures <n> a,b,...: character n (1 = the first) has a choice of its own, only those
    std::vector<std::pair<int,std::wstring>> snapshotCharacterGestures;
    std::vector<std::array<float,3>> clearance;
    std::vector<std::array<std::wstring,2>> clearanceBones;
    bool snapshotDoze=false;         // --doze: doze off from the start
    // --visit [listen <port|127.0.0.1:port> | join <host[:port]> [say <text>]]: the visiting
    // prototype in the menu, and (with listen or join) started at once; say: a line 6 s after connecting.
    std::wstring visitListen,visitJoin,visitSay,visitCode;
    std::array<std::wstring,2> snapshotGait;   // --walk-motion / --run-motion <vmd>: use that gait motion
    std::wstring snapshotFace;                 // --face-motion <vmd>: use that usual face
    std::optional<int> snapshotFps;           // --fps <n>: drawing rate for this run
    std::optional<bool> snapshotBlur;         // --motion-blur 0|1
    std::optional<int> snapshotIterations;    // --physics-iterations <n>
    std::optional<int> snapshotFilter;        // --physics-filter 0-3
    bool snapshotPlayMotion=false;            // --play-motion: play the opened motion at once
    int snapshotWalk=0;                       // --walk <px>: walk that far 3 s after start
    int snapshotWindowMotion=-1;              // --window-motion <n>: played in the --activity (sit, hang, walk)
    int snapshotDirection=1;                  // --direction -1|1: the way the --activity faces or goes
    int snapshotShove=0;                      // --shove <px>: moved that far 2 s after start
    std::wstring snapshotSay;                 // --say <text>: said in the bubble 1 s after start
    int snapshotClick=0;                      // --click head|body: 1 head, 2 body, 1.5 s after start
    double snapshotReset=-1;                  // --reset-pose <seconds>: the menu's reset then
    {
        int argc=0;
        LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
        for(int i=1;i<argc;++i)
        {
            const std::wstring arg=argv[i];
            if(arg==L"--snapshot"&&i+1<argc)
            {
                snapshotPath=argv[++i];
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotFrames=std::max(1,_wtoi(argv[++i]));
            }
            else if(arg==L"--mahjong-camera"&&i+1<argc)snapshotMahjongCamera=argv[++i];
            else if(arg==L"--mahjong-after"&&i+1<argc)snapshotMahjongAfter=_wtof(argv[++i]);
            else if(arg==L"--mahjong-reach")
            {
                snapshotMahjongReach=true;
                if(i+1<argc&&std::wstring(argv[i+1])==L"far"){snapshotMahjongReachFar=true;++i;}
            }
            else if(arg==L"--mahjong-solid-lift"&&i+1<argc)snapshotSolidLift=static_cast<float>(_wtof(argv[++i]));
            else if(arg==L"--no-solid-stops")MascotModel::SetSolidStops(false);
            else if(arg==L"--mahjong-gesture"&&i+1<argc)snapshotMahjongGesture=argv[++i];
            else if(arg==L"--airhockey")snapshotAirHockey=true;
            else if(arg==L"--tabletennis")snapshotTableTennis=true;
            else if(arg==L"--bowling")
            {
                snapshotBowling=true;
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotBowlingStage=_wtoi(argv[++i]);
            }
            else if(arg==L"--bowling-camera"&&i+1<argc)snapshotBowlingCamera=argv[++i];
            else if(arg==L"--bowling-level"&&i+1<argc)snapshotBowlingLevel=_wtoi(argv[++i]);
            else if(arg==L"--tabletennis-camera"&&i+1<argc)snapshotTableTennisCamera=argv[++i];
            else if(arg==L"--tabletennis-level"&&i+1<argc)snapshotTableTennisLevel=_wtoi(argv[++i]);
            else if(arg==L"--tabletennis-aim"&&i+1<argc){snapshotTableTennis=true;snapshotTableTennisAim=static_cast<float>(_wtof(argv[++i]));}
            else if(arg==L"--golf")snapshotGolf=true;
            else if(arg==L"--golf-gauge"&&i+1<argc){snapshotGolf=true;snapshotGolfGauge=argv[++i];}
            else if(arg==L"--golf-seed"&&i+1<argc)snapshotGolfSeed=static_cast<std::uint32_t>(_wtoi(argv[++i]));
            else if(arg==L"--golf-bones")snapshotGolfBones=true;
            else if(arg==L"--golf-special"&&i+1<argc){snapshotGolf=true;snapshotGolfSpecial=_wtoi(argv[++i]);}
            else if(arg==L"--golf-ace"){snapshotGolf=true;snapshotGolfAce=true;}
            else if(arg==L"--golf-round"&&i+1<argc){snapshotGolf=true;snapshotGolfRound=argv[++i];}
            else if(arg==L"--golf-hole"&&i+1<argc){snapshotGolf=true;snapshotGolfHole=_wtoi(argv[++i]);}
            else if(arg==L"--golf-swing-vmd"&&i+1<argc)
            {
                snapshotGolf=true;
                snapshotGolfVmd=argv[++i];
                if(i+1<argc&&(iswdigit(argv[i+1][0])||argv[i+1][0]==L'.'))snapshotGolfPower=static_cast<float>(_wtof(argv[++i]));
                if(i+1<argc&&std::wstring(argv[i+1])==L"putter"){snapshotGolfPutter=true;++i;}
            }
            else if(arg==L"--golf-swing"&&i+1<argc)
            {
                snapshotGolf=true;
                snapshotGolfSwing=static_cast<float>(_wtof(argv[++i]));
                if(i+1<argc&&(iswdigit(argv[i+1][0])||argv[i+1][0]==L'-'))snapshotGolfYaw=static_cast<float>(_wtof(argv[++i]));
                if(i+1<argc&&(iswdigit(argv[i+1][0])||argv[i+1][0]==L'.'))snapshotGolfPower=static_cast<float>(_wtof(argv[++i]));
                if(i+1<argc&&std::wstring(argv[i+1])==L"putter"){snapshotGolfPutter=true;++i;}
            }
            else if(arg==L"--mahjong-later"&&i+1<argc)snapshotMahjongLater=_wtoi(argv[++i]);
            else if(arg==L"--airhockey-camera"&&i+1<argc)snapshotAirHockeyCamera=argv[++i];
            else if(arg==L"--airhockey-size"&&i+1<argc)snapshotAirHockeySize=_wtoi(argv[++i]);
            else if(arg==L"--airhockey-at"&&i+1<argc)snapshotAirHockeyAt=_wtof(argv[++i]);
            else if(arg==L"--ruins")
            {
                snapshotRuins=true;
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotRuinsRoom=_wtoi(argv[++i]);
            }
            else if(arg==L"--ruins-play"&&i+1<argc)snapshotRuinsKeys=argv[++i];
            else if(arg==L"--own-lines"&&i+1<argc)app.ownLines=argv[++i];
            else if(arg==L"--forts-strength"&&i+1<argc)app.fortsStrength=argv[++i];
            else if(arg==L"--forts-collection"&&i+1<argc)app.fortsCollection=argv[++i];
            else if(arg==L"--golf-progress"&&i+1<argc)app.golfProgress=argv[++i];
            else if(arg==L"--golf-weather"&&i+1<argc){snapshotGolf=true;snapshotGolfWeather=_wtoi(argv[++i]);}
            else if(arg==L"--oldmaid")
            {
                snapshotOldMaid=true;
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotOldMaidMoves=_wtoi(argv[++i]);
            }
            else if(arg==L"--chess")
            {
                snapshotChess=true;
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotChessMoves=_wtoi(argv[++i]);
            }
            else if(arg==L"--chess-go")snapshotChessGoOn=true;
            else if(arg==L"--chess-pitch"&&i+3<argc)
            {
                snapshotChessPitch=static_cast<float>(_wtof(argv[++i]));
                snapshotChessDistance=static_cast<float>(_wtof(argv[++i]));
                snapshotChessUp=static_cast<float>(_wtof(argv[++i]));
            }
            else if(arg==L"--chess-fen"&&i+1<argc)snapshotChessFen=argv[++i];
            else if(arg==L"--chess-frames"&&i+1<argc)
            {
                snapshotChessFrames=argv[++i];
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotChessEvery=_wtof(argv[++i]);
            }
            else if(arg==L"--chess-point"&&i+2<argc)
            {
                snapshotChessPoint=_wtoi(argv[++i]);
                snapshotChessChosen=_wtoi(argv[++i]);
            }
            else if(arg==L"--forts")
            {
                snapshotForts=true;
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotFortsMoves=_wtoi(argv[++i]);
            }
            else if(arg==L"--blocktower")
            {
                snapshotBlockTower=true;
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotBlockTowerTurns=_wtoi(argv[++i]);
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotBlockTowerStage=_wtoi(argv[++i]);
            }
            else if(arg==L"--pageone")
            {
                snapshotPageOne=true;
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotPageOneMoves=_wtoi(argv[++i]);
            }
            else if(arg==L"--ginrummy")
            {
                snapshotGinRummy=true;
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotGinRummyMoves=_wtoi(argv[++i]);
            }
            else if(arg==L"--poker")
            {
                snapshotPoker=true;
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotPokerMoves=_wtoi(argv[++i]);
            }
            else if(arg==L"--blackjack")
            {
                snapshotBlackjack=true;
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotBlackjackMoves=_wtoi(argv[++i]);
            }
            else if(arg==L"--solitaire")
            {
                snapshotSolitaire=true;
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotSolitaireMoves=_wtoi(argv[++i]);
                if(i+1<argc&&std::wstring(argv[i+1])==L"together"){snapshotSolitaireTogether=true;++i;}
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotSolitaireLayout=_wtoi(argv[++i]);
            }
            else if(arg==L"--gomoku")
            {
                snapshotGomoku=true;
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotGomokuMoves=_wtoi(argv[++i]);
            }
            else if(arg==L"--shogi")
            {
                snapshotShogi=true;
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotShogiMoves=_wtoi(argv[++i]);
            }
            else if(arg==L"--hexwar")
            {
                snapshotHexWar=true;
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotHexWarTurns=_wtoi(argv[++i]);
            }
            else if(arg==L"--othello")
            {
                snapshotOthello=true;
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotOthelloMoves=_wtoi(argv[++i]);
            }
            else if(arg==L"--hanafuda")
            {
                snapshotHanafuda=true;
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotHanafudaMoves=_wtoi(argv[++i]);
            }
            else if(arg==L"--mahjong")
            {
                snapshotMahjong=true;
                if(i+1<argc&&iswdigit(argv[i+1][0]))snapshotMahjongMoves=_wtoi(argv[++i]);
            }
            else if(arg==L"--model"&&i+1<argc)
            {
                snapshotModel=argv[++i];
            }
            else if(arg==L"--watcher"&&i+1<argc)snapshotWatchers.push_back(argv[++i]);
            else if(arg==L"--scale"&&i+1<argc)
            {
                snapshotScale=_wtoi(argv[++i]);
            }
            else if(arg==L"--activity"&&i+1<argc)
            {
                snapshotActivity=argv[++i];
            }
            else if(arg==L"--gesture"&&i+1<argc)
            {
                snapshotGesture=argv[++i];
            }
            else if(arg==L"--gpu-quirk"&&i+1<argc)
            {
                MascotRenderer::SimulateQuirk(argv[++i]);   // old-driver, whole-resolve or msaa-draws-nothing
            }
            else if(arg==L"--window-clip"&&i+1<argc)
            {
                MascotModel::AddWindowClipFile(argv[++i]);   // tried as a built-in window motion (window<n> after the embedded ones)
            }
            else if(arg==L"--idle-clip"&&i+1<argc)
            {
                MascotModel::AddIdleClipFile(argv[++i]);   // tried as a built-in idle clip (clip<n> after the embedded ones)
            }
            else if(arg==L"--only-gestures"&&i+1<argc)
            {
                snapshotOnlyGestures=argv[++i];
            }
            else if(arg==L"--character-gestures"&&i+2<argc)
            {
                const int n=_wtoi(argv[++i]);
                snapshotCharacterGestures.push_back({n,argv[++i]});
            }
            else if(arg==L"--clearance")
            {
                snapshotClearance=true;
            }
            else if(arg==L"--gait-trace"&&i+1<argc)snapshotGaitTrace=argv[++i];
            else if(arg==L"--play-motion")
            {
                snapshotPlayMotion=true;
            }
            else if(arg==L"--walk"&&i+1<argc)
            {
                snapshotWalk=_wtoi(argv[++i]);
            }
            else if(arg==L"--say"&&i+1<argc)
            {
                snapshotSay=argv[++i];
            }
            else if(arg==L"--shove"&&i+1<argc)
            {
                snapshotShove=_wtoi(argv[++i]);
            }
            else if(arg==L"--click"&&i+1<argc)
            {
                snapshotClick=std::wstring(argv[++i])==L"head"?1:2;
            }
            else if(arg==L"--reset-pose"&&i+1<argc)
            {
                snapshotReset=_wtof(argv[++i]);
            }
            else if(arg==L"--direction"&&i+1<argc)
            {
                snapshotDirection=_wtoi(argv[++i])<0?-1:1;
            }
            else if(arg==L"--perch-window"&&i+1<argc)
            {
                app.perchWindowTitle=argv[++i];
            }
            else if(arg==L"--window-motion"&&i+1<argc)
            {
                snapshotWindowMotion=_wtoi(argv[++i]);
            }
            else if(arg==L"--rest-pose"&&i+1<argc)
            {
                const std::wstring pose=argv[++i];
                app.forcedRestPose=pose==L"sit"?Activity::Sit:pose==L"hang"?Activity::Hang:Activity::Idle;
            }
            else if(arg==L"--view-yaw"&&i+1<argc)
            {
                app.viewYaw=DirectX::XMConvertToRadians(static_cast<float>(_wtof(argv[++i])));
            }
            else if((arg==L"--walk-motion"||arg==L"--run-motion")&&i+1<argc)
            {
                snapshotGait[arg==L"--walk-motion"?0:1]=argv[++i];
            }
            else if(arg==L"--face-motion"&&i+1<argc)snapshotFace=argv[++i];
            else if(arg==L"--pretend-version"&&i+1<argc)
            {
                PretendVersion(argv[++i]);   // an update to the latest release is offered (and checked at once)
                app.nextUpdateCheck=5;
            }
            else if(arg==L"--visit")
            {
                visit.menu=true;
                if(i+2<argc&&std::wstring(argv[i+1])==L"listen"){visitListen=argv[i+2];i+=2;}
                else if(i+2<argc&&std::wstring(argv[i+1])==L"join"){visitJoin=argv[i+2];i+=2;}
                else if(i+2<argc&&std::wstring(argv[i+1])==L"find"){visit.findAuto=_wtoi(argv[i+2]);i+=2;}
                if(i+2<argc&&std::wstring(argv[i+1])==L"code"){visitCode=argv[i+2];i+=2;}
                if(i+2<argc&&std::wstring(argv[i+1])==L"say"){visitSay=argv[i+2];i+=2;}
                // Two on one computer: the other's copy is shown this far over, clear of her own window.
                if(i+2<argc&&std::wstring(argv[i+1])==L"shift"){visit.shift=static_cast<float>(_wtof(argv[i+2]));i+=2;}
                if(i+1<argc&&std::wstring(argv[i+1])==L"latemarks"){visit.lateMarks=true;++i;}
                if(i+3<argc&&std::wstring(argv[i+1])==L"hold"){visit.holdAt=_wtof(argv[i+2]);visit.holdFor=_wtof(argv[i+3]);i+=3;}
                if(i+1<argc&&std::wstring(argv[i+1])==L"log"){visit.logging=true;++i;}
                if(i+2<argc&&std::wstring(argv[i+1])==L"game"){visit.autoGame=argv[i+2];i+=2;}
                if(i+1<argc&&std::wstring(argv[i+1])==L"auto"){visit.autoPlay=true;++i;}
                if(i+2<argc&&std::wstring(argv[i+1])==L"floor"){visit.floorLimit=static_cast<float>(_wtof(argv[i+2]));i+=2;}
            }
            else if(arg==L"--banter")
            {
                app.banterRequested=true;   // two characters start talking a few seconds after start
            }
            else if(arg==L"--doze")
            {
                snapshotDoze=true;
            }
            else if(arg==L"--light"&&i+2<argc)
            {
                app.settings.lightAzimuth=_wtoi(argv[i+1]);
                app.settings.lightElevation=_wtoi(argv[i+2]);
                i+=2;
            }
            else if(arg==L"--self-shadow"&&i+1<argc)
            {
                app.settings.selfShadow=_wtoi(argv[++i])!=0;
            }
            else if(arg==L"--motion-blur"&&i+1<argc)
            {
                snapshotBlur=_wtoi(argv[++i])!=0;
            }
            else if(arg==L"--physics-iterations"&&i+1<argc)
            {
                snapshotIterations=std::clamp(_wtoi(argv[++i]),1,100);
            }
            else if(arg==L"--physics-filter"&&i+1<argc)
            {
                snapshotFilter=std::clamp(_wtoi(argv[++i]),0,3);
            }
            else if(arg==L"--fps"&&i+1<argc)
            {
                snapshotFps=std::clamp(_wtoi(argv[++i]),5,120);
            }
            else if(arg==L"--look"&&i+2<argc)
            {
                snapshotLook=POINT{_wtoi(argv[i+1]),_wtoi(argv[i+2])};
                i+=2;
            }
        }
        LocalFree(argv);
    }

    // DLLs loaded by name from here on are not looked for in the current folder (a model or
    // motion folder could carry a planted copy). GPU drivers keep their own search paths.
    SetDllDirectoryW(L"");
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);

    // Diagnostics: --reading <text> <out.txt> writes the hiragana reading the lip-sync uses.
    {
        int argc=0;
        LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
        // The bubbles as set (for the window shots below too), unless --bubble-font <name> or
        // --bubble-size <percent> say otherwise; --words <text>: said in the mini games' window shots.
        for(int i=1;i+1<argc;++i)
        {
            const std::wstring arg=argv[i];
            if(arg==L"--bubble-font"){bubbleFontArg=argv[++i];bubbleFontGiven=true;}
            else if(arg==L"--bubble-size")bubbleSizeArg=std::clamp(_wtoi(argv[++i]),50,300);
            else if(arg==L"--words")SetSampleWords(argv[++i]);
        }
        {
            Settings set;
            set.Load(Settings::DefaultPath());
            ApplyBubbleText(set);
        }
        // --settings-shot <out.png> [tab]: the settings window as the settings fill it, on that
        // tab (from 0); nothing is saved.
        if(argc>=3&&std::wstring(argv[1])==L"--settings-shot")
        {
            Settings set;
            set.Load(Settings::DefaultPath());
            SetLanguage(set.language);
            ShowSettingsWindow(nullptr,{set,false,set.characters.front(),{},nullptr,{},{},{}},[](const SettingsChoice&){},[](int,int){},[]{});
            bool saved=false;
            if(HWND window=SettingsWindowHandle())
            {
                if(HWND tabs=FindWindowExW(window,nullptr,WC_TABCONTROLW,nullptr);tabs&&argc>=4)
                {
                    TabCtrl_SetCurSel(tabs,_wtoi(argv[3]));
                    NMHDR n{tabs,static_cast<UINT_PTR>(GetDlgCtrlID(tabs)),TCN_SELCHANGE};
                    SendMessageW(window,WM_NOTIFY,n.idFrom,reinterpret_cast<LPARAM>(&n));
                }
                for(MSG msg;PeekMessageW(&msg,nullptr,0,0,PM_REMOVE);){TranslateMessage(&msg);DispatchMessageW(&msg);}
                RECT r{};
                GetWindowRect(window,&r);
                const int w=r.right-r.left,h=r.bottom-r.top;
                BITMAPINFO info{};
                info.bmiHeader={sizeof(BITMAPINFOHEADER),w,-h,1,32,BI_RGB};
                void* bits=nullptr;
                HDC screen=GetDC(nullptr),memory=CreateCompatibleDC(screen);
                if(HBITMAP dib=CreateDIBSection(screen,&info,DIB_RGB_COLORS,&bits,nullptr,0))
                {
                    HGDIOBJ old=SelectObject(memory,dib);
                    PrintWindow(window,memory,PW_RENDERFULLCONTENT);
                    GdiFlush();
                    auto* p=static_cast<std::uint8_t*>(bits);
                    for(size_t i=0;i<static_cast<size_t>(w)*h;++i)p[i*4+3]=255;
                    saved=WritePng(argv[2],static_cast<UINT>(w),static_cast<UINT>(h),static_cast<UINT>(w*4),p);
                    SelectObject(memory,old);
                    DeleteObject(dib);
                }
                DeleteDC(memory);
                ReleaseDC(nullptr,screen);
                DestroyWindow(window);
            }
            LocalFree(argv);
            return saved?0:1;
        }
        // --voice-test <VOICEVOX folder | engine address> <style id> <out.wav> [style strength]:
        // say a line with VOICEVOX's files directly (no engine) or with the engine at http://...
        // (AivisSpeech's style strength, 1 by default; for Irodori-TTS, port 8088, the voice's name
        // in place of the style id and its description in place of the strength), writing the sound, and the error or
        // when each syllable is said (to out.wav.txt).
        if(argc>=5&&std::wstring(argv[1])==L"--voice-test")
        {
            const std::wstring where=argv[2];
            const bool engine=where.starts_with(L"http://")||where.starts_with(L"https://");
            VoiceClip clip;
            const bool irodori=engine&&IsIrodori(where);
            const std::wstring line=L"こんにちは。今日もいっしょに、がんばろうね。";
            const std::wstring error=MakeVoiceClip({!engine,engine?where:std::wstring(),engine?std::wstring():where,argc>=6&&!irodori?_wtof(argv[5]):1.0,
                                                    irodori?argv[3]:L"",irodori&&argc>=6?argv[5]:L""},_wtoi(argv[3]),line,clip);
            if(error.empty())FitSyllables(clip,line);
            if(error.empty()){std::ofstream out(std::filesystem::path(argv[4]),std::ios::binary);out.write(clip.wav.data(),static_cast<std::streamsize>(clip.wav.size()));}
            std::wstring report=error;
            if(error.empty())
            {
                report=L"ok "+std::to_wstring(clip.wav.size())+L" bytes, "+std::to_wstring(clip.seconds)+L" s\n";
                for(const auto& [at,mora]:clip.morae)report+=std::to_wstring(at)+L"\t"+mora+L"\n";
            }
            const int n=WideCharToMultiByte(CP_UTF8,0,report.c_str(),static_cast<int>(report.size()),nullptr,0,nullptr,nullptr);
            std::string text(static_cast<size_t>(n),'\0');
            WideCharToMultiByte(CP_UTF8,0,report.c_str(),static_cast<int>(report.size()),text.data(),n,nullptr,nullptr);
            std::ofstream(std::filesystem::path(std::wstring(argv[4])+L".txt"),std::ios::binary)<<text;
            LocalFree(argv);
            return 0;
        }
        // --calendar-test <in.ics> <out.txt>: the events an iCal file has from today for three
        // days, as they would be read from Google Calendar.
        if(argc>=4&&std::wstring(argv[1])==L"--calendar-test")
        {
            std::ifstream in(std::filesystem::path(argv[2]),std::ios::binary);
            std::stringstream buffer;
            buffer<<in.rdbuf();
            const std::int64_t now=Now(),from=DayEnd(now)-24*60*60;
            SetLanguage(L"ja");
            if(FILE* out=nullptr;_wfopen_s(&out,argv[3],L"w, ccs=UTF-8")==0&&out)
            {
                for(const CalendarEvent& e:ReadCalendar(buffer.str(),from,DayEnd(DayEnd(DayEnd(now)+3600)+3600)))
                    fwprintf(out,L"%s\t%s\t%s\n",(DayText(DateOf(e.start),now)+L" "+TimeText(e.start,e.start)).c_str(),e.allDay?L"all-day":L"",e.title.c_str());
                fclose(out);
            }
            LocalFree(argv);
            return 0;
        }
        // --plan-test <in.txt> <out.txt>: how each line (UTF-8) is read as a timer, reminder or
        // to-do request, without the LLM.
        if(argc>=4&&std::wstring(argv[1])==L"--plan-test")
        {
            std::ifstream in(std::filesystem::path(argv[2]),std::ios::binary);
            std::stringstream buffer;
            buffer<<in.rdbuf();
            const std::string bytes=buffer.str();
            std::wstring all(static_cast<size_t>(MultiByteToWideChar(CP_UTF8,0,bytes.data(),static_cast<int>(bytes.size()),nullptr,0)),L'\0');
            MultiByteToWideChar(CP_UTF8,0,bytes.data(),static_cast<int>(bytes.size()),all.data(),static_cast<int>(all.size()));
            static constexpr const wchar_t* Kinds[]={L"none",L"timer",L"remind",L"todo-add",L"todo-done",L"todo-list",L"alarm-list",L"cancel-timers",L"today",L"focus-start",L"focus-stop"};
            const std::int64_t now=Now();
            std::wstringstream lines(all);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[3],L"w, ccs=UTF-8")==0&&out)
            {
                for(std::wstring line;std::getline(lines,line);)
                {
                    if(!line.empty()&&line.back()==L'\r')line.pop_back();
                    if(line.empty())continue;
                    const bool loose=line.rfind(L"~",0)==0;
                    const PlanRequest r=ReadPlanRequest(loose?line.substr(1):line,now,loose);
                    SetLanguage(std::any_of(line.begin(),line.end(),[](wchar_t c){return c>=0x3040;})?L"ja":L"en");
                    fwprintf(out,L"%s\t%s\t%s\t%s\t%s%s\t[%s]%s\n",line.c_str(),Kinds[static_cast<int>(r.kind)],
                             r.due?TimeText(r.due,now,r.days).c_str():L"",r.seconds?DurationText(r.seconds).c_str():L"",
                             r.days==RepeatDays::Every?L"daily":r.days?(L"days"+std::to_wstring(r.days)).c_str():L"",r.sure?L"":L"unsure",r.text.c_str(),r.deadline.empty()?L"":(L" due "+r.deadline).c_str());
                }
                fclose(out);
            }
            LocalFree(argv);
            return 0;
        }
        // --mahjong-test <in.txt> <out.txt>: the mahjong hands written in a file (UTF-8; the
        // format is with Mahjong::CheckHands), checked for their yaku, fu, points and waits.
        if(argc>=4&&std::wstring(argv[1])==L"--mahjong-test")
        {
            std::ifstream in(std::filesystem::path(argv[2]),std::ios::binary);
            std::stringstream buffer;
            buffer<<in.rdbuf();
            const std::string bytes=buffer.str();
            std::wstring cases(static_cast<size_t>(MultiByteToWideChar(CP_UTF8,0,bytes.data(),static_cast<int>(bytes.size()),nullptr,0)),L'\0');
            MultiByteToWideChar(CP_UTF8,0,bytes.data(),static_cast<int>(bytes.size()),cases.data(),static_cast<int>(cases.size()));
            const std::wstring report=Mahjong::CheckHands(cases);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[3],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.find(L" 0 failed")!=std::wstring::npos?0:1;
        }
        // --oldmaid-shot <out.png> [draws] [seed]: the Old Maid window (2D) after some draws.
        if(argc>=3&&std::wstring(argv[1])==L"--oldmaid-shot")
        {
            const bool saved=SaveOldMaidShot(argv[2],argc>=4?_wtoi(argv[3]):4,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            LocalFree(argv);
            return saved?0:1;
        }
        // --oldmaid-play-test <out.txt> [count] [seed]: whole games drawn at random (OldMaid::CheckPlaying).
        // --oldmaid-test <out.txt>: set deals and draws checked (OldMaid::CheckRules).
        if(argc>=3&&(std::wstring(argv[1])==L"--oldmaid-play-test"||std::wstring(argv[1])==L"--oldmaid-test"))
        {
            const std::wstring report=std::wstring(argv[1])==L"--oldmaid-test"?OldMaid::CheckRules():
                                      OldMaid::CheckPlaying(argc>=4?_wtoi(argv[3]):1000,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.starts_with(L"0 ")?0:1;
        }
        // --chess-shot <out.png> [moves] [seed]: the chess window (2D) after some moves.
        if(argc>=3&&std::wstring(argv[1])==L"--chess-shot")
        {
            const bool saved=SaveChessShot(argv[2],argc>=4?_wtoi(argv[3]):10,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            LocalFree(argv);
            return saved?0:1;
        }
        // --chess-play-test <out.txt> [count] [seed] [seconds]: whole games against her (Chess::CheckPlaying).
        // --chess-test <out.txt>: the moves counted from known positions, the rules (Chess::CheckRules).
        if(argc>=3&&(std::wstring(argv[1])==L"--chess-play-test"||std::wstring(argv[1])==L"--chess-test"))
        {
            const std::wstring report=std::wstring(argv[1])==L"--chess-test"?Chess::CheckRules():
                                      Chess::CheckPlaying(argc>=4?_wtoi(argv[3]):4,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1,argc>=6?_wtof(argv[5]):0.1);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.starts_with(L"0 ")?0:1;
        }
        // --forts-shot <out.png> [moves] [seed] [choose|redraw|play|unit|help]: the Three Forts window (2D).
        if(argc>=3&&std::wstring(argv[1])==L"--forts-shot")
        {
            const bool saved=SaveFortsShot(argv[2],argc>=4?_wtoi(argv[3]):10,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1,argc>=6?argv[5]:L"");
            LocalFree(argv);
            return saved?0:1;
        }
        // --forts-play-test <out.txt> [count] [seed]: whole games of hers against each style (Forts::CheckPlaying).
        // --forts-test <out.txt>: set boards played out (Forts::CheckRules).
        // --forts-level-test <out.txt> [count] [seed]: how she does at each level (Forts::CheckLevels).
        if(argc>=3&&(std::wstring(argv[1])==L"--forts-play-test"||std::wstring(argv[1])==L"--forts-test"||std::wstring(argv[1])==L"--forts-level-test"))
        {
            const std::wstring report=std::wstring(argv[1])==L"--forts-test"?Forts::CheckRules():
                                      std::wstring(argv[1])==L"--forts-level-test"?Forts::CheckLevels(argc>=4?_wtoi(argv[3]):30,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1):
                                      Forts::CheckPlaying(argc>=4?_wtoi(argv[3]):30,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.starts_with(L"0 ")?0:1;
        }
        // --pageone-shot <out.png> [moves] [seed] [help]: the Page One window (2D) after some steps.
        if(argc>=3&&std::wstring(argv[1])==L"--pageone-shot")
        {
            const bool saved=SavePageOneShot(argv[2],argc>=4?_wtoi(argv[3]):10,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1,argc>=6);
            LocalFree(argv);
            return saved?0:1;
        }
        // --blocktower-play-test <out.txt> [count] [seed]: whole towers of hers against each style (BlockTower::CheckPlaying).
        // --blocktower-test <out.txt>: the tower's physics and rules (BlockTower::CheckRules).
        if(argc>=3&&(std::wstring(argv[1])==L"--blocktower-play-test"||std::wstring(argv[1])==L"--blocktower-test"))
        {
            const std::wstring report=std::wstring(argv[1])==L"--blocktower-test"?BlockTower::CheckRules():
                                      BlockTower::CheckPlaying(argc>=4?_wtoi(argv[3]):10,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.starts_with(L"0 ")?0:1;
        }
        // --pageone-play-test <out.txt> [count] [seed]: whole games of hers against each style (PageOne::CheckPlaying).
        // --pageone-test <out.txt>: set hands played (PageOne::CheckRules).
        if(argc>=3&&(std::wstring(argv[1])==L"--pageone-play-test"||std::wstring(argv[1])==L"--pageone-test"))
        {
            const std::wstring report=std::wstring(argv[1])==L"--pageone-test"?PageOne::CheckRules():
                                      PageOne::CheckPlaying(argc>=4?_wtoi(argv[3]):100,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.starts_with(L"0 ")?0:1;
        }
        // --ginrummy-shot <out.png> [moves] [seed] [help]: the gin rummy window (2D) after some steps.
        if(argc>=3&&std::wstring(argv[1])==L"--ginrummy-shot")
        {
            const bool saved=SaveGinRummyShot(argv[2],argc>=4?_wtoi(argv[3]):10,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1,argc>=6);
            LocalFree(argv);
            return saved?0:1;
        }
        // --ginrummy-play-test <out.txt> [count] [seed]: whole games of hers against each style (GinRummy::CheckPlaying).
        // --ginrummy-test <out.txt>: set hands scored (GinRummy::CheckRules).
        if(argc>=3&&(std::wstring(argv[1])==L"--ginrummy-play-test"||std::wstring(argv[1])==L"--ginrummy-test"))
        {
            const std::wstring report=std::wstring(argv[1])==L"--ginrummy-test"?GinRummy::CheckRules():
                                      GinRummy::CheckPlaying(argc>=4?_wtoi(argv[3]):100,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.starts_with(L"0 ")?0:1;
        }
        // --poker-shot <out.png> [moves] [seed] [help]: the poker window (2D) after some steps.
        if(argc>=3&&std::wstring(argv[1])==L"--poker-shot")
        {
            const bool saved=SavePokerShot(argv[2],argc>=4?_wtoi(argv[3]):10,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1,argc>=6);
            LocalFree(argv);
            return saved?0:1;
        }
        // --poker-play-test <out.txt> [count] [seed]: whole games of hers against each style (Poker::CheckPlaying).
        // --poker-test <out.txt>: every seven cards counted, set hands checked (Poker::CheckRules).
        if(argc>=3&&(std::wstring(argv[1])==L"--poker-play-test"||std::wstring(argv[1])==L"--poker-test"))
        {
            const std::wstring report=std::wstring(argv[1])==L"--poker-test"?Poker::CheckRules():
                                      Poker::CheckPlaying(argc>=4?_wtoi(argv[3]):100,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.starts_with(L"0 ")?0:1;
        }
        // --blackjack-shot <out.png> [moves] [seed]: the blackjack window (2D) after some steps.
        if(argc>=3&&std::wstring(argv[1])==L"--blackjack-shot")
        {
            const bool saved=SaveBlackjackShot(argv[2],argc>=4?_wtoi(argv[3]):10,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            LocalFree(argv);
            return saved?0:1;
        }
        // --blackjack-play-test <out.txt> [count] [seed]: whole games with the basic strategy (Blackjack::CheckPlaying).
        // --blackjack-test <out.txt>: set deals checked (Blackjack::CheckRules).
        if(argc>=3&&(std::wstring(argv[1])==L"--blackjack-play-test"||std::wstring(argv[1])==L"--blackjack-test"))
        {
            const std::wstring report=std::wstring(argv[1])==L"--blackjack-test"?Blackjack::CheckRules():
                                      Blackjack::CheckPlaying(argc>=4?_wtoi(argv[3]):200,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.starts_with(L"0 ")?0:1;
        }
        // --solitaire-shot <out.png> [pairs] [seed] [choose|alone|together|hint|stuck|end] [layout]: the window (2D).
        if(argc>=3&&std::wstring(argv[1])==L"--solitaire-shot")
        {
            const bool saved=SaveSolitaireShot(argv[2],argc>=4?_wtoi(argv[3]):10,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1,argc>=6?argv[5]:L"alone",argc>=7?_wtoi(argv[6]):0);
            return saved?0:1;
        }
        // --solitaire-test <out.txt>: the rules. --solitaire-play-test <out.txt> [count] [seed]: games played.
        if(argc>=3&&(std::wstring(argv[1])==L"--solitaire-play-test"||std::wstring(argv[1])==L"--solitaire-test"))
        {
            const std::wstring report=std::wstring(argv[1])==L"--solitaire-test"?Solitaire::CheckRules():
                                      Solitaire::CheckPlaying(argc>=4?_wtoi(argv[3]):20,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            FILE* file=nullptr;
            if(_wfopen_s(&file,argv[2],L"w, ccs=UTF-8")!=0||!file)return 1;
            fwprintf(file,L"%s",report.c_str());
            fclose(file);
            return 0;
        }
        // --gomoku-shot <out.png> [moves] [seed]: the gomoku window (2D) after some moves.
        if(argc>=3&&std::wstring(argv[1])==L"--gomoku-shot")
        {
            const bool saved=SaveGomokuShot(argv[2],argc>=4?_wtoi(argv[3]):10,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            LocalFree(argv);
            return saved?0:1;
        }
        // --gomoku-play-test <out.txt> [count] [seed]: whole games against her (Gomoku::CheckPlaying).
        // --gomoku-test <out.txt>: five, black's forbidden moves and her replies (Gomoku::CheckRules).
        if(argc>=3&&(std::wstring(argv[1])==L"--gomoku-play-test"||std::wstring(argv[1])==L"--gomoku-test"))
        {
            const std::wstring report=std::wstring(argv[1])==L"--gomoku-test"?Gomoku::CheckRules():
                                      Gomoku::CheckPlaying(argc>=4?_wtoi(argv[3]):40,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.starts_with(L"0 ")?0:1;
        }
        // --shogi-shot <out.png> [moves] [seed]: the shogi window (2D) after some moves.
        if(argc>=3&&std::wstring(argv[1])==L"--shogi-shot")
        {
            const bool saved=SaveShogiShot(argv[2],argc>=4?_wtoi(argv[3]):10,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            LocalFree(argv);
            return saved?0:1;
        }
        // --shogi-play-test <out.txt> [count] [seed] [seconds]: whole games against her (Shogi::CheckPlaying).
        // --shogi-test <out.txt>: the move counts, the rules and her mates (Shogi::CheckRules).
        if(argc>=3&&(std::wstring(argv[1])==L"--shogi-play-test"||std::wstring(argv[1])==L"--shogi-test"))
        {
            const std::wstring report=std::wstring(argv[1])==L"--shogi-test"?Shogi::CheckRules():
                                      Shogi::CheckPlaying(argc>=4?_wtoi(argv[3]):4,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1,argc>=6?_wtof(argv[5]):0.3);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.starts_with(L"0 ")?0:1;
        }
        // --hexwar-shot <out.png> [turns] [seed] [select|aim|fight|turn|orders|strike|end] [seconds]:
        // the hex war window (2D) after some turns, showing a unit chosen, an attack pointed at, a
        // battle or the "Your turn" band (seconds in), the orders' menu, a strike, or the end.
        if(argc>=3&&std::wstring(argv[1])==L"--hexwar-shot")
        {
            const bool saved=SaveHexWarShot(argv[2],argc>=4?_wtoi(argv[3]):3,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1,
                                            argc>=6?std::wstring(argv[5]):std::wstring(L"select"),argc>=7?_wtof(argv[6]):1.5);
            LocalFree(argv);
            return saved?0:1;
        }
        // --hexwar-sounds <out.wav>: a battle's sounds mixed as in play (HexWarSound.hpp).
        if(argc>=3&&std::wstring(argv[1])==L"--hexwar-sounds")
        {
            const bool saved=SaveHexWarSoundTest(argv[2]);
            LocalFree(argv);
            return saved?0:1;
        }
        // --hexwar-play-test <out.txt> [count] [seed]: whole games of her play (HexWar::CheckPlaying).
        // --hexwar-test <out.txt>: the rules on set positions (HexWar::CheckRules).
        if(argc>=3&&(std::wstring(argv[1])==L"--hexwar-play-test"||std::wstring(argv[1])==L"--hexwar-test"))
        {
            const std::wstring report=std::wstring(argv[1])==L"--hexwar-test"?HexWar::CheckRules():
                                      HexWar::CheckPlaying(argc>=4?_wtoi(argv[3]):10,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.starts_with(L"0 ")?0:1;
        }
        // --othello-shot <out.png> [moves] [seed]: the Othello window (2D) after some moves.
        if(argc>=3&&std::wstring(argv[1])==L"--othello-shot")
        {
            const bool saved=SaveOthelloShot(argv[2],argc>=4?_wtoi(argv[3]):10,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            LocalFree(argv);
            return saved?0:1;
        }
        // --othello-play-test <out.txt> [count] [seed]: whole games against her (Othello::CheckPlaying).
        // --othello-test <out.txt>: the moves counted from the start (Othello::CheckRules).
        if(argc>=3&&(std::wstring(argv[1])==L"--othello-play-test"||std::wstring(argv[1])==L"--othello-test"))
        {
            const std::wstring report=std::wstring(argv[1])==L"--othello-test"?Othello::CheckRules():
                                      Othello::CheckPlaying(argc>=4?_wtoi(argv[3]):100,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.starts_with(L"0 ")?0:1;
        }
        // --hanafuda-cards <out.png>: every hanafuda card's face.
        if(argc>=3&&std::wstring(argv[1])==L"--hanafuda-cards")
        {
            const bool saved=SaveHanafudaCards(argv[2]);
            LocalFree(argv);
            return saved?0:1;
        }
        // --hanafuda-shot <out.png> [moves] [seed] [koi|pick|end]: the hanafuda window (2D) after
        // some steps (or where you can first koi-koi, first pick, or a round's first yaku win).
        if(argc>=3&&std::wstring(argv[1])==L"--hanafuda-shot")
        {
            const bool saved=SaveHanafudaShot(argv[2],argc>=4?_wtoi(argv[3]):10,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1,argc>=6?argv[5]:L"");
            LocalFree(argv);
            return saved?0:1;
        }
        // --hanafuda-play-test <out.txt> [count] [seed]: whole games against her (Hanafuda::CheckPlaying).
        // --hanafuda-test <in.txt> <out.txt>: the yaku of piles taken (Hanafuda::CheckYaku).
        if(argc>=3&&(std::wstring(argv[1])==L"--hanafuda-play-test"||(std::wstring(argv[1])==L"--hanafuda-test"&&argc>=4)))
        {
            std::wstring report;
            if(std::wstring(argv[1])==L"--hanafuda-test")
            {
                std::wstring cases;
                if(FILE* in=nullptr;_wfopen_s(&in,argv[2],L"r, ccs=UTF-8")==0&&in)
                {
                    wchar_t line[1024];
                    while(fgetws(line,1024,in))cases+=line;
                    fclose(in);
                }
                report=Hanafuda::CheckYaku(cases);
            }
            else report=Hanafuda::CheckPlaying(argc>=4?_wtoi(argv[3]):300,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[std::wstring(argv[1])==L"--hanafuda-test"?3:2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.starts_with(L"0 ")?0:1;
        }
        // --mahjong-tiles <out.png>: every mahjong tile's face.
        if(argc>=3&&std::wstring(argv[1])==L"--mahjong-tiles")
        {
            const bool saved=SaveMahjongTiles(argv[2]);
            LocalFree(argv);
            return saved?0:1;
        }
        // --mahjong-sounds <folder>: the mahjong table's sounds as WAV files.
        if(argc>=3&&std::wstring(argv[1])==L"--mahjong-sounds")
        {
            const bool saved=SaveMahjongSounds(argv[2]);
            LocalFree(argv);
            return saved?0:1;
        }
        // --mahjong-shot <out.png> [moves] [seed] [riichi|tsumo]: the mahjong window after some
        // moves (or where you can first riichi, choosing its tile, or tsumo).
        if(argc>=3&&std::wstring(argv[1])==L"--mahjong-shot")
        {
            const bool saved=SaveMahjongShot(argv[2],argc>=4?_wtoi(argv[3]):20,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1,
                                             argc>=6?argv[5]:L"");
            LocalFree(argv);
            return saved?0:1;
        }
        // --golf-test <out.txt> [holes] [seed]: the clubs' carries, holes made and played by her (Golf::Check).
        if(argc>=3&&std::wstring(argv[1])==L"--golf-test")
        {
            const std::wstring report=Golf::Check(argc>=4?_wtoi(argv[3]):6,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.starts_with(L"0 wrong")?0:1;
        }
        // --bowling-test <out.txt> [games] [seed]: the scoring, throws at the rack, her games at each
        // strength (Bowling::Check).
        if(argc>=3&&std::wstring(argv[1])==L"--bowling-test")
        {
            const std::wstring report=Bowling::Check(argc>=4?_wtoi(argv[3]):10,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.find(L"\n0 wrong")!=std::wstring::npos?0:1;
        }
        // --tabletennis-sim <out.txt> [games] [seed]: table tennis games between the opponent at each
        // strength and a player swinging as the mouse does (TableTennis::CheckPlaying).
        if(argc>=3&&std::wstring(argv[1])==L"--tabletennis-sim")
        {
            const std::wstring report=TableTennis::CheckPlaying(argc>=4?_wtoi(argv[3]):20,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.starts_with(L"0 wrong")?0:1;
        }
        // --airhockey-sim <out.txt> [games] [seed] [speed 1-4] [size 1-4]: games between two of the
        // hover hockey opponent's players, checked throughout (AirHockey::Game's counts).
        if(argc>=3&&std::wstring(argv[1])==L"--airhockey-sim")
        {
            const std::wstring report=RunAirHockeySim(argc>=4?_wtoi(argv[3]):50,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1,argc>=6?_wtoi(argv[5]):0,argc>=7?_wtoi(argv[6]):0);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.starts_with(L"0 wrong")?0:1;
        }
        // --ruins-check <out.txt>: what is wrong with the ruins' map ("0 wrong" first when nothing).
        if(argc>=3&&std::wstring(argv[1])==L"--ruins-check")
        {
            const std::wstring report=CheckRuinsMap();
            if(FILE* out=nullptr;_wfopen_s(&out,argv[2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.starts_with(L"0 wrong")?0:1;
        }
        // --airhockey-shot <out.png> [seconds] [seed]: the hover hockey table after some play.
        if(argc>=3&&std::wstring(argv[1])==L"--airhockey-shot")
        {
            const bool saved=SaveAirHockeyShot(argv[2],argc>=4?_wtof(argv[3]):8,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            LocalFree(argv);
            return saved?0:1;
        }
        // --mahjong-play-test <out.txt> [count] [seed]: whole games against her (count of them each
        // way, 300 by default; see Mahjong::CheckPlaying), the tiles and points checked throughout.
        if(argc>=3&&std::wstring(argv[1])==L"--mahjong-play-test")
        {
            const std::wstring report=Mahjong::CheckPlaying(argc>=4?_wtoi(argv[3]):300,argc>=5?static_cast<std::uint32_t>(_wtoi(argv[4])):1);
            if(FILE* out=nullptr;_wfopen_s(&out,argv[2],L"w, ccs=UTF-8")==0&&out)
            {
                fputws(report.c_str(),out);
                fclose(out);
            }
            LocalFree(argv);
            return report.starts_with(L"0 wrong")?0:1;
        }
        const bool reading=argc>=4&&std::wstring(argv[1])==L"--reading";
        const std::wstring text=reading?argv[2]:L"",outPath=reading?argv[3]:L"";
        LocalFree(argv);
        if(reading)
        {
            if(FILE* out=nullptr;_wfopen_s(&out,outPath.c_str(),L"w, ccs=UTF-8")==0&&out)
            {
                fwprintf(out,L"%s\n",HiraganaReading(text).c_str());
                fclose(out);
            }
            CoUninitialize();
            return 0;
        }
    }

    // Diagnostics: --check-list <in.txt> <out.tsv> runs the humanoid / T-stance checks on
    // every PMX path listed (UTF-8, one per line) without opening a window.
    {
        int argc=0;
        LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);
        const bool check=argc>=4&&std::wstring(argv[1])==L"--check-list";
        const std::wstring listPath=check?argv[2]:L"",outPath=check?argv[3]:L"";
        LocalFree(argv);
        if(check)
        {
            FILE* in=nullptr;FILE* out=nullptr;
            if(_wfopen_s(&in,listPath.c_str(),L"r, ccs=UTF-8")!=0||!in)return 1;
            if(_wfopen_s(&out,outPath.c_str(),L"w, ccs=UTF-8")!=0||!out){fclose(in);return 1;}
            wchar_t line[2048];
            while(fgetws(line,2048,in))
            {
                std::wstring path=line;
                while(!path.empty()&&(path.back()==L'\n'||path.back()==L'\r'))path.pop_back();
                if(path.empty())continue;
                MascotModel probe;
                std::wstring error;
                const bool ok=probe.Load(path,{},false,60,error);
                for(auto& c:error)if(c==L'\n'||c==L'\t')c=L' ';
                const auto rest=probe.ArmRestAngles(),fix=probe.ArmCorrections();
                fwprintf(out,L"%s\t%.1f\t%.1f\t%.1f\t%s\n",ok?L"ok":L"ng",ok?rest[0]:0.0f,ok?fix[0]:0.0f,ok?fix[1]:0.0f,ok?path.c_str():error.c_str());
                fflush(out);
            }
            fclose(in);fclose(out);
            return 0;
        }
    }

    // The language first: the message below comes before the settings are read in full.
    {
        Settings early;
        early.Load(Settings::DefaultPath());
        SetLanguage(early.language);
    }

    // One mascot at a time (diagnostic runs excepted). The mutex goes away with the process,
    // or just before a restart starts the next one.
    HANDLE instanceMutex=nullptr;
    if(snapshotPath.empty())
    {
        instanceMutex=CreateMutexW(nullptr,FALSE,L"Local\\MikuMikuDesktopPerch");
        if(instanceMutex&&GetLastError()==ERROR_ALREADY_EXISTS)
        {
            MessageBoxW(nullptr,T(L"MikuMikuDesktopPerch はすでに起動しています。\n\nタスクトレイのアイコンを右クリックすると、メニューを開けます。",L"MikuMikuDesktopPerch is already running.\n\nRight-click its icon in the notification area for the menu."),
                        L"MikuMikuDesktopPerch",MB_ICONINFORMATION);
            CloseHandle(instanceMutex);
            CoUninitialize();
            return 0;
        }
    }

    app.settingsPath=Settings::DefaultPath();
    if(WIN32_FILE_ATTRIBUTE_DATA data{};GetFileAttributesExW(app.settingsPath.c_str(),GetFileExInfoStandard,&data))
    {
        SYSTEMTIME utc{},local{};
        FileTimeToSystemTime(&data.ftCreationTime,&utc);
        SystemTimeToTzSpecificLocalTime(nullptr,&utc,&local);
        wchar_t day[16]{};
        swprintf_s(day,L"%04d-%02d-%02d",local.wYear,local.wMonth,local.wDay);
        app.usingSince=day;
    }
    app.settings.Load(app.settingsPath);
    SetAlbumFolder(app.settings.albumFolder);
    ApplyBubbleText(app.settings);
    if(!app.usingSince.empty())
        for(const auto& c:app.settings.characters)if(!c.modelPath.empty())app.modelsBefore.insert(c.modelPath);
    SetLanguage(app.settings.language);
    MascotRenderer::PreferGpu(app.settings.gpu);
    app.diagnostic=!snapshotPath.empty();
    if(!app.diagnostic)
    {
        OpenLog();
        OSVERSIONINFOW os{sizeof(os)};
        if(const auto rtlGetVersion=reinterpret_cast<LONG(WINAPI*)(OSVERSIONINFOW*)>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"),"RtlGetVersion")))rtlGetVersion(&os);
        Log(L"MikuMikuDesktopPerch %s on Windows %lu.%lu.%lu, system DPI %u",CurrentVersion().c_str(),os.dwMajorVersion,os.dwMinorVersion,os.dwBuildNumber,GetDpiForSystem());
        EnumDisplayMonitors(nullptr,nullptr,[](HMONITOR monitor,HDC,LPRECT,LPARAM)->BOOL{
            MONITORINFO info{sizeof(info)};
            GetMonitorInfoW(monitor,&info);
            const RECT& r=info.rcMonitor;
            const RECT& w=info.rcWork;
            Log(L"monitor %ld,%ld-%ld,%ld, work area %ld,%ld-%ld,%ld%s",r.left,r.top,r.right,r.bottom,w.left,w.top,w.right,w.bottom,info.dwFlags&MONITORINFOF_PRIMARY?L", primary":L"");
            return TRUE;},0);
        app.planner.Load();
    }
    if(app.diagnostic)
    {
        // Diagnostic runs must not overwrite the user's settings, and show the first character only
        // (and the watchers, --watcher).
        wchar_t temp[MAX_PATH]{};
        GetTempPathW(MAX_PATH,temp);
        app.settingsPath=std::wstring(temp)+L"MikuMikuDesktopPerch_snapshot.ini";
        app.settings.characters.resize(1);
        if(!snapshotModel.empty())app.settings.characters[0].modelPath=snapshotModel;
        if(snapshotFps)app.settings.fps=*snapshotFps;
        if(snapshotClearance)app.settings.physics=false;   // the same body every run, to compare
        if(!snapshotOnlyGestures.empty())
        {
            app.settings.disabledGestures.clear();
            const std::wstring only=L","+snapshotOnlyGestures+L",";
            for(const auto& [key,label]:MascotModel::IdleGestureChoices())
                if(only.find(L","+key+L",")==std::wstring::npos)app.settings.disabledGestures.push_back(key);
        }
        if(snapshotBlur)app.settings.motionBlur=*snapshotBlur;
        if(snapshotIterations)app.settings.physicsIterations=*snapshotIterations;
        if(snapshotFilter)app.settings.physicsFilter=*snapshotFilter;
        app.settings.characters[0].x=-1;
        for(const auto& watcher:snapshotWatchers)
        {
            auto c=app.settings.characters[0];
            c.modelPath=watcher;
            c.x=GetSystemMetrics(SM_CXSCREEN)/2-200;
            c.ownGestures=false;
            app.settings.characters.push_back(c);
        }
        if(!snapshotCharacterGestures.empty())
        {
            for(const auto& [n,list]:snapshotCharacterGestures)
            {
                if(n<1||n>static_cast<int>(app.settings.characters.size()))continue;
                auto& c=app.settings.characters[static_cast<size_t>(n-1)];
                c.ownGestures=true;
                c.disabledGestures.clear();
                const std::wstring only=L","+list+L",";
                for(const auto& [key,label]:MascotModel::IdleGestureChoices())
                    if(only.find(L","+key+L",")==std::wstring::npos)c.disabledGestures.push_back(key);
            }
            // Through the file and back, as the next start reads it.
            app.settings.Save(app.settingsPath);
            app.settings.Load(app.settingsPath);
        }
        app.settings.autoBehavior=false;app.settings.windowMode=false;app.settings.chatInitiative=false;
    }

    WNDCLASSEXW wc{sizeof(wc)};
    wc.lpfnWndProc=WindowProc;
    wc.style=CS_DBLCLKS;   // a double-click on her opens the chat
    wc.hInstance=instance;
    wc.hCursor=LoadCursorW(nullptr,IDC_HAND);
    // res/MikuMikuDesktopPerch.rc: icon 1, at the sizes the shell asks for.
    wc.hIcon=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(1),IMAGE_ICON,GetSystemMetrics(SM_CXICON),GetSystemMetrics(SM_CYICON),LR_DEFAULTCOLOR));
    wc.hIconSm=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(1),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_DEFAULTCOLOR));
    wc.lpszClassName=WindowClass;
    RegisterClassExW(&wc);
    WNDCLASSEXW control=wc;
    control.lpfnWndProc=ControlProc;
    control.style=0;
    control.lpszClassName=ControlClass;
    RegisterClassExW(&control);
    // Never shown: it only holds the tray icon and outlives the characters' windows.
    app.hwnd=CreateWindowExW(WS_EX_TOOLWINDOW,ControlClass,L"MikuMikuDesktopPerch",WS_POPUP,0,0,0,0,nullptr,nullptr,instance,nullptr);
    RegisterAlbumHotkey();
    if(!app.hwnd)return 1;

    // Tests (--perch-window test): a plain window of the app's own to rest on and move along,
    // whichever window is in front.
    if(app.perchWindowTitle==L"test")
    {
        WNDCLASSEXW surface{sizeof(surface)};
        surface.lpfnWndProc=DefWindowProcW;
        surface.hInstance=instance;
        surface.hCursor=LoadCursorW(nullptr,IDC_ARROW);
        surface.hbrBackground=reinterpret_cast<HBRUSH>(COLOR_WINDOW+1);
        surface.lpszClassName=L"MikuMikuDesktopPerchTestSurface";
        RegisterClassExW(&surface);
        app.perchWindowTitle=L"MikuMikuDesktopPerch test surface";
        const RECT work=WorkAreaAt({0,0});
        const int w=(work.right-work.left)/2,h=(work.bottom-work.top)/4;
        CreateWindowExW(0,surface.lpszClassName,app.perchWindowTitle.c_str(),WS_OVERLAPPEDWINDOW|WS_VISIBLE,
                        work.left+(work.right-work.left-w)/2,work.bottom-h-(work.bottom-work.top)/6,w,h,nullptr,nullptr,instance,nullptr);
    }

    // Keep asking for the first character's model until one loads (or the user cancels).
    std::wstring error;
    for(;;)
    {
        std::wstring& modelPath=app.settings.characters[0].modelPath;
        if(modelPath.empty()||!std::filesystem::exists(modelPath))
        {
            modelPath=OpenFileDialog(nullptr,T(L"PMX モデル (*.pmx)\0*.pmx\0",L"PMX model (*.pmx)\0*.pmx\0"),{});
            if(modelPath.empty())return 0;
        }
        if(CreateMascot(0,error))break;
        if(app.diagnostic)
        {
            // Diagnostic runs report instead of blocking on a dialog.
            if(FILE* info=nullptr;_wfopen_s(&info,(snapshotPath+L".txt").c_str(),L"w, ccs=UTF-8")==0&&info)
            {fwprintf(info,L"error=%s\n",error.c_str());fclose(info);}
            return 2;
        }
        MessageBoxW(nullptr,error.c_str(),L"MikuMikuDesktopPerch",MB_ICONERROR);
        modelPath.clear();
    }
    // The others: one that does not come up is taken off, saying why.
    for(size_t slot=1;slot<app.settings.characters.size();)
    {
        if(CreateMascot(slot,error)){++slot;continue;}
        ShowMessage(Fmt(T(L"「{0}」を読み込めなかったため、外しました。\n\n",L"{0} could not be loaded, so it was taken off.\n\n"),{app.settings.characters[slot].modelPath})+error,MB_ICONWARNING);
        app.settings.characters.erase(app.settings.characters.begin()+static_cast<std::ptrdiff_t>(slot));
    }
    app.settings.Save(app.settingsPath);
    app.nextChatterAt=Interval(app.settings.chatterMinutes);
    app.nextBanterAt=BanterInterval();
    if(!app.diagnostic)
    {
        app.updatedFrom=Updater::UpdatedFrom();
        Updater::CleanUp();
    }
    ApplyApi();
    if(!visitListen.empty())StartVisit(true,visitListen,visitCode);
    else if(!visitJoin.empty())StartVisit(false,visitJoin,visitCode);
    else if(visit.findAuto>0){visit.findCode=visitCode;StartFinding();}
    double visitConnectedAt=-1;   // --visit ... say: when the line is due

    // Diagnostics act on the first character.
    Mascot& first=*app.mascots.front();
    std::optional<Activity> forcedActivity;   // --activity for snapshot checks
    if(snapshotActivity==L"walk")forcedActivity=Activity::Walk;
    else if(snapshotActivity==L"run")forcedActivity=Activity::Run;
    else if(snapshotActivity==L"jump")forcedActivity=Activity::Jump;
    else if(snapshotActivity==L"lie")forcedActivity=Activity::Lie;
    else if(snapshotActivity==L"hang")forcedActivity=Activity::Hang;
    else if(snapshotActivity==L"sit")forcedActivity=Activity::Sit;
    else if(snapshotActivity==L"grab")forcedActivity=Activity::Grabbed;
    else if(snapshotActivity==L"fall")forcedActivity=Activity::Fall;
    if(forcedActivity)
    {
        first.model.SetWindowMotion(snapshotWindowMotion);
        first.model.SetActivity(*forcedActivity,snapshotDirection);
    }
    if(!snapshotGesture.empty())first.model.ForceGesture(snapshotGesture);
    if(snapshotDoze){first.dozing=first.forcedDoze=true;first.model.SetDozing(true);}
    first.motionRequested=snapshotPlayMotion;
    first.diagnosticWalk=snapshotWalk;
    first.diagnosticShove=snapshotShove;
    first.diagnosticClick=snapshotClick;
    for(int which=0;which<2;++which)
        if(std::wstring gaitError;!snapshotGait[which].empty()&&!first.model.SetGaitMotion(which,snapshotGait[which],gaitError))
            Trace(L"gait motion: %s",gaitError.c_str());
    if(std::wstring faceError;!snapshotFace.empty()&&!first.model.SetBaseFace(snapshotFace,faceError))
        Trace(L"usual face: %s",faceError.c_str());

    app.tray.cbSize=sizeof(app.tray);
    app.tray.hWnd=app.hwnd;
    app.tray.uID=1;
    app.tray.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;
    app.tray.uCallbackMessage=TrayMessage;
    app.tray.hIcon=wc.hIconSm?wc.hIconSm:wc.hIcon;
    wcscpy_s(app.tray.szTip,L"MikuMikuDesktopPerch");
    Shell_NotifyIconW(NIM_ADD,&app.tray);

    // Event-driven: called on the message loop whenever another window takes the foreground.
    HWINEVENTHOOK foregroundHook=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,OnForegroundChanged,
                                                 0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    if(snapshotScale>0)ApplyScale(std::clamp(snapshotScale/10*10,Settings::MinScale,Settings::MaxScale));

    // Frame pacing: a periodic high-resolution timer wakes the loop; messages wake it too.
    HANDLE timer=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS);
    if(!timer)timer=CreateWaitableTimerW(nullptr,FALSE,nullptr);
    LARGE_INTEGER due{};
    due.QuadPart=-1;
    SetWaitableTimer(timer,&due,std::max(1,1000/app.settings.fps),nullptr,nullptr,FALSE);

    LARGE_INTEGER frequency{},last{},lastFullscreenCheck{};
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&last);
    lastFullscreenCheck=last;

    // Frame pacing in the trace: frames drawn, the longest gap and the time spent on the
    // characters each frame (update and draw), every 10 seconds.
    struct Pace {int frames=0;double longest=0,work=0,since=0;} pace;
    bool running=true;
    while(running)
    {
        const DWORD wait=MsgWaitForMultipleObjectsEx(1,&timer,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        MSG msg;
        while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE))
        {
            if(msg.message==WM_QUIT){running=false;break;}
            if(const HWND settings=SettingsWindowHandle();settings&&IsDialogMessageW(settings,&msg))continue;
            if(const HWND planner=PlannerWindowHandle();planner&&IsDialogMessageW(planner,&msg))continue;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if(!running)continue;
        if(!app.changes.empty())
        {
            ApplyChanges();
            QueryPerformanceCounter(&last);   // loading a model is not time that passed for the others
        }
        if(wait!=WAIT_OBJECT_0||app.mascots.empty())continue;

        LARGE_INTEGER now{};
        QueryPerformanceCounter(&now);
        if(Seconds(lastFullscreenCheck,now,frequency)>2.0)
        {
            lastFullscreenCheck=now;
            HWND covering=nullptr;
            const bool fullscreen=!app.settings.stayInFullScreen&&IsFullscreenAppActive(covering);
            if(fullscreen!=app.paused)
            {
                app.paused=fullscreen;
                if(visit.link)visit.link->SetAway(fullscreen);
                wchar_t foreground[64]{};
                if(HWND front=GetForegroundWindow())GetClassNameW(front,foreground,static_cast<int>(std::size(foreground)));
                Log(L"full-screen app %s: characters %s (foreground window: %s)",fullscreen?L"reported":L"gone",fullscreen?L"hidden":L"shown",foreground);
                if(covering)Log(L"  covering a monitor: %s",DescribeWindow(covering).c_str());
                for(const auto& m:app.mascots)if(!m->inDungeon&&!m->inMahjong&&!m->inAirHockey&&!m->inTableTennis&&!m->inBowling&&!m->inHanafuda&&!m->inOthello&&!m->inGomoku&&!m->inShogi&&!m->inHexWar&&!m->inBlackjack&&!m->inOldMaid&&!m->inPoker&&!m->inGinRummy&&!m->inBlockTower&&!m->inPageOne&&!m->inChess&&!m->inSolitaire&&!m->inForts&&!m->inRuins&&!m->inGolf)
                {
                    ShowWindow(m->hwnd,fullscreen?SW_HIDE:SW_SHOWNOACTIVATE);
                    // Her bubble goes too (nothing ticks it while paused); the next draw after
                    // the pause shows it again if it is still up.
                    if(fullscreen&&m->bubble.Handle())ShowWindow(m->bubble.Handle(),SW_HIDE);
                }
                if(fullscreen)
                {
                    visit.shown.Hide();
                    if(visit.bubble.Handle())ShowWindow(visit.bubble.Handle(),SW_HIDE);
                }
            }
        }
        const double dt=Seconds(last,now,frequency);
        last=now;
        if(app.paused)continue;

        app.clock+=dt;
        LARGE_INTEGER workStart{};
        QueryPerformanceCounter(&workStart);
        MaybeRestartAfterUpdate();
        if(app.restart)continue;   // quitting: the loop picks up WM_QUIT next
        if(!forcedActivity){MaybeTellUpdated();MaybeMorningSummary();MaybeSpeakFirst();UpdateBanter();MaybeCheckForUpdate();MaybeAskUpdate();UpdateFocus();UpdateBond(dt);UpdateAlbum();UpdateRest();MaybeTellOldDriver();UpdateDeadlines();UpdateCalendar();UpdatePlanner();}
        // The taskbar can also end up above the characters without taking the foreground.
        if((app.topmostCheck+=dt)>=2.0){app.topmostCheck=0;ReassertTopmost();}
        for(const auto& owned:app.mascots)
        {
            Mascot& m=*owned;
            if(m.inDungeon||m.inMahjong||m.inAirHockey||m.inTableTennis||m.inBowling||m.inHanafuda||m.inOthello||m.inGomoku||m.inShogi||m.inHexWar||m.inBlackjack||m.inOldMaid||m.inPoker||m.inGinRummy||m.inBlockTower||m.inPageOne||m.inChess||m.inSolitaire||m.inForts||m.inRuins||m.inGolf)
            {
                m.model.Update(dt);
                m.model.TakeRootDelta();
                // Her line's speech runs on here too (its voice, and its end: unticked, she
                // seemed to be speaking for good and the line's feeling never eased out).
                m.speech.Tick(dt);
                UpdateFeeling(m);   // a line's feeling eases out here too (it would stay on her face)
                // Her bubble, hidden as she went in, still fades out (and stays out of sight).
                m.bubble.Tick(dt,{},0,WorkAreaOfWindow(m),true);
                if(m.inDungeon)TickDungeonWindow(m.model,dt);
                else if(m.inAirHockey)TickAirHockeyWindow(m.model,dt);
                else if(m.inTableTennis)TickTableTennisWindow(m.model,dt);
                else if(m.inBowling)TickBowlingWindow(m.model,dt);
                else if(m.inGolf)TickGolfWindow(m.model,dt);
                else if(m.inRuins)TickRuinsWindow(m.model,dt);
                else if(m.inHanafuda)TickHanafudaWindow(m.model,dt);
                else if(m.inOthello)TickOthelloWindow(m.model,dt);
                else if(m.inGomoku)TickGomokuWindow(m.model,dt);
                else if(m.inSolitaire)TickSolitaireWindow(m.model,dt);
                else if(m.inShogi)TickShogiWindow(m.model,dt);
                else if(m.inHexWar)TickHexWarWindow(m.model,dt);
                else if(m.inBlackjack)TickBlackjackWindow(m.model,dt);
                else if(m.inPoker)TickPokerWindow(m.model,dt);
                else if(m.inGinRummy)TickGinRummyWindow(m.model,dt);
                else if(m.inPageOne)TickPageOneWindow(m.model,dt);
                else if(m.inBlockTower)TickBlockTowerWindow(m.model,dt);
                else if(m.inForts)TickFortsWindow(m.model,dt);
                else if(m.inChess)TickChessWindow(m.model,dt);
                else if(m.inOldMaid)TickOldMaidWindow(m.model,dt);
                else TickMahjongWindow(m.model,dt);
                continue;
            }
            const float ppu=m.pixelsPerUnit;

            // Window motion while held or falling: velocity for the dangling sway, acceleration
            // as inertia for the physics (free fall makes hair and skirt float).
            if(m.place==Place::Falling)
            {
                // Land on the ground line, or (in active-window mode) on the foreground window's
                // top edge when it lies below the feet within reach.
                HWND landing=nullptr;
                double line=WorkAreaOfWindow(m).bottom;
                const double feet=FeetLine(m);
                if(app.settings.windowMode&&IsStandableWindow(GetForegroundWindow(),m.hwnd,0))
                {
                    RECT frame{};
                    VisibleFrame(GetForegroundWindow(),frame);
                    if(CenterX(m)>=frame.left&&CenterX(m)<=frame.right&&frame.top>=feet-1&&frame.top<line&&
                       frame.top-ModelHeightPixels(m)>=WorkAreaOfWindow(m).top+8)
                    {landing=GetForegroundWindow();line=frame.top;}
                }
                const double target=WindowYForLine(m,line);
                m.fallSpeed+=FlightGravity*ppu*dt;
                double y=m.windowY+m.fallSpeed*dt;
                if(y>=target)
                {
                    y=target;
                    MoveWindowTo(m,m.windowX,y);
                    Land(m,landing,m.fallSpeed);
                    m.servedForeground=landing?landing:m.servedForeground;
                }
                else MoveWindowTo(m,m.windowX,y);
            }
            else if(m.place==Place::Warping)UpdateWarp(m,dt);
            else if(m.place==Place::Jumping)
            {
                auto& j=m.jump;
                j.time=std::min(j.time+dt,j.duration);
                const double g=FlightGravity*ppu;
                const double x=j.startX+j.vx*j.time,line=j.startLine+j.vy*j.time+0.5*g*j.time*j.time;
                MoveWindowTo(m,x-m.windowSize.cx*0.5,WindowYForLine(m,line));
                if(j.time>=j.duration)Land(m,m.destinationWindow,j.vy+g*j.duration);
            }
            if(m.place!=Place::Ground&&m.place!=Place::Warping&&dt>0)
            {
                const float vx=static_cast<float>((m.windowX-m.previousWindowX)/dt),vy=static_cast<float>((m.windowY-m.previousWindowY)/dt);
                const float k=static_cast<float>(1.0-std::exp(-dt/0.08));
                const DirectX::XMFLOAT2 previous=m.carryVelocity;
                m.carryVelocity.x+=(vx-m.carryVelocity.x)*k;
                m.carryVelocity.y+=(vy-m.carryVelocity.y)*k;
                m.carryAcceleration={static_cast<float>((m.carryVelocity.x-previous.x)/dt),static_cast<float>((m.carryVelocity.y-previous.y)/dt)};
                // Ballistic flight: the body falls with the window, so it feels weightless (the
                // physics world's own gravity is cancelled exactly).
                if(m.place==Place::Falling||m.place==Place::Jumping)m.carryAcceleration={0,static_cast<float>(Gravity*ppu)};
                // Screen y grows downward, world y upward.
                m.model.SetCarryMotion(m.carryVelocity.x/ppu,-m.carryVelocity.y/ppu,m.carryAcceleration.x/ppu,-m.carryAcceleration.y/ppu);
            }
            else m.model.SetCarryMotion(0,0,0,0);
            m.previousWindowX=m.windowX;m.previousWindowY=m.windowY;

            if(m.place==Place::Ground&&!forcedActivity)
            {
                // Walking (or running on the same surface): stop at the target or the surface's end.
                const Activity a=m.model.CurrentActivity();
                if(m.travel==Travel::None&&(a==Activity::Walk||a==Activity::Run))
                {
                    double left,right;
                    SurfaceRange(m,left,right);
                    const double centerX=CenterX(m),margin=a==Activity::Run?16:6;
                    // Past an end of the surface (it moved or shrank): stop there, unless coming back
                    // onto it from beyond (see ReturnOnScreen). Past the target (a long frame, as when
                    // a window opens, can carry her by it): stop too, or she would walk on for good.
                    const bool reached=std::abs(centerX-m.walkTargetX)<margin||(m.walkDirection&&(m.walkTargetX-centerX)*m.walkDirection<=0)||
                                       (centerX<left-1&&m.walkTargetX<centerX)||(centerX>right+1&&m.walkTargetX>centerX);
                    if(reached&&m.windowMoving)
                    {
                        // Moved along the window: straight back into the pose she rested in.
                        Trace(L"%.1f window move ends at x=%.0f",app.clock,centerX);
                        m.windowMoving=false;
                        m.model.SetWindowMotion(m.restClip);
                        m.model.SetActivity(m.restPose,app.Random01()<0.5f?-1:1);
                    }
                    else if(reached){Trace(L"%.1f walk ends at x=%.0f",app.clock,centerX);StopGroundActivity(m);}
                }
                UpdateWatching(m);
                UpdateAutoBehavior(m);
                UpdateWindowMove(m);
                MakeRoom(m);
                ReturnOnScreen(m,dt);
                MaybeMemorize(m);
                UpdateDozing(m);
                UpdateFeeling(m);
                UpdateExternalWait(m);
                if(m.pendingClick&&app.clock>=m.pendingClickAt)
                {
                    OnClick(m,*m.pendingClick);
                    m.pendingClick.reset();
                }
                if(m.diagnosticClick&&app.clock>1.5)
                {
                    const bool reacted=m.model.React(m.diagnosticClick==1);
                    Trace(L"%.1f diagnostic click: %s (activity %d)",app.clock,reacted?L"reacts":L"no reaction",static_cast<int>(m.model.CurrentActivity()));
                    m.diagnosticClick=0;
                }
                if(!snapshotSay.empty()&&&m==&first&&app.clock>1.0)
                {
                    SayFixed(m,snapshotSay);
                    snapshotSay.clear();
                }
                if(snapshotReset>=0&&app.clock>snapshotReset)
                {
                    for(const auto& each:app.mascots)ResetPose(*each);
                    snapshotReset=-1;
                }
                if(m.diagnosticShove&&app.clock>2.0)
                {
                    Trace(L"%.1f diagnostic shove from x=%.0f by %d",app.clock,CenterX(m),m.diagnosticShove);
                    MoveWindowTo(m,m.windowX+m.diagnosticShove,m.windowY);
                    m.diagnosticShove=0;
                }
                if(m.diagnosticWalk&&app.clock>3.0)
                {
                    StartWalk(m,CenterX(m)+m.diagnosticWalk);
                    m.diagnosticWalk=0;
                }
            }

            // Once, 3 seconds in, for the log: the alpha drawn at the chest, read back from the
            // frame. 255 there while nothing shows on screen means the frame is drawn but does
            // not reach the screen (the driver or the composition), not that drawing failed.
            const bool checkingDrawn=m.drawnCheck>=0&&m.place==Place::Ground&&(m.drawnCheck+=dt)>=3;
            if(checkingDrawn)
            {
                const ModelFrame frame=ModelFrameOf(m);
                const int alpha=m.renderer.AlphaAt(m.renderer.Project({frame.cx+m.model.RootOffset(),frame.top*0.65f,frame.cz}));
                if(m.drawnCheck>=3.5)
                {
                    Log(L"character %zu: alpha drawn at the chest %d (%s), frame at %ld,%ld",m.slot,alpha,
                        alpha>=200?L"drawn":alpha<0?L"no sample":L"not drawn there",WindowPixel(m).x,WindowPixel(m).y);
                    m.drawnCheck=-1;
                    // Nothing at all there with MSAA: a driver that draws nothing with it is
                    // likelier than a hole in the model. Without it from now on, and checked again.
                    if(alpha==0&&m.renderer.SampleCount()>1)
                    {
                        std::wstring error;
                        if(m.renderer.DropMsaa(error))m.drawnCheck=0;
                        else if(!error.empty())Log(L"character %zu: drawing without MSAA failed (%s)",m.slot,error.c_str());
                    }
                }
            }

            // Click-through wherever the mascot is not drawn.
            POINT cursor{};
            GetCursorPos(&cursor);
            const RECT r=FrameRect(m);
            if(m.place!=Place::Held&&!checkingDrawn)
            {
                if(PtInRect(&r,cursor))
                {
                    const int alpha=m.renderer.AlphaAt({cursor.x-r.left,cursor.y-r.top});
                    SetClickThrough(m,alpha>=0&&alpha<16);
                }
                else SetClickThrough(m,true);
            }
            if(!forcedActivity)
            {
                UpdateMotionPlayback(m);
                UpdateWindowMode(m,dt);
                // Tests: onto the window named, whichever window is in front.
                if(!app.perchWindowTitle.empty()&&&m==app.mascots.front().get()&&m.place==Place::Ground&&m.travel==Travel::None&&!m.surfaceWindow)
                    if(const HWND target=FindWindowW(nullptr,app.perchWindowTitle.c_str());
                       target&&IsStandableWindow(target,m.hwnd,static_cast<int>(ModelFrameOf(m).width*m.pixelsPerUnit)))
                        BeginTravel(m,target);
                AvoidCursor(m,cursor);
                UpdateHangOrder(m);
            }
            if(snapshotLook)cursor={r.left+snapshotLook->x,r.top+snapshotLook->y};
            UpdateLookTarget(m,cursor,r,dt);

            m.model.Update(dt);
            // センター's walking travel moves the window by the same amount; the camera follows it.
            if(const float travel=m.model.TakeRootDelta();travel!=0.0f)
            {
                UpdateCamera(m);
                if(!forcedActivity)MoveWindowTo(m,m.windowX+travel*ppu,m.windowY);
            }
            if(m.place==Place::Ground&&std::abs(m.windowY-GroundedWindowY(m))>0.5)MoveWindowTo(m,m.windowX,GroundedWindowY(m));
            // After the walking step above: resizing measures where the feet are on screen, which
            // must already include this frame's step or the step is applied twice.
            UpdateExtent(m,dt);
            if(const std::uint32_t resets=m.model.PhysicsResets();resets!=m.lastPhysicsResets)
            {
                Trace(L"%.1f physics reset (%u so far) %s",app.clock,resets,m.model.PhysicsResetReason().c_str());
                m.lastPhysicsResets=resets;
            }
            UpdateSparks(m,dt);
            UpdateFacing(m);
            PlaceFrame(m);
            UpdateChatBubble(m,dt);
            UpdateShowing(m);
            m.renderer.Render(m.model,app.settings.edgeScale);
        }
        UpdateVisit(dt);
        UpdateFinding();
        if(visit.holdAt>0&&app.clock>=visit.holdAt)
        {
            Trace(L"%.1f visit: holding the loop %.1f s",app.clock,visit.holdFor);
            Sleep(static_cast<DWORD>(visit.holdFor*1000));
            visit.holdAt=0;
        }
        if(!visitSay.empty()&&VisitTalking(first))
        {
            if(visitConnectedAt<0)visitConnectedAt=app.clock;
            else if(app.clock>visitConnectedAt+6){VisitSay(first,visitSay);visitSay.clear();}
        }
        // The GPU is shared: once it stops, no character is drawn until the app starts again.
        {
            LARGE_INTEGER workEnd{};
            QueryPerformanceCounter(&workEnd);
            ++pace.frames;
            pace.longest=std::max(pace.longest,dt);
            pace.work+=Seconds(workStart,workEnd,frequency);
            if((pace.since+=dt)>=10)
            {
                Trace(L"%.1f %zu characters: %.1f fps, longest frame %.0f ms, work %.1f ms a frame",app.clock,app.mascots.size(),
                      pace.frames/pace.since,pace.longest*1000,pace.work*1000/pace.frames);
                pace={};
            }
        }
        HRESULT lost=S_OK;
        for(const auto& m:app.mascots)if(m->renderer.DeviceLost()!=S_OK)lost=m->renderer.DeviceLost();
        if(lost!=S_OK&&!app.deviceLostTold&&!app.diagnostic)
        {
            app.deviceLostTold=true;
            wchar_t code[16]{};
            swprintf_s(code,L"0x%08X",static_cast<unsigned>(lost));
            if(ShowMessage(Fmt(T(L"GPU が応答しなくなったため、キャラクターを表示できなくなりました（{0}）。\n\nアプリを再起動しますか？\n\nたびたび起きる場合は、GPU ドライバを更新するか、設定でテクスチャの最大サイズやアンチエイリアスを下げると直ることがあります。",
                                 L"The GPU stopped responding, so the characters can no longer be drawn ({0}).\n\nRestart the app?\n\nIf this keeps happening, updating the GPU driver, or lowering the maximum texture size or anti-aliasing in the settings, may help."),{code}),
                           MB_ICONWARNING|MB_YESNO)==IDYES)
            {
                app.restart=true;
                DestroyWindow(app.hwnd);
            }
        }
        if(app.diagnostic&&!snapshotGaitTrace.empty())
        {
            static FILE* trace=[&]{
                FILE* f=nullptr;
                if(_wfopen_s(&f,snapshotGaitTrace.c_str(),L"w, ccs=UTF-8")==0&&f)fwprintf(f,L"time phase %s\n",MascotModel::GaitTraceBones().c_str());
                return f;
            }();
            if(trace){fwprintf(trace,L"%.4f %s\n",app.clock,app.mascots.front()->model.GaitTrace().c_str());fflush(trace);}
        }
        if(app.diagnostic&&snapshotClearance&&!snapshotGesture.empty())
        {
            // The pose drawn this frame was the gesture at the time set last frame.
            static int frame=0;
            if(frame>=40)
            {
                std::array<std::wstring,2> bones;
                const auto c=app.mascots.front()->model.ArmClearance(&bones);
                clearance.push_back({(frame-40)*0.1f,c[0],c[1]});
                clearanceBones.push_back(bones);
            }
            ++frame;
            if(frame>=40)app.mascots.front()->model.ForceGesture(snapshotGesture.substr(0,snapshotGesture.find(L'@'))+L"@"+std::to_wstring((frame-40)*0.1));
        }
        if(app.diagnostic&&snapshotMahjong)
        {
            // The first character sits down at the table on the first frame.
            static bool opened=false;
            if(!opened&&app.clock>=snapshotMahjongAfter)
            {
                opened=true;
                OpenMahjong(*app.mascots.front());
                PlayMahjongMoves(snapshotMahjongMoves);
                if(snapshotMahjongReach)ReachMahjongForTest(snapshotMahjongReachFar);
                if(snapshotSolidLift!=0)LiftMahjongSolidsForTest(snapshotSolidLift);
                if(!snapshotMahjongGesture.empty())GestureMahjongForTest(snapshotMahjongGesture);
                float c[5]={};
                if(swscanf_s(snapshotMahjongCamera.c_str(),L"%f,%f,%f,%f,%f",&c[0],&c[1],&c[2],&c[3],&c[4])>=4)SetMahjongCamera(c[0],c[1],c[2],c[3],c[4]);
            }
            static double openedAt=app.clock;
            if(snapshotMahjongLater>0&&app.clock>openedAt+20){PlayMahjongMoves(snapshotMahjongLater);snapshotMahjongLater=0;}
        }
        if(app.diagnostic&&snapshotOldMaid)
        {
            static bool opened=false;
            if(!opened){opened=true;OpenOldMaid(*app.mascots.front());}
            static double openedAt=app.clock;
            if(snapshotOldMaidMoves>0&&app.clock>openedAt+12){PlayOldMaidMoves(snapshotOldMaidMoves,app.viewYaw);snapshotOldMaidMoves=0;}
        }
        if(app.diagnostic&&snapshotChess)
        {
            static bool opened=false;
            if(!opened)
            {
                opened=true;
                OpenChess(*app.mascots.front());
                if(!snapshotChessFrames.empty())SaveChessFrames(snapshotChessFrames,snapshotChessEvery);
            }
            static double openedAt=app.clock;
            if(app.clock>openedAt+12&&snapshotChessPitch>-8)
            {
                TiltChess(snapshotChessPitch,snapshotChessDistance,snapshotChessUp);
                snapshotChessPitch=-9;
            }
            if(app.clock>openedAt+12&&!snapshotChessFen.empty())
            {
                SetChessPosition(snapshotChessFen);
                snapshotChessFen.clear();
            }
            if(app.clock>openedAt+12&&(snapshotChessMoves>0||snapshotChessGoOn))
            {
                PlayChessMoves(snapshotChessMoves,app.viewYaw,snapshotChessGoOn);
                snapshotChessMoves=0;
                snapshotChessGoOn=false;
            }
            if(snapshotChessPoint>=0&&app.clock>openedAt+14)PointChess(snapshotChessPoint,snapshotChessChosen);
        }
        if(app.diagnostic&&snapshotForts)
        {
            static bool opened=false;
            if(!opened){opened=true;OpenForts(*app.mascots.front());}
            static double openedAt=app.clock;
            if(snapshotFortsMoves>0&&app.clock>openedAt+12){PlayFortsMoves(snapshotFortsMoves,app.viewYaw);snapshotFortsMoves=0;}
        }
        if(app.diagnostic&&snapshotBlockTower)
        {
            static bool opened=false;
            if(!opened){opened=true;OpenBlockTower(*app.mascots.front());}
            static double openedAt=app.clock;
            if((snapshotBlockTowerTurns>0||snapshotBlockTowerStage>0)&&app.clock>openedAt+12)
            {
                PlayBlockTowerMoves(snapshotBlockTowerTurns,app.viewYaw,snapshotBlockTowerStage);
                snapshotBlockTowerTurns=snapshotBlockTowerStage=0;
            }
        }
        if(app.diagnostic&&snapshotPageOne)
        {
            static bool opened=false;
            if(!opened){opened=true;OpenPageOne(*app.mascots.front());}
            static double openedAt=app.clock;
            if(snapshotPageOneMoves>0&&app.clock>openedAt+12){PlayPageOneMoves(snapshotPageOneMoves,app.viewYaw);snapshotPageOneMoves=0;}
        }
        if(app.diagnostic&&snapshotGinRummy)
        {
            static bool opened=false;
            if(!opened){opened=true;OpenGinRummy(*app.mascots.front());}
            static double openedAt=app.clock;
            if(snapshotGinRummyMoves>0&&app.clock>openedAt+12){PlayGinRummyMoves(snapshotGinRummyMoves,app.viewYaw);snapshotGinRummyMoves=0;}
        }
        if(app.diagnostic&&snapshotPoker)
        {
            static bool opened=false;
            if(!opened){opened=true;OpenPoker(*app.mascots.front());}
            static double openedAt=app.clock;
            if(snapshotPokerMoves>0&&app.clock>openedAt+12){PlayPokerMoves(snapshotPokerMoves,app.viewYaw);snapshotPokerMoves=0;}
        }
        if(app.diagnostic&&snapshotBlackjack)
        {
            static bool opened=false;
            if(!opened){opened=true;OpenBlackjack(*app.mascots.front());}
            static double openedAt=app.clock;
            if(snapshotBlackjackMoves>0&&app.clock>openedAt+12){PlayBlackjackMoves(snapshotBlackjackMoves,app.viewYaw);snapshotBlackjackMoves=0;}
        }
        if(app.diagnostic&&snapshotSolitaire)
        {
            static bool opened=false;
            if(!opened){opened=true;OpenSolitaire(*app.mascots.front());}
            static double openedAt=app.clock;
            if(snapshotSolitaireMoves>=0&&app.clock>openedAt+12){PlaySolitaireMoves(snapshotSolitaireMoves,app.viewYaw,snapshotSolitaireTogether,snapshotSolitaireLayout);snapshotSolitaireMoves=-1;}
        }
        if(app.diagnostic&&snapshotGomoku)
        {
            static bool opened=false;
            if(!opened){opened=true;OpenGomoku(*app.mascots.front());}
            static double openedAt=app.clock;
            if(snapshotGomokuMoves>0&&app.clock>openedAt+12){PlayGomokuMoves(snapshotGomokuMoves,app.viewYaw);snapshotGomokuMoves=0;}
        }
        if(app.diagnostic&&snapshotShogi)
        {
            static bool opened=false;
            if(!opened){opened=true;OpenShogi(*app.mascots.front());}
            static double openedAt=app.clock;
            if(snapshotShogiMoves>0&&app.clock>openedAt+12){PlayShogiMoves(snapshotShogiMoves,app.viewYaw);snapshotShogiMoves=0;}
        }
        if(app.diagnostic&&snapshotHexWar)
        {
            static bool opened=false;
            if(!opened){opened=true;OpenHexWar(*app.mascots.front());}
            static double openedAt=app.clock;
            if(snapshotHexWarTurns>0&&app.clock>openedAt+12){PlayHexWarTurns(snapshotHexWarTurns,app.viewYaw);snapshotHexWarTurns=0;}
        }
        if(app.diagnostic&&snapshotOthello)
        {
            static bool opened=false;
            if(!opened){opened=true;OpenOthello(*app.mascots.front());}
            static double openedAt=app.clock;
            if(snapshotOthelloMoves>0&&app.clock>openedAt+12){PlayOthelloMoves(snapshotOthelloMoves,app.viewYaw);snapshotOthelloMoves=0;}
        }
        if(app.diagnostic&&snapshotHanafuda)
        {
            static bool opened=false;
            if(!opened){opened=true;OpenHanafuda(*app.mascots.front());}
            static double openedAt=app.clock;
            if(snapshotHanafudaMoves>0&&app.clock>openedAt+12){PlayHanafudaMoves(snapshotHanafudaMoves,app.viewYaw);snapshotHanafudaMoves=0;}
        }
        if(app.diagnostic&&snapshotGolf)
        {
            static bool opened=false;
            if(!opened)
            {
                opened=true;
                if(snapshotGolfSeed)SetGolfSeed(snapshotGolfSeed);
                if(snapshotGolfHole>0)SetGolfHole(snapshotGolfHole);
                if(!snapshotGolfRound.empty())SetGolfRound(_wtoi(snapshotGolfRound.c_str()),snapshotGolfRound.find(L'r')!=std::wstring::npos);
                OpenGolf(*app.mascots.front());
                float g[2]={};
                if(snapshotGolfSwing>=0)SetGolfSwingPose(snapshotGolfSwing,snapshotGolfYaw,snapshotGolfPower,snapshotGolfPutter);
                if(!snapshotGolfVmd.empty())SetGolfSwingVmd(snapshotGolfVmd,snapshotGolfPower,snapshotGolfPutter);
                if(snapshotGolfBones)SetGolfBones(true);
                if(snapshotGolfSpecial>0)SetGolfSpecial(snapshotGolfSpecial);
                if(snapshotGolfAce)SetGolfAce();
                if(snapshotGolfWeather>=0)SetGolfWeather(snapshotGolfWeather);
                if(swscanf_s(snapshotGolfGauge.c_str(),L"%f,%f",&g[0],&g[1])==2)
                {
                    const size_t flags=snapshotGolfGauge.find(L',',snapshotGolfGauge.find(L',')+1);
                    SetGolfGauge(g[0],g[1],flags==std::wstring::npos?std::wstring():snapshotGolfGauge.substr(flags+1));
                }
                else PlayGolfForTest();
            }
        }
        if(app.diagnostic&&snapshotAirHockey)
        {
            static bool opened=false;
            if(!opened&&app.clock>=snapshotAirHockeyAt)
            {
                opened=true;
                if(snapshotAirHockeySize>=1&&snapshotAirHockeySize<=4)app.settings.airHockeySize=snapshotAirHockeySize;
                OpenAirHockey(*app.mascots.front());
                PlayAirHockeyForTest();
                float c[3]={};
                if(swscanf_s(snapshotAirHockeyCamera.c_str(),L"%f,%f,%f",&c[0],&c[1],&c[2])==3)SetAirHockeyCamera(c[0],c[1],c[2]);
            }
        }
        if(app.diagnostic&&snapshotTableTennis)
        {
            static bool opened=false;
            if(!opened)
            {
                opened=true;
                if(snapshotTableTennisLevel>=1&&snapshotTableTennisLevel<=3)app.settings.tableTennisLevel=snapshotTableTennisLevel;
                OpenTableTennis(*app.mascots.front());
                PlayTableTennisForTest(snapshotTableTennisAim);
                float c[3]={};
                if(swscanf_s(snapshotTableTennisCamera.c_str(),L"%f,%f,%f",&c[0],&c[1],&c[2])==3)SetTableTennisCamera(c[0],c[1],c[2]);
            }
        }
        if(app.diagnostic&&snapshotBowling)
        {
            static bool opened=false;
            if(!opened)
            {
                opened=true;
                if(snapshotBowlingLevel>=1&&snapshotBowlingLevel<=3)app.settings.bowlingLevel=snapshotBowlingLevel;
                OpenBowling(*app.mascots.front());
                PlayBowlingForTest(snapshotBowlingStage);
                float c[3]={};
                if(swscanf_s(snapshotBowlingCamera.c_str(),L"%f,%f,%f",&c[0],&c[1],&c[2])==3)SetBowlingCamera(c[0],c[1],c[2]);
            }
        }
        if(app.diagnostic&&snapshotRuins)
        {
            static bool opened=false;
            if(!opened)
            {
                opened=true;
                OpenRuins(*app.mascots.front());
                PlayRuinsForTest(snapshotRuinsKeys,snapshotRuinsRoom);
            }
        }
        if(app.diagnostic&&--snapshotFrames<=0)
        {
            Mascot& m=*app.mascots.front();
            if(snapshotGolf)SaveGolfView(snapshotPath);
            else if(snapshotAirHockey)SaveAirHockeyView(snapshotPath);
            else if(snapshotTableTennis)SaveTableTennisView(snapshotPath);
            else if(snapshotBowling)SaveBowlingView(snapshotPath);
            else if(snapshotRuins)SaveRuinsView(snapshotPath);
            else if(snapshotMahjong)SaveMahjongView(snapshotPath);
            else if(snapshotHanafuda)SaveHanafudaView(snapshotPath);
            else if(snapshotOthello)SaveOthelloView(snapshotPath);
            else if(snapshotGomoku)SaveGomokuView(snapshotPath);
            else if(snapshotSolitaire)SaveSolitaireView(snapshotPath);
            else if(snapshotShogi)SaveShogiView(snapshotPath);
            else if(snapshotHexWar)SaveHexWarView(snapshotPath);
            else if(snapshotBlackjack)SaveBlackjackView(snapshotPath);
            else if(snapshotPoker)SavePokerView(snapshotPath);
            else if(snapshotChess)SaveChessView(snapshotPath);
            else if(snapshotForts)SaveFortsView(snapshotPath);
            else if(snapshotGinRummy)SaveGinRummyView(snapshotPath);
            else if(snapshotPageOne)SavePageOneView(snapshotPath);
            else if(snapshotBlockTower)SaveBlockTowerView(snapshotPath);
            else if(snapshotOldMaid)SaveOldMaidView(snapshotPath);
            else m.renderer.SaveLastFrame(snapshotPath);
            // Her bubble beside it, when it is up (--say).
            if(AlbumLayer bubble;m.bubble.Picture(bubble.pixels,bubble.rect))
            {
                const UINT bw=static_cast<UINT>(bubble.rect.right-bubble.rect.left),bh=static_cast<UINT>(bubble.rect.bottom-bubble.rect.top);
                WritePng(snapshotPath+L".bubble.png",bw,bh,bw*4,bubble.pixels.data());
            }
            // The visitor's last picture as it came, and her bubble.
            if(visit.link&&visit.last.width>0)
                WritePng(snapshotPath+L".visitor.png",static_cast<UINT>(visit.last.width),static_cast<UINT>(visit.last.height),static_cast<UINT>(visit.last.width*4),visit.last.pixels.data());
            if(FILE* log=nullptr;visit.link&&!visit.sentLog.empty()&&_wfopen_s(&log,(snapshotPath+L".sent.csv").c_str(),L"w")==0&&log)
            {
                fwprintf(log,L"at,number,x,feetX,middle,ppm,rawFeetX,rawMiddle\n");
                for(const auto& e:visit.sentLog)fwprintf(log,L"%.4f,%u,%.5f,%.3f,%.3f,%.3f,%.3f,%.3f\n",e.at,e.number,e.x,e.feetX,e.middle,e.ppm,e.rawFeetX,e.rawMiddle);
                fclose(log);
            }
            if(FILE* log=nullptr;visit.link&&!visit.shownLog.empty()&&_wfopen_s(&log,(snapshotPath+L".visit.csv").c_str(),L"w")==0&&log)
            {
                fwprintf(log,L"at,number,x,feetX,middle,ppm,screen\n");
                for(const auto& e:visit.shownLog)fwprintf(log,L"%.4f,%u,%.5f,%.3f,%.3f,%.3f,%.3f\n",e.at,e.number,e.x,e.feetX,e.middle,e.ppm,e.screen);
                fclose(log);
            }
            if(AlbumLayer bubble;visit.bubble.Picture(bubble.pixels,bubble.rect))
            {
                const UINT bw=static_cast<UINT>(bubble.rect.right-bubble.rect.left),bh=static_cast<UINT>(bubble.rect.bottom-bubble.rect.top);
                WritePng(snapshotPath+L".visitor-bubble.png",bw,bh,bw*4,bubble.pixels.data());
            }
            if(FILE* info=nullptr;_wfopen_s(&info,(snapshotPath+L".txt").c_str(),L"w, ccs=UTF-8")==0&&info)
            {
                const auto rest=m.model.ArmRestAngles(),fix=m.model.ArmCorrections();
                fwprintf(info,L"model=%s\nclock=%.2f\narmRest L=%.1f R=%.1f\narmCorrection L=%.1f R=%.1f\nwindow=%dx%d\n",
                         Own(m).modelPath.c_str(),app.clock,rest[0],rest[1],fix[0],fix[1],m.windowSize.cx,m.windowSize.cy);
                fwprintf(info,L"gpu=%s msaa=%u (asked %d)%s%s\n",m.renderer.AdapterName().c_str(),m.renderer.SampleCount(),app.settings.msaa,
                         m.renderer.OldDriver().empty()?L"":L" old driver ",m.renderer.OldDriver().c_str());
                fwprintf(info,L"%s",m.model.DescribeRig().c_str());
                fwprintf(info,L"idle clips=%d played=%d\n",m.model.IdleClipCount(),m.model.IdleClipPlays());
                for(const auto& c:app.mascots)
                    fwprintf(info,L"character %zu x=%.0f watching=%d gestures=%s off=%zu clips played=%d\n",c->slot,CenterX(*c),c->watchingMahjong?1:0,
                             Own(*c).ownGestures?L"own":L"shared",app.settings.DisabledGesturesOf(Own(*c)).size(),c->model.IdleClipPlays());
                if(snapshotMahjong)fwprintf(info,L"%s",DescribeMahjongFeet().c_str());
                if(!CommentsSaid().empty())fwprintf(info,L"watchers said:\n%s",CommentsSaid().c_str());
                fwprintf(info,L"%s",m.model.DescribePenetration().c_str());
                fwprintf(info,L"%s",m.model.DescribeFace().c_str());
                if(snapshotAirHockey)fwprintf(info,L"%s",DescribeAirHockey().c_str());
                if(snapshotTableTennis)fwprintf(info,L"%s",DescribeTableTennis().c_str());
                if(snapshotBowling)fwprintf(info,L"%s",DescribeBowling().c_str());
                if(snapshotGolf)fwprintf(info,L"%s",DescribeGolf().c_str());
                if(snapshotRuins)fwprintf(info,L"%s",DescribeRuins().c_str());
                if(snapshotHanafuda)fwprintf(info,L"%s",DescribeHanafuda().c_str());
                if(snapshotOthello)fwprintf(info,L"%s",DescribeOthello().c_str());
                if(snapshotGomoku)fwprintf(info,L"%s",DescribeGomoku().c_str());
                if(snapshotSolitaire)fwprintf(info,L"%s",DescribeSolitaire().c_str());
                if(snapshotShogi)fwprintf(info,L"%s",DescribeShogi().c_str());
                if(snapshotHexWar)fwprintf(info,L"%s",DescribeHexWar().c_str());
                if(snapshotBlackjack)fwprintf(info,L"%s",DescribeBlackjack().c_str());
                if(snapshotPoker)fwprintf(info,L"%s",DescribePoker().c_str());
                if(snapshotChess)fwprintf(info,L"%s",DescribeChess().c_str());
                if(snapshotForts)fwprintf(info,L"%s",DescribeForts().c_str());
                if(snapshotGinRummy)fwprintf(info,L"%s",DescribeGinRummy().c_str());
                if(snapshotPageOne)fwprintf(info,L"%s",DescribePageOne().c_str());
                if(snapshotBlockTower)fwprintf(info,L"%s",DescribeBlockTower().c_str());
                if(snapshotOldMaid)fwprintf(info,L"%s",DescribeOldMaid().c_str());
                fwprintf(info,L"%s",m.model.DescribeWindowMotions().c_str());
                for(const Visit::Host& h:visit.found)
                    fwprintf(info,L"visit found: %s (%s) at %s\n",h.character.c_str(),h.computer.c_str(),h.address.c_str());
                if(visit.link)
                {
                    const auto c=visit.link->Totals();
                    const RECT r=visit.shown.Rect();
                    fwprintf(info,L"visit state=%d where=%s peer=%s problem=%s\n",static_cast<int>(visit.link->State()),visit.link->Where().c_str(),
                             visit.link->PeerName().c_str(),visit.link->Problem().c_str());
                    fwprintf(info,L"visit sent %u pictures (%u dropped) %.1f KB, received %u pictures %.1f KB, %.1f KB a picture out\n",c.sentPictures,c.droppedPictures,
                             c.sentBytes/1024.0,c.receivedPictures,c.receivedBytes/1024.0,c.sentPictures?c.sentBytes/1024.0/c.sentPictures:0.0);
                    fwprintf(info,L"visit ours x=%.2f m (%.1f px/m), theirs x=%.2f m (%.1f px/m in %dx%d), shown=%d at %ld,%ld-%ld,%ld, turn=%.2f, lines sent %d heard %d\n",
                             ((m.windowX+m.renderer.Project(GroundAnchor(m)).x-(WorkAreaOfWindow(m).left+WorkAreaOfWindow(m).right)*0.5)/(m.pixelsPerUnit/0.08)),m.pixelsPerUnit/0.08,
                             visit.last.x,visit.last.pixelsPerMetre,visit.last.width,visit.last.height,visit.shown.Visible()?1:0,r.left,r.top,r.right,r.bottom,
                             visit.turn,visit.linesSent,visit.linesHeard);
                    fwprintf(info,L"visit video: ours %s, %d frames coded (%.1f KB a frame, %.2f ms each), %d left out; theirs %d decoded (%.2f ms each), %d errors, %u video messages in (%.1f KB a frame), %u key frames asked\n",
                             visit.video?L"H.264":L"pictures",visit.encoded,visit.encoded?visit.codedBytes/1024.0/visit.encoded:0.0,visit.encoded?visit.encodeSeconds*1000/visit.encoded:0.0,
                             visit.skipped,visit.decoded,visit.decoded?visit.decodeSeconds*1000/visit.decoded:0.0,visit.decodeErrors,c.receivedVideo,
                             c.receivedVideo?c.videoBytes/1024.0/c.receivedVideo:0.0,c.keysAsked);
                    fwprintf(info,L"visit decoder: %s\n",visit.decoder.Describe().c_str());
                    fwprintf(info,L"visit time a frame: ours out %.2f ms (coding %.2f), hers in %.2f ms (decoding %.2f, showing %.2f); %d frames, %.1f a second\n",
                             visit.updates?visit.outSeconds*1000/visit.updates:0.0,visit.updates?visit.encodeSeconds*1000/visit.updates:0.0,
                             visit.updates?visit.inSeconds*1000/visit.updates:0.0,visit.updates?visit.decodeSeconds*1000/visit.updates:0.0,
                             visit.updates?visit.shown.Seconds()*1000/visit.updates:0.0,visit.updates,app.clock>0?visit.updates/app.clock:0.0);
                    {
                        const double span=visit.startedAt>=0?app.clock-visit.startedAt:0,moving=span-visit.slowSeconds;
                        fwprintf(info,L"visit pace: still %.1f s of %.1f s; moving %d frames %.1f KB a frame (%.0f kbit/s), still %d frames %.1f KB a frame (%.0f kbit/s); overall %.0f kbit/s\n",
                                 visit.slowSeconds,span,visit.fastFrames,visit.fastFrames?visit.fastBytes/1024.0/visit.fastFrames:0.0,moving>0?visit.fastBytes*8/1000.0/moving:0.0,
                                 visit.slowFrames,visit.slowFrames?visit.slowBytes/1024.0/visit.slowFrames:0.0,visit.slowSeconds>0?visit.slowBytes*8/1000.0/visit.slowSeconds:0.0,
                                 span>0?(visit.fastBytes+visit.slowBytes)*8/1000.0/span:0.0);
                        std::vector<double> m=visit.motions;
                        std::sort(m.begin(),m.end());
                        auto at=[&](double f){return m.empty()?0.0:m[std::min(m.size()-1,static_cast<size_t>(f*(m.size()-1)))];};
                        fwprintf(info,L"visit motion per tick: 10%% %.2f, 25%% %.2f, 50%% %.2f, 75%% %.2f, 90%% %.2f, 99%% %.2f\n",at(0.1),at(0.25),at(0.5),at(0.75),at(0.9),at(0.99));
                    }
                    fwprintf(info,L"visit safety: code %s, %d of hers passed over, %d frames she was taken down while the line was up\n",visit.link->Code().c_str(),visit.refused,visit.hiddenFrames);
                    fwprintf(info,L"visit games: Reversi results (ours-theirs) %s; gomoku %s, shogi %s, chess %s, poker %s, ginrummy %s, pageone %s, oldmaid %s, hanafuda %s, forts %s, mahjong %s (W/L/D ours); board open %d; their face %d px\n",
                             OthelloRemoteResults().c_str(),GomokuRemoteResults().c_str(),ShogiRemoteResults().c_str(),ChessRemoteResults().c_str(),PokerRemoteResults().c_str(),GinRummyRemoteResults().c_str(),PageOneRemoteResults().c_str(),OldMaidRemoteResults().c_str(),HanafudaRemoteResults().c_str(),FortsRemoteResults().c_str(),MahjongRemoteResults().c_str(),visit.gameOpen?1:0,
                             [](){std::vector<std::uint8_t> f;int side=0;return visit.link->PeerFace(f,side)?side:0;}());
                    fwprintf(info,L"visit floor: ours half %.2f m, theirs half %.2f m, shared half %.2f m; walked back %d times\n",
                             (WorkAreaOfWindow(m).right-WorkAreaOfWindow(m).left)*0.5/(m.pixelsPerUnit/0.08),visit.last.floorHalf,visit.floorHalf,visit.walkedBack);
                    fwprintf(info,L"visit theirs here: %d steps, largest %.0f px, %d turned back; ours: %d pictures without their marks\n",
                             visit.steps,visit.largestStep,visit.backSteps,visit.unmatched);
                    auto spread=[](std::vector<double> v){
                        if(v.empty())return std::wstring(L"none");
                        std::sort(v.begin(),v.end());
                        auto at=[&](double f){return v[std::min(v.size()-1,static_cast<size_t>(f*(v.size()-1)))];};
                        wchar_t text[128];
                        swprintf_s(text,L"median %.1f, 90%% %.1f, 99%% %.1f, most %.1f",at(0.5),at(0.9),at(0.99),v.back());
                        return std::wstring(text);};
                    std::vector<double> gapsMs;
                    for(const double g:visit.gaps)gapsMs.push_back(g*1000);
                    fwprintf(info,L"visit theirs here, body: %d turned back; steps px %s; ms between pictures %s\n",visit.bodyBack,
                             spread(visit.bodySteps).c_str(),spread(gapsMs).c_str());
                    fwprintf(info,L"visit fit: ours %d of %d frames moved off the feet point, %d cut out, %d shrunk to fit (least %.2f), widest %d px; theirs %.1f-%.1f px/m\n",
                             visit.movedFrames,visit.fitFrames,visit.cutFrames,visit.fitShrunk,visit.fitLeast,visit.widest,visit.ppmLeast,visit.ppmMost);
                    fwprintf(info,L"visit theirs here, walking jitter px (%zu): %s\n",visit.jitter.size(),spread(visit.jitter).c_str());
                }
                for(const auto& [key,label]:MascotModel::IdleGestureChoices())
                    if(key.rfind(L"clip:",0)==0)fwprintf(info,L"%s = %s\n",key.c_str(),label.c_str());
                for(size_t i=0;i<clearance.size();++i)
                    fwprintf(info,L"clearance %.1f %.3f %.3f %s %s\n",clearance[i][0],clearance[i][1],clearance[i][2],
                             clearanceBones[i][0].c_str(),clearanceBones[i][1].c_str());
                fclose(info);
            }
            DestroyWindow(app.hwnd);
        }
    }
    if(foregroundHook)UnhookWinEvent(foregroundHook);
    CloseHandle(timer);
    EndVisit();
    app.mascots.clear();

    if(instanceMutex){CloseHandle(instanceMutex);instanceMutex=nullptr;}
    if(app.restart)
    {
        wchar_t exe[MAX_PATH]{};
        GetModuleFileNameW(nullptr,exe,MAX_PATH);
        STARTUPINFOW si{sizeof(si)};
        PROCESS_INFORMATION pi{};
        if(CreateProcessW(exe,nullptr,nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&pi))
        {CloseHandle(pi.hThread);CloseHandle(pi.hProcess);}
    }
    CoUninitialize();
    return 0;
}
