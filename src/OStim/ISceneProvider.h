#pragma once

namespace osg
{
    enum class ParticipantKind
    {
        Male,
        Female,
        Futa,  // female base sex, and OStim counts the actor as having a penis (OStimSchlongifiedFaction)
        Creature
    };

    struct Participant
    {
        RE::ActorHandle handle;
        ParticipantKind kind{ ParticipantKind::Male };

        bool operator==(const Participant&) const = default;
    };

    // One running OStim thread and its actors, in OStim's position order.
    struct SceneInfo
    {
        int thread{ -1 };
        bool involvesPlayer{ false };
        // The thread is ending but its actors are still locked. OStim announces nothing before it has freed them
        // (its end fade fires no event, and the stop listener runs after the actors are freed), so this is never set.
        bool finishing{ false };
        std::vector<Participant> participants;

        bool operator==(const SceneInfo&) const = default;
    };

    // Every OStim scene in the game. One implementation per way of reaching OStim, picked at kDataLoaded.
    // Everything except event handling runs on the main thread.
    class ISceneProvider
    {
    public:
        virtual ~ISceneProvider() = default;

        // "OStim Standalone (native)", "OStim Standalone (events only)" or "none".
        [[nodiscard]] virtual std::string_view Name() const = 0;

        // Applies what OStim reported since the last call. Returns true when a scene started, ended or changed its cast.
        virtual bool Poll() = 0;

        // Forgets everything, for a game load.
        virtual void Reset() = 0;

        // True once after an OStim report arrived, as a hint to poll now.
        [[nodiscard]] virtual bool ConsumeDirty() = 0;

        // The scenes found by the last Poll().
        [[nodiscard]] virtual const std::vector<SceneInfo>& Scenes() const = 0;

        // Actors whose thread ended because OStim is restarting it with another cast, since the last call.
        [[nodiscard]] virtual std::vector<RE::FormID> TakeRestarting() = 0;

        // In a scene as of the last Poll().
        [[nodiscard]] virtual bool IsAnimating(RE::Actor* a_actor) const = 0;

        // The framework sets the IsNPC graph variable to 0 on locked actors and restores it on unlock.
        [[nodiscard]] virtual bool ManagesIsNPC() const = 0;
    };

    namespace Scene
    {
        // Asks OStim.dll for its native thread interface. Call once on kPostPostLoad.
        void RequestNativeInterface();

        // Picks the provider for what's installed and logs the choice. Call once on kDataLoaded.
        void Initialize();

        // The active provider. A no-op provider before Initialize or when OStim isn't usable.
        [[nodiscard]] ISceneProvider& Get();
    }
}
