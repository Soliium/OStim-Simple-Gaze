#include "OStim/OStimProvider.h"

#include <nlohmann/json.hpp>

namespace osg
{
    namespace
    {
        constexpr auto OStimPlugin = "OStim.esp"sv;

        // OStim.esp OStimSchlongifiedFaction (checked in the 7.5.2a ESP). OStim adds every scene actor with a
        // penis to it when the thread starts (ThreadActor constructor, CompatibilityTable::hasSchlong: OStim's
        // actor properties, then SoS, then TNG, then the base sex), and removes it when the actor is freed.
        constexpr RE::FormID SchlongifiedFactionID = 0xE9C;

        std::string_view KindName(ParticipantKind a_kind)
        {
            switch (a_kind) {
            case ParticipantKind::Male:
                return "M"sv;
            case ParticipantKind::Female:
                return "F"sv;
            case ParticipantKind::Futa:
                return "Futa"sv;
            default:
                return "Creature"sv;
            }
        }

        std::string Describe(const SceneInfo& a_scene)
        {
            std::string text;
            for (const auto& participant : a_scene.participants) {
                const auto actor = participant.handle.get();
                if (!text.empty()) {
                    text += ", ";
                }
                text += std::format("{}({})", actor ? actor->GetDisplayFullName() : "<unloaded>", KindName(participant.kind));
            }
            return text;
        }

        const SceneInfo* FindThread(const std::vector<SceneInfo>& a_scenes, int a_thread)
        {
            const auto it = std::ranges::find(a_scenes, a_thread, &SceneInfo::thread);
            return it != a_scenes.end() ? &*it : nullptr;
        }
    }

    void OStimProvider::LoadForms()
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        _schlongFaction = data ? data->LookupForm<RE::TESFaction>(SchlongifiedFactionID, OStimPlugin) : nullptr;
        if (_schlongFaction) {
            logger::info("Scene: futa detection uses OStimSchlongifiedFaction");
        } else {
            logger::warn("Scene: OStimSchlongifiedFaction not found in OStim.esp, futa actors count as female");
        }
    }

    void OStimProvider::OnEndEvent(int a_thread, std::string_view a_json)
    {
        // {"actors":[...],"metadata":[...],"originator":"normal","scene":"..."}
        const auto json = nlohmann::json::parse(a_json, nullptr, false);
        if (!json.is_object()) {
            return;
        }
        const auto it = json.find("originator");
        if (it == json.end() || !it->is_string()) {
            return;
        }
        const auto originator = it->get<std::string>();
        logger::debug("Scene: OStim thread {} ended, originator {}", a_thread, originator);
        if (core::IsCastChange(originator)) {
            _table.OnCastChange(a_thread);
            MarkDirty();
        }
    }

    ParticipantKind OStimProvider::Classify(RE::Actor* a_actor) const
    {
        if (!a_actor->HasKeywordString("ActorTypeNPC"sv)) {
            return ParticipantKind::Creature;
        }
        const auto* base = a_actor->GetActorBase();
        if (!base || base->GetSex() != RE::SEX::kFemale) {
            return ParticipantKind::Male;
        }
        return _schlongFaction && a_actor->IsInFaction(_schlongFaction) ? ParticipantKind::Futa : ParticipantKind::Female;
    }

    OStimProvider::Cast OStimProvider::BuildCast(const core::ThreadState& a_thread) const
    {
        Cast result;
        for (const auto id : a_thread.cast) {
            auto* actor = RE::TESForm::LookupByID<RE::Actor>(id);
            if (!actor) {
                continue;
            }
            result.hasChild = result.hasChild || actor->IsChild();
            result.hasPlayer = result.hasPlayer || actor->IsPlayerRef();
            result.participants.push_back({ actor->GetHandle(), Classify(actor) });
        }
        return result;
    }

    void OStimProvider::NoteChild(int a_thread, bool a_hasChild)
    {
        const auto it = std::ranges::find(_childWarned, a_thread);
        if (!a_hasChild) {
            if (it != _childWarned.end()) {
                _childWarned.erase(it);
            }
        } else if (it == _childWarned.end()) {
            _childWarned.push_back(a_thread);
            logger::warn("Scene: thread {} includes a child actor, ignoring this scene", a_thread);
        }
    }

    bool OStimProvider::IsAnimating(RE::Actor* a_actor) const
    {
        if (!a_actor) {
            return false;
        }
        // The player's thread counts even before its cast is known (events only).
        if (a_actor->IsPlayerRef() && std::ranges::contains(_threads, core::PlayerThreadId, &core::ThreadState::id)) {
            return true;
        }
        return std::ranges::any_of(_threads, [&](const core::ThreadState& a_thread) { return std::ranges::contains(a_thread.cast, a_actor->GetFormID()); });
    }

    bool OStimProvider::Poll()
    {
        auto snapshot = _table.Take();
        _threads = std::move(snapshot.threads);
        _restarting.insert(_restarting.end(), snapshot.restarting.begin(), snapshot.restarting.end());
        for (const auto id : snapshot.ended) {
            logger::debug("Scene: OStim thread {} closed", id);
            std::erase(_childWarned, id);
        }

        std::vector<SceneInfo> scenes;
        for (const auto& thread : _threads) {
            if (!thread.castKnown) {
                continue;
            }
            auto cast = BuildCast(thread);
            NoteChild(thread.id, cast.hasChild);
            if (cast.hasChild || cast.participants.empty()) {
                continue;
            }
            SceneInfo scene;
            scene.thread = thread.id;
            scene.involvesPlayer = cast.hasPlayer;
            scene.participants = std::move(cast.participants);
            scenes.push_back(std::move(scene));
        }
        if (scenes == _scenes) {
            return false;
        }

        for (const auto& scene : scenes) {
            const auto* old = FindThread(_scenes, scene.thread);
            if (!old) {
                logger::info("Scene started: thread={} actors=[{}]{}", scene.thread, Describe(scene), scene.involvesPlayer ? " (player)" : "");
            } else if (scene.participants != old->participants) {
                logger::info("Scene changed: thread={} actors=[{}]", scene.thread, Describe(scene));
            }
        }
        for (const auto& old : _scenes) {
            if (!FindThread(scenes, old.thread)) {
                logger::info("Scene ended: thread={}{}", old.thread, snapshot.restarting.empty() ? "" : " (a cast change is restarting a scene)");
            }
        }
        _scenes = std::move(scenes);
        return true;
    }

    void OStimProvider::Reset()
    {
        _table.Clear();
        _threads.clear();
        _scenes.clear();
        _restarting.clear();
        _childWarned.clear();
        _dirty.store(true);
    }
}
