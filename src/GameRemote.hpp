#pragma once
#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace MikuMikuDesktopPerch
{
    // Playing someone else over the visit link (Visit.hpp) instead of her, at a board game:
    // "her" moves are theirs (the window's <Game>RemoteMove), ours go out through sendMove.
    // No lines, no easing, no model. A move is a few bytes, as the game packs it, numbered
    // from the sender's side (the receiving window turns it round).
    struct GameRemote
    {
        bool on=false;
        int first=-1;                 // who starts the first game (You, Her); then it alternates
        // Card games: both deal from the same seed (each side gave half), the inviter's table
        // as it comes, the other's with the two seats swapped; the next game's seed follows.
        std::uint32_t seed=0;
        bool swapped=false;
        bool autoplay=false;          // diagnostics: our moves and "again" by themselves
        std::function<void(const std::vector<std::uint8_t>& move)> sendMove;
        std::function<void()> sendAgain;            // ready for the next game
        std::function<void(int winner)> onResult;   // a game played to its end: You, Her, or -1 a tie
    };

    // The window's side of it: their moves waiting, who has asked for the next game, and why
    // they left (the game then ends where it stands).
    struct GameRemoteState
    {
        std::deque<std::vector<std::uint8_t>> moves;
        bool ownAgain=false,theirAgain=false,gone=false,resultTold=false;
        std::wstring note,results;
        unsigned long long autoAt=0;
        void Open(){*this={};}
        int games=0;                  // games started since the window opened
        void NewGame(unsigned long long now){ownAgain=theirAgain=resultTold=false;autoAt=now+400;++games;}
        // The seed for the game about to start (NewGame not yet called for it).
        static std::uint32_t SeedFor(std::uint32_t seed,int game){return seed^(0x9E3779B9u*static_cast<std::uint32_t>(game+1));}
    };
}
