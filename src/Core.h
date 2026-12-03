#pragma once

// Game-independent logic, kept free of CommonLib so it can be tested outside Skyrim.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace osg::core
{
    // Next index when cycling, wrapping around. With no current selection it starts at the first entry.
    [[nodiscard]] inline std::optional<std::size_t> NextIndex(std::optional<std::size_t> a_current, std::size_t a_count)
    {
        if (a_count == 0) {
            return std::nullopt;
        }
        if (!a_current || *a_current >= a_count) {
            return std::size_t{ 0 };
        }
        return (*a_current + 1) % a_count;
    }

    // Strength (0 to 1) of a pulse a_elapsed seconds after it started: rises from 0 to 1 and back to 0
    // over a_duration seconds. 0 before the start and once it's over.
    [[nodiscard]] inline float PulseIntensity(float a_elapsed, float a_duration)
    {
        if (a_duration <= 0.0f || a_elapsed <= 0.0f || a_elapsed >= a_duration) {
            return 0.0f;
        }
        constexpr float pi = 3.14159265f;
        return std::sin(pi * a_elapsed / a_duration);
    }

    // Gaze options of one channel, in cycling order: 0 = off, 1 = camera, 2 + i = the i-th other actor.
    inline constexpr std::size_t GazeOff = 0;
    inline constexpr std::size_t GazeCamera = 1;
    inline constexpr std::size_t GazeFirstActor = 2;

    // The option after a_current, wrapping back to off after the last actor.
    [[nodiscard]] constexpr std::size_t NextGazeOption(std::size_t a_current, std::size_t a_actorCount)
    {
        return (a_current + 1) % (GazeFirstActor + a_actorCount);
    }

    // Eye angles as the engine's face data stores them: radians relative to the head,
    // heading > 0 = looking right, pitch > 0 = looking up.
    struct EyeAngles
    {
        float heading{ 0.0f };
        float pitch{ 0.0f };
    };

    // The engine's own eye range (also the range of the LookLeft/Right/Up/Down morphs).
    inline constexpr float EyeHeadingLimit = 0.489f;
    inline constexpr float EyePitchLimit = 0.349f;

    // Angles to look along a direction given in the head's frame (right, forward, up), clamped to the eye range.
    // Nothing when the target is closer than one unit.
    [[nodiscard]] inline std::optional<EyeAngles> EyeAnglesFor(float a_right, float a_forward, float a_up, bool a_invertHeading, bool a_invertPitch)
    {
        if (a_right * a_right + a_forward * a_forward + a_up * a_up < 1.0f) {
            return std::nullopt;
        }
        EyeAngles angles;
        angles.heading = std::atan2(a_right, a_forward);
        angles.pitch = std::atan2(a_up, std::sqrt(a_right * a_right + a_forward * a_forward));
        if (a_invertHeading) {
            angles.heading = -angles.heading;
        }
        if (a_invertPitch) {
            angles.pitch = -angles.pitch;
        }
        angles.heading = std::clamp(angles.heading, -EyeHeadingLimit, EyeHeadingLimit);
        angles.pitch = std::clamp(angles.pitch, -EyePitchLimit, EyePitchLimit);
        return angles;
    }

    [[nodiscard]] inline std::string_view Trim(std::string_view a_text)
    {
        constexpr std::string_view whitespace = " \t\r\n";
        const auto first = a_text.find_first_not_of(whitespace);
        if (first == std::string_view::npos) {
            return {};
        }
        return a_text.substr(first, a_text.find_last_not_of(whitespace) - first + 1);
    }

    [[nodiscard]] inline std::int64_t NowMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    // ---------------------------------------------------------------------------------------------
    // OStim Standalone versions
    // ---------------------------------------------------------------------------------------------

    // A version packed the way SKSE packs plugin versions (REL::Version::pack), which is also how OStim
    // Standalone numbers itself since 7.3: 7.5.2a = 7.5.2.1 = 0x07050021.
    [[nodiscard]] constexpr std::uint32_t PackVersion(std::uint32_t a_major, std::uint32_t a_minor, std::uint32_t a_patch, std::uint32_t a_hotfix)
    {
        return ((a_major & 0xFF) << 24) | ((a_minor & 0xFF) << 16) | ((a_patch & 0xFFF) << 4) | (a_hotfix & 0xF);
    }

    [[nodiscard]] inline std::string VersionText(std::uint32_t a_packed)
    {
        return std::format("{}.{}.{}.{}", a_packed >> 24, (a_packed >> 16) & 0xFF, (a_packed >> 4) & 0xFFF, a_packed & 0xF);
    }

    // OStim 7.3.1 is the first with every ostim_thread_* event this mod reads (scenechanged 7.2d, the end
    // event's JSON 7.3.1). Anything below 7 is OStim SE or OStim NG.
    inline constexpr std::uint32_t OStimMinimumVersion = PackVersion(7, 3, 1, 0);
    inline constexpr std::uint32_t OStimFirstStandalone = PackVersion(7, 0, 0, 0);

    // The ThreadInterface ABI the vendored headers (OStim 7.5.2a) describe, and the newest OStim checked to have it.
    inline constexpr std::uint32_t OStimThreadAbi = 3;
    inline constexpr std::uint32_t OStimNewestKnownVersion = PackVersion(7, 5, 2, 1);

    // ThreadInterface::getVersion() returned a small ABI number up to 7.5b (1, 2, then 3 from 7.5a) and the
    // packed plugin version from 7.5c (0x07050003) on. Maps either to an ABI number, or nothing for a version
    // newer than this build knows, whose interface may have changed.
    [[nodiscard]] constexpr std::optional<std::uint32_t> OStimAbiFromInterfaceVersion(std::uint32_t a_reported)
    {
        constexpr std::uint32_t firstPacked = PackVersion(7, 5, 0, 3);
        if (a_reported < PackVersion(1, 0, 0, 0)) {
            return a_reported;
        }
        if (a_reported >= firstPacked && a_reported <= OStimNewestKnownVersion) {
            return OStimThreadAbi;
        }
        return std::nullopt;
    }

    // ---------------------------------------------------------------------------------------------
    // OStim threads
    // ---------------------------------------------------------------------------------------------

    // OThread.psc: the thread containing the player always has the ID 0.
    inline constexpr int PlayerThreadId = 0;

    // Thread ID from an OStim mod event's numArg, which carries it as a float.
    [[nodiscard]] inline std::optional<int> ThreadIdFromArg(float a_arg)
    {
        if (!std::isfinite(a_arg) || a_arg < -0.5f || a_arg > 1.0e6f) {
            return std::nullopt;
        }
        return static_cast<int>(std::lround(a_arg));
    }

    // One running OStim thread, as its events describe it.
    struct ThreadState
    {
        int id{ -1 };
        bool playing{ false };            // a scene (OStim node) has started
        bool castKnown{ false };
        std::vector<std::uint32_t> cast;  // actor FormIDs, in OStim's position order
        std::uint64_t ticket{ 0 };        // the cast request whose answer is still accepted

        bool operator==(const ThreadState&) const = default;
    };

    // Every running OStim thread, built from OStim's start, scene-changed and end reports. Safe from any
    // thread: OStim reports on the main thread, Papyrus threads and its own background threads, and only the
    // main thread reads. It holds FormIDs, never an OStim object, so nothing dangles once OStim deletes a thread.
    //
    // A report may come with the cast (native interface) or without it (mod events). Without it, the report
    // returns a ticket: ask OStim for the cast and hand the answer to OnCast with that ticket. An answer to an
    // older request, or for a thread that has ended since, is dropped.
    //
    // Order: OStim's native listeners report a thread's first scene before its start; the mod events report
    // the start first. Both are handled.
    class ThreadTable
    {
    public:
        std::optional<std::uint64_t> OnStart(int a_id, std::optional<std::vector<std::uint32_t>> a_cast, bool a_scenePlaying)
        {
            const std::scoped_lock lock(_lock);
            auto [it, created] = _threads.try_emplace(a_id);
            auto& thread = it->second;
            if (created) {
                thread.id = a_id;
            }
            thread.playing = thread.playing || a_scenePlaying;
            return Update(thread, std::move(a_cast));
        }

        std::optional<std::uint64_t> OnSceneChanged(int a_id, std::optional<std::vector<std::uint32_t>> a_cast)
        {
            const std::scoped_lock lock(_lock);
            auto& thread = _threads[a_id];
            thread.id = a_id;
            thread.playing = true;
            return Update(thread, std::move(a_cast));
        }

        // Returns false when the answer no longer counts.
        bool OnCast(int a_id, std::uint64_t a_ticket, std::vector<std::uint32_t> a_cast)
        {
            const std::scoped_lock lock(_lock);
            const auto it = _threads.find(a_id);
            if (it == _threads.end() || it->second.ticket != a_ticket) {
                return false;
            }
            // OStim has no thread without actors, so an empty answer means it couldn't read the thread.
            if (a_cast.empty()) {
                return false;
            }
            it->second.cast = std::move(a_cast);
            it->second.castKnown = true;
            return true;
        }

        void OnEnd(int a_id)
        {
            const std::scoped_lock lock(_lock);
            if (const auto it = _threads.find(a_id); it != _threads.end()) {
                _endedCasts[a_id] = std::move(it->second.cast);
                _threads.erase(it);
            }
            _ended.push_back(a_id);
            // Nothing takes the ends while the mod is disabled; only the latest matter.
            if (_ended.size() > MaxEnded) {
                _ended.erase(_ended.begin());
            }
        }

        // OStim ended this thread only to restart it with another cast. Comes right after OnEnd, before
        // the next Take.
        void OnCastChange(int a_id)
        {
            const std::scoped_lock lock(_lock);
            if (const auto it = _endedCasts.find(a_id); it != _endedCasts.end()) {
                _restarting.insert(_restarting.end(), it->second.begin(), it->second.end());
                _endedCasts.erase(it);
            }
        }

        // Forgets every thread, for a game load. OStim drops its threads on a load without ending them.
        void Clear()
        {
            const std::scoped_lock lock(_lock);
            _threads.clear();
            _ended.clear();
            _endedCasts.clear();
            _restarting.clear();
        }

        struct Snapshot
        {
            std::vector<ThreadState> threads;  // by thread ID
            std::vector<int> ended;            // threads that ended since the last Take, in order
            std::vector<std::uint32_t> restarting;  // actors of threads that ended for a cast change
        };

        // The running threads now, and which threads ended since the last call.
        [[nodiscard]] Snapshot Take()
        {
            const std::scoped_lock lock(_lock);
            Snapshot snapshot;
            snapshot.threads.reserve(_threads.size());
            for (const auto& [id, thread] : _threads) {
                snapshot.threads.push_back(thread);
            }
            snapshot.ended.swap(_ended);
            snapshot.restarting.swap(_restarting);
            _endedCasts.clear();
            return snapshot;
        }

    private:
        // A known cast is kept until the new one arrives, so a scene change doesn't blank the cast.
        std::optional<std::uint64_t> Update(ThreadState& a_thread, std::optional<std::vector<std::uint32_t>> a_cast)
        {
            a_thread.ticket = _nextTicket++;
            if (a_cast) {
                if (!a_cast->empty()) {
                    a_thread.cast = std::move(*a_cast);
                    a_thread.castKnown = true;
                }
                return std::nullopt;
            }
            return a_thread.ticket;
        }

        static constexpr std::size_t MaxEnded = 64;

        std::mutex _lock;
        std::map<int, ThreadState> _threads;
        std::vector<int> _ended;
        std::map<int, std::vector<std::uint32_t>> _endedCasts;  // since the last Take
        std::vector<std::uint32_t> _restarting;
        std::uint64_t _nextTicket{ 1 };  // never reset, so an answer from before a Clear can't match
    };

    // The "originator" in OStim's ostim_thread_end: what ended the thread. These three mean OStim is about to
    // start it again with another cast (ThreadManager::migrateThread); anything else is a real end.
    [[nodiscard]] constexpr bool IsCastChange(std::string_view a_originator)
    {
        return a_originator == "add" || a_originator == "remove" || a_originator == "swap";
    }

    // ---------------------------------------------------------------------------------------------
    // Gazes across a cast change
    // ---------------------------------------------------------------------------------------------

    enum class GazeMode : std::uint8_t
    {
        Off,
        Camera,
        Actor
    };

    struct CarriedChannel
    {
        GazeMode mode{ GazeMode::Off };
        std::uint32_t target{ 0 };  // FormID, for GazeMode::Actor

        bool operator==(const CarriedChannel&) const = default;
    };

    // One actor's gaze, remembered while OStim restarts their scene.
    struct CarriedGaze
    {
        std::uint32_t actor{ 0 };
        CarriedChannel head;
        CarriedChannel eyes;
    };

    // Keeps gazes and the selection while OStim restarts a scene with another cast. The gazes themselves are
    // released at the end as usual; what was remembered is handed back once a thread has the actor again.
    // FormIDs only, so nothing dangles. Main thread only.
    class GazeCarry
    {
    public:
        // OStim waits about half a second between the two threads (longer if a mod asks for it).
        static constexpr std::int64_t LifetimeMs = 5000;

        void Remember(const CarriedGaze& a_gaze, std::int64_t a_now)
        {
            std::erase_if(_gazes, [&](const Entry& a_entry) { return a_entry.gaze.actor == a_gaze.actor; });
            _gazes.push_back({ a_gaze, a_now + LifetimeMs });
        }

        void RememberSelection(std::uint32_t a_actor, std::int64_t a_now)
        {
            _selected = a_actor;
            _selectedUntil = a_now + LifetimeMs;
        }

        // Takes out the gazes of actors who are in a scene again. A gaze at someone who isn't in the same thread
        // is dropped. Then forgets what's too old; matches go first, so a pause in between doesn't matter.
        // a_scenes: actor -> thread.
        template <class Map>
        [[nodiscard]] std::vector<CarriedGaze> TakeBack(const Map& a_scenes, std::int64_t a_now)
        {
            std::vector<CarriedGaze> result;
            std::erase_if(_gazes, [&](const Entry& a_entry) {
                const auto self = a_scenes.find(a_entry.gaze.actor);
                if (self == a_scenes.end()) {
                    return a_now >= a_entry.until;
                }
                auto gaze = a_entry.gaze;
                for (auto* channel : { &gaze.head, &gaze.eyes }) {
                    if (channel->mode == GazeMode::Actor) {
                        const auto target = a_scenes.find(channel->target);
                        if (target == a_scenes.end() || target->second != self->second) {
                            *channel = {};
                        }
                    }
                }
                if (gaze.head.mode != GazeMode::Off || gaze.eyes.mode != GazeMode::Off) {
                    result.push_back(gaze);
                }
                return true;
            });
            return result;
        }

        // The remembered selection, if that actor is in a scene again.
        template <class Map>
        [[nodiscard]] std::optional<std::uint32_t> TakeSelection(const Map& a_scenes, std::int64_t a_now)
        {
            if (_selected == 0) {
                return std::nullopt;
            }
            const auto selected = _selected;
            if (a_scenes.find(selected) != a_scenes.end()) {
                _selected = 0;
                return selected;
            }
            if (a_now >= _selectedUntil) {
                _selected = 0;
            }
            return std::nullopt;
        }

        void Clear()
        {
            _gazes.clear();
            _selected = 0;
        }

        [[nodiscard]] bool Empty() const { return _gazes.empty() && _selected == 0; }

    private:
        struct Entry
        {
            CarriedGaze gaze;
            std::int64_t until{ 0 };
        };

        std::vector<Entry> _gazes;
        std::uint32_t _selected{ 0 };
        std::int64_t _selectedUntil{ 0 };
    };

    // ---------------------------------------------------------------------------------------------
    // Look modifiers
    // ---------------------------------------------------------------------------------------------

    // Hides the LookDown/Left/Right/Up modifiers (8-11) from one face update and puts them back after it.
    // OStim writes them from its own thread and can do so in between: each is replaced by a negative zero,
    // which the engine treats as zero, and only a value that's still exactly that is put back.
    class LookModifierHold
    {
    public:
        static constexpr std::uint32_t First = 8;
        static constexpr std::uint32_t Count = 4;

        // False, and nothing changed, when there's nothing to hide.
        bool Hide(float* a_values, std::uint32_t a_count)
        {
            _held = false;
            if (!a_values || a_count < First + Count) {
                return false;
            }
            for (std::uint32_t i = 0; i < Count; ++i) {
                _saved[i] = a_values[First + i];
                if (_saved[i] != 0.0f) {
                    a_values[First + i] = -0.0f;
                    _held = true;
                }
            }
            return _held;
        }

        void Restore(float* a_values, std::uint32_t a_count)
        {
            if (!_held || !a_values || a_count < First + Count) {
                return;
            }
            for (std::uint32_t i = 0; i < Count; ++i) {
                auto& value = a_values[First + i];
                if (_saved[i] != 0.0f && value == 0.0f && std::signbit(value)) {
                    value = _saved[i];
                }
            }
            _held = false;
        }

    private:
        float _saved[Count]{};
        bool _held{ false };
    };
    // ---------------------------------------------------------------------------------------------
    // Keys
    // ---------------------------------------------------------------------------------------------

    constexpr std::uint32_t UnboundKey = 0;
    constexpr std::uint32_t EscapeKey = 1;
    constexpr std::uint32_t MaxKeyboardKey = 255;

    // A DirectInput scan code as a readable label.
    [[nodiscard]] inline std::string KeyName(std::uint32_t a_key)
    {
        struct Entry
        {
            std::uint32_t key;
            std::string_view name;
        };
        static constexpr Entry names[]{
            { 0x01, "Esc" }, { 0x02, "1" }, { 0x03, "2" }, { 0x04, "3" }, { 0x05, "4" }, { 0x06, "5" }, { 0x07, "6" }, { 0x08, "7" },
            { 0x09, "8" }, { 0x0A, "9" }, { 0x0B, "0" }, { 0x0C, "-" }, { 0x0D, "=" }, { 0x0E, "Backspace" }, { 0x0F, "Tab" },
            { 0x10, "Q" }, { 0x11, "W" }, { 0x12, "E" }, { 0x13, "R" }, { 0x14, "T" }, { 0x15, "Y" }, { 0x16, "U" }, { 0x17, "I" },
            { 0x18, "O" }, { 0x19, "P" }, { 0x1A, "[" }, { 0x1B, "]" }, { 0x1C, "Enter" }, { 0x1D, "Left Ctrl" },
            { 0x1E, "A" }, { 0x1F, "S" }, { 0x20, "D" }, { 0x21, "F" }, { 0x22, "G" }, { 0x23, "H" }, { 0x24, "J" }, { 0x25, "K" },
            { 0x26, "L" }, { 0x27, ";" }, { 0x28, "'" }, { 0x29, "`" }, { 0x2A, "Left Shift" }, { 0x2B, "\\" },
            { 0x2C, "Z" }, { 0x2D, "X" }, { 0x2E, "C" }, { 0x2F, "V" }, { 0x30, "B" }, { 0x31, "N" }, { 0x32, "M" }, { 0x33, "," },
            { 0x34, "." }, { 0x35, "/" }, { 0x36, "Right Shift" }, { 0x37, "Num *" }, { 0x38, "Left Alt" }, { 0x39, "Space" },
            { 0x3A, "Caps Lock" }, { 0x3B, "F1" }, { 0x3C, "F2" }, { 0x3D, "F3" }, { 0x3E, "F4" }, { 0x3F, "F5" }, { 0x40, "F6" },
            { 0x41, "F7" }, { 0x42, "F8" }, { 0x43, "F9" }, { 0x44, "F10" }, { 0x45, "Num Lock" }, { 0x46, "Scroll Lock" },
            { 0x47, "Num 7" }, { 0x48, "Num 8" }, { 0x49, "Num 9" }, { 0x4A, "Num -" }, { 0x4B, "Num 4" }, { 0x4C, "Num 5" },
            { 0x4D, "Num 6" }, { 0x4E, "Num +" }, { 0x4F, "Num 1" }, { 0x50, "Num 2" }, { 0x51, "Num 3" }, { 0x52, "Num 0" },
            { 0x53, "Num ." }, { 0x56, "<>" }, { 0x57, "F11" }, { 0x58, "F12" }, { 0x9C, "Num Enter" }, { 0x9D, "Right Ctrl" },
            { 0xB5, "Num /" }, { 0xB7, "Print Screen" }, { 0xB8, "Right Alt" }, { 0xC5, "Pause" }, { 0xC7, "Home" }, { 0xC8, "Up" },
            { 0xC9, "Page Up" }, { 0xCB, "Left" }, { 0xCD, "Right" }, { 0xCF, "End" }, { 0xD0, "Down" }, { 0xD1, "Page Down" },
            { 0xD2, "Insert" }, { 0xD3, "Delete" },
        };
        if (a_key == UnboundKey) {
            return "None";
        }
        const auto it = std::ranges::find(names, a_key, &Entry::key);
        return it != std::ranges::end(names) ? std::string(it->name) : std::format("Key {}", a_key);
    }
}
