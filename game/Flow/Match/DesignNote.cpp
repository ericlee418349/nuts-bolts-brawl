#include "Match/DesignNote.hpp"

#include <array>

#include "Blueprint/Blueprint.hpp"
#include "Contest/ContestComponents.hpp"
#include "Rig/RigComponents.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

std::optional<u8> GetTallySlot(const HitWeapon& weapon) {
    switch (weapon.type) {
    case HitWeaponType::Part:
        return static_cast<u8>(weapon.part);
    case HitWeaponType::Core:
        return CORE_SLOT;
    case HitWeaponType::Trap:
    case HitWeaponType::Unknown:
        break;
    }
    return std::nullopt;
}

DesignNote CreateDesignNote(const PartTally& tally, const Contestant& c) {
    // The busiest slot; a part wins a tie with the core (every rig has a core).
    auto busiest = [](const std::array<u8, PART_SLOTS>& counts) {
        u8 best = 0;
        for (u8 s = 1; s < CORE_SLOT; ++s) {
            if (counts[s] > counts[best]) {
                best = s;
            }
        }
        return counts[CORE_SLOT] > counts[best] ? CORE_SLOT : best;
    };
    if (const u8 s = busiest(tally.knockouts); tally.knockouts[s] > 0) {
        return DesignNote{NoteType::Knockouts, s, tally.knockouts[s]};
    }
    if (c.longestAirSeconds >= NOTE_MIN_FLIGHT) {
        for (const PartType flier : {PartType::Thruster, PartType::Balloon}) {
            for (u32 i = 0; i < c.design.count; ++i) {
                if (c.design.nodes[i].type == flier) {
                    return DesignNote{NoteType::Flight, static_cast<u8>(flier), 0, c.longestAirSeconds};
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
    if (strikes >= NOTE_MIN_HITS) {
        return DesignNote{NoteType::Hits, striker, strikes};
    }
    // What carried the rig: nearly every rig rolls on wheels, so the part that sets a design
    // apart (thruster, balloon, piston, legs) is named when it did enough; then wheels, then
    // the bare core. A part wins a tie with the core.
    u8 carrier = CORE_SLOT;
    for (u8 s = 0; s < CORE_SLOT; ++s) {
        if (s != static_cast<u8>(PartType::Wheel) && tally.carried[s] > 0.0f &&
            tally.carried[s] >= tally.carried[carrier]) {
            carrier = s;
        }
    }
    if (carrier == CORE_SLOT || tally.carried[carrier] < NOTE_MIN_CARRY) {
        const u8 wheel = static_cast<u8>(PartType::Wheel);
        carrier = tally.carried[wheel] > 0.0f && tally.carried[wheel] >= tally.carried[CORE_SLOT] ? wheel
                                                                                                  : CORE_SLOT;
    }
    if (tally.carried[carrier] >= NOTE_MIN_CARRY) {
        return DesignNote{NoteType::Carried, carrier, 0, 0.0f, tally.carried[carrier]};
    }
    if (tally.picks > 0) {
        return DesignNote{NoteType::Picks, 0, tally.picks};
    }
    if (tally.breaks >= NOTE_MIN_BREAKS && c.isEliminated == 0) {
        return DesignNote{NoteType::Battered, 0, tally.breaks};
    }
    return {};
}

} // namespace nuts_bolts::game
