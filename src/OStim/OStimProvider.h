#pragma once

#include "Core.h"
#include "OStim/ISceneProvider.h"

namespace osg
{
    // Turns OStim's thread reports into scenes. Shared by the native and the events-only provider, which differ
    // only in how the reports and the casts arrive.
    //
    // Nothing is polled from OStim: the reports fill a thread table, and Poll() reads that table on the main thread.
    class OStimProvider : public ISceneProvider
    {
    public:
        // Looks up OStim.esp's forms. Call on the main thread before registering for events.
        void LoadForms();

        bool Poll() override;
        void Reset() override;
        [[nodiscard]] bool ConsumeDirty() override { return _dirty.exchange(false); }
        [[nodiscard]] const std::vector<SceneInfo>& Scenes() const override { return _scenes; }
        [[nodiscard]] std::vector<RE::FormID> TakeRestarting() override { return std::exchange(_restarting, {}); }
        [[nodiscard]] bool IsAnimating(RE::Actor* a_actor) const override;

        // OStim never touches IsNPC (GameActor::lock and unlock, checked 7.4c to 7.5.2a).
        [[nodiscard]] bool ManagesIsNPC() const override { return false; }

    protected:
        // Any thread: OStim reported something, so the next frame polls.
        void MarkDirty() { _dirty.store(true); }

        // Any thread: an ostim_thread_end event, whose JSON says why the thread ended. Only touches the thread table.
        void OnEndEvent(int a_thread, std::string_view a_json);

        // OStimNG GameAPI/GameEvents.cpp.
        static constexpr auto EndEvent = "ostim_thread_end"sv;

        core::ThreadTable _table;

    private:
        struct Cast
        {
            std::vector<Participant> participants;
            bool hasChild{ false };
            bool hasPlayer{ false };
        };

        [[nodiscard]] Cast BuildCast(const core::ThreadState& a_thread) const;
        [[nodiscard]] ParticipantKind Classify(RE::Actor* a_actor) const;
        // Logs a child scene once per thread, not on every read.
        void NoteChild(int a_thread, bool a_hasChild);

        std::atomic<bool> _dirty{ true };

        // Main thread only from here on.
        RE::TESFaction* _schlongFaction{ nullptr };
        std::vector<core::ThreadState> _threads;  // as of the last Poll, by thread ID
        std::vector<SceneInfo> _scenes;
        std::vector<RE::FormID> _restarting;
        std::vector<int> _childWarned;
    };
}
