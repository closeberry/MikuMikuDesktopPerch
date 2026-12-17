#pragma once
#include <windows.h>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace MikuMikuDesktopPerch
{
    // A phrase made into speech by the voice engine: the WAV file and when each syllable
    // starts in it (seconds; L"、" for a pause), for the mouth. An engine that does not say how
    // the text is read (Irodori-TTS) leaves morae empty: see SpreadSyllables.
    struct VoiceClip
    {
        std::string wav;
        double seconds=0;
        std::vector<std::pair<double,std::wstring>> morae;
    };

    // Where speech comes from: a VOICEVOX-compatible engine or Irodori-TTS-Server on this
    // computer (endpoint), or VOICEVOX's own files used directly (direct, the VOICEVOX folder),
    // without its engine.
    struct VoiceSource
    {
        bool direct=false;
        std::wstring endpoint;
        std::wstring folder;
        double styleStrength=1.0;   // AivisSpeech's style strength (sent as intonationScale; other engines ignore it)
        std::wstring voice;         // Irodori-TTS's voice, by name (the others' is the style id)
        std::wstring caption;       // Irodori-TTS: the voice in words (voice "none"), or how a reference voice speaks
    };

    // Where the engines listen by default.
    inline constexpr const wchar_t* VoicevoxEndpoint=L"http://127.0.0.1:50021";
    inline constexpr const wchar_t* AivisSpeechEndpoint=L"http://127.0.0.1:10101";
    inline constexpr const wchar_t* IrodoriEndpoint=L"http://127.0.0.1:8088";
    // Whether an endpoint is AivisSpeech's, or Irodori-TTS-Server's (its port).
    bool IsAivisSpeech(const std::wstring& endpoint);
    bool IsIrodori(const std::wstring& endpoint);
    // Irodori-TTS's voice made from its description, without a reference sound.
    inline constexpr const wchar_t* IrodoriNoReference=L"none";

    // The voices offered ("character（style）", style id; from Irodori-TTS the voice's name and its
    // place in the list), waiting a few seconds at most.
    // Returns an explanation on failure (empty on success).
    std::wstring ListVoices(const VoiceSource& source,std::vector<std::pair<std::wstring,int>>& voices);

    // Say text in a voice right away (waiting for it): the WAV file. Returns an explanation
    // on failure (empty on success).
    std::wstring SynthesizeVoice(const VoiceSource& source,int speaker,const std::wstring& text,std::string& wav);

    // A phrase made into speech, with when each syllable is said, right away (waiting for it).
    // Returns an explanation on failure (empty on success).
    std::wstring MakeVoiceClip(const VoiceSource& source,int speaker,const std::wstring& text,VoiceClip& clip);

    // The syllables of a clip that came without them, spread over the voiced parts of its sound.
    void SpreadSyllables(VoiceClip& clip,const std::vector<std::wstring>& morae);

    // Speech in the background, from a VOICEVOX-compatible engine (VOICEVOX, AivisSpeech, ...)
    // on this computer (POST /audio_query, then /synthesis), from Irodori-TTS-Server (POST
    // /v1/audio/speech) or from VOICEVOX's files directly.
    // Phrases are made one at a time, in the order asked.
    class VoiceEngine
    {
    public:
        // Posted to the notify window when a phrase is done: wParam is a heap-allocated
        // VoiceClip* the receiver deletes (nullptr when it failed), lParam the request id.
        static constexpr UINT DoneMessage=WM_APP+22;

        explicit VoiceEngine(HWND notify);
        ~VoiceEngine();
        VoiceEngine(const VoiceEngine&)=delete;
        VoiceEngine& operator=(const VoiceEngine&)=delete;

        // Queue a phrase; returns its request id.
        int Speak(const VoiceSource& source,int speaker,const std::wstring& text);
        void CancelAll();   // phrases not yet made are dropped (results still on the way are ignored by id)

    private:
        struct Job {int id;VoiceSource source;int speaker;std::wstring text;};
        void Run();

        HWND notify;
        std::thread worker;
        std::mutex mutex;
        std::condition_variable wake;
        std::deque<Job> jobs;
        bool quit=false;
        int nextId=1;
    };
}
