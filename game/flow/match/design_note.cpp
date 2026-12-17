#include "match/design_note.hpp"

#include <array>

#include "blueprint/blueprint.hpp"
#include "event/event_components.hpp"
#include "rig/rig_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

u32 tallySlot(u8 part) {
    if (part == kBodyPart) {
        return kCoreSlot;
    }
    return part < kPartTypeCount ? part : kPartSlots;
}

DesignNote designNote(const PartTally& tally, const Contestant& c) {
    // The busiest slot; a part wins a tie with the core (every rig has a core).
    auto busiest = [](const std::array<u8, kPartSlots>& counts) {
        u8 best = 0;
        for (u8 s = 1; s < kCoreSlot; ++s) {
            if (counts[s] > counts[best]) {
                best = s;
            }
        }
        return counts[kCoreSlot] > counts[best] ? kCoreSlot : best;
    };
    if (const u8 s = busiest(tally.kos); tally.kos[s] > 0) {
        return DesignNote{NoteKind::Knockouts, s, tally.kos[s]};
    }
    if (c.longestAir >= kNoteMinFlight) {
        for (const PartType flier : {PartType::Thruster, PartType::Balloon}) {
            for (u32 i = 0; i < c.design.count; ++i) {
                if (c.design.nodes[i].type == flier) {
                    return DesignNote{NoteKind::Flight, static_cast<u8>(flier), 0, c.longestAir};
                }
            }
        }
    }
    // Hits only tell of a part built to strike: wheels and the core touch rivals all the time.
    u8 striker = 0;
    u8 strikes = 0;
    for (const PartType p : {PartType::Glove, PartType::Paddle, PartType::Spinner, PartType::Piston}) {
        if (tally.hits[static_cast<u32>(p)] > strikes) {
            striker = static_cast<u8>(p);
            strikes = tally.hits[static_cast<u32>(p)];
        }
    }
    if (strikes >= kNoteMinHits) {
        return DesignNote{NoteKind::Hits, striker, strikes};
    }
    // What carried the rig: nearly every rig rolls on wheels, so the part that sets a design
    // apart (thruster, balloon, piston, legs) is named when it did enough; then wheels, then
    // the bare core. A part wins a tie with the core.
    u8 carrier = kCoreSlot;
    for (u8 s = 0; s < kCoreSlot; ++s) {
        if (s != static_cast<u8>(PartType::Wheel) && tally.carried[s] > 0.0f &&
            tally.carried[s] >= tally.carried[carrier]) {
            carrier = s;
        }
    }
    if (carrier == kCoreSlot || tally.carried[carrier] < kNoteMinCarry) {
        const u8 wheel = static_cast<u8>(PartType::Wheel);
        carrier = tally.carried[wheel] > 0.0f && tally.carried[wheel] >= tally.carried[kCoreSlot] ? wheel
                                                                                                  : kCoreSlot;
    }
    if (tally.carried[carrier] >= kNoteMinCarry) {
        return DesignNote{NoteKind::Carried, carrier, 0, 0.0f, tally.carried[carrier]};
    }
    if (tally.picks > 0) {
        return DesignNote{NoteKind::Picks, 0, tally.picks};
    }
    if (tally.breaks >= kNoteMinBreaks && c.eliminated == 0) {
        return DesignNote{NoteKind::Battered, 0, tally.breaks};
    }
    return {};
}

} // namespace nuts_bolts::game
