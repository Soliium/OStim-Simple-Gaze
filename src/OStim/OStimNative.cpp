#include "OStim/OStimNative.h"

namespace osg
{
    void OStimNativeProvider::Init()
    {
        // ThreadInterface ABI 1, unchanged up to 7.5.2a.
        _threads->registerThreadStartListener(&_start);
        _threads->registerNodeChangedListener(&_sceneChanged);
        _threads->registerThreadStopListener(&_stop);
        logger::info("Scene: listening to OStim's thread start, scene change and stop");

        if (auto* source = SKSE::GetModCallbackEventSource()) {
            source->AddEventSink(this);
        } else {
            logger::warn("Scene: no SKSE mod callback source, gazes won't carry over when an actor joins or leaves");
        }
    }

    RE::BSEventNotifyControl OStimNativeProvider::ProcessEvent(const SKSE::ModCallbackEvent* a_event, RE::BSTEventSource<SKSE::ModCallbackEvent>*)
    {
        // Whatever thread closes the OStim thread: only updates the thread table.
        if (a_event && std::string_view(a_event->eventName.c_str()) == EndEvent) {
            if (const auto thread = core::ThreadIdFromArg(a_event->numArg)) {
                OnEndEvent(*thread, a_event->strArg.c_str());
            }
        }
        return RE::BSEventNotifyControl::kContinue;
    }

    void OStimNativeProvider::OnThread(Report a_report, OStim::Thread* a_thread)
    {
        if (!a_thread) {
            return;
        }
        const int id = a_thread->getThreadID();
        if (a_report == Report::End) {
            _table.OnEnd(id);
            MarkDirty();
            return;
        }

        // Position order, index 0 first. Reading formID is a plain field read of an actor OStim holds in
        // the scene; anything else waits for the main thread.
        std::vector<std::uint32_t> cast;
        const auto count = a_thread->getActorCount();
        cast.reserve(count);
        for (std::uint32_t i = 0; i < count; ++i) {
            auto* threadActor = a_thread->getActor(i);
            const auto* actor = threadActor ? static_cast<const RE::Actor*>(threadActor->getGameActor()) : nullptr;
            if (actor) {
                cast.push_back(actor->GetFormID());
            }
        }

        if (a_report == Report::Start) {
            // OStim's Thread::getCurrentNode() is null while the thread is still in startup.
            (void)_table.OnStart(id, std::move(cast), a_thread->getCurrentNode() != nullptr);
        } else {
            (void)_table.OnSceneChanged(id, std::move(cast));
        }
        MarkDirty();
    }
}
