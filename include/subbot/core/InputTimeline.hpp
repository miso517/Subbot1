#pragma once

#include "FrameStepper.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <span>
#include <vector>

namespace subbot::core {

struct BotInputEvent {
    FrameSubstep at{};
    std::uint64_t sequence = 0;
    std::uint8_t player = 1;
    bool down = false;
};

class InputTimeline {
public:
    // Events at the same frame/substep retain insertion order.
    [[nodiscard]] bool enqueue(
        FrameSubstep at,
        std::uint64_t substepsPerFrame,
        std::uint8_t player,
        bool down
    ) {
        if (substepsPerFrame == 0 || at.substep >= substepsPerFrame ||
            m_nextSequence == std::numeric_limits<std::uint64_t>::max()) {
            return false;
        }

        const BotInputEvent event{
            .at = at,
            .sequence = m_nextSequence++,
            .player = player,
            .down = down
        };

        const auto position = std::upper_bound(
            m_events.begin(),
            m_events.end(),
            event,
            [](const BotInputEvent& lhs, const BotInputEvent& rhs) {
                if (lhs.at == rhs.at) {
                    return lhs.sequence < rhs.sequence;
                }
                return lhs.at < rhs.at;
            }
        );

        m_events.insert(position, event);
        return true;
    }

    // The returned view remains valid until the timeline is modified.
    [[nodiscard]] std::span<const BotInputEvent> eventsAt(FrameSubstep at) const noexcept {
        const auto first = std::lower_bound(
            m_events.begin(),
            m_events.end(),
            at,
            [](const BotInputEvent& event, const FrameSubstep& stamp) {
                return event.at < stamp;
            }
        );

        const auto last = std::upper_bound(
            first,
            m_events.end(),
            at,
            [](const FrameSubstep& stamp, const BotInputEvent& event) {
                return stamp < event.at;
            }
        );

        if (first == last) {
            return {};
        }

        const auto offset = static_cast<std::size_t>(first - m_events.begin());
        const auto count = static_cast<std::size_t>(last - first);
        return std::span<const BotInputEvent>(m_events.data() + offset, count);
    }

    void discardBefore(FrameSubstep at) {
        const auto firstToKeep = std::lower_bound(
            m_events.begin(),
            m_events.end(),
            at,
            [](const BotInputEvent& event, const FrameSubstep& stamp) {
                return event.at < stamp;
            }
        );
        m_events.erase(m_events.begin(), firstToKeep);
    }

    void clear() noexcept {
        m_events.clear();
        m_nextSequence = 0;
    }

    [[nodiscard]] bool empty() const noexcept {
        return m_events.empty();
    }

    [[nodiscard]] std::size_t size() const noexcept {
        return m_events.size();
    }

private:
    std::vector<BotInputEvent> m_events;
    std::uint64_t m_nextSequence = 0;
};

} // namespace subbot::core
