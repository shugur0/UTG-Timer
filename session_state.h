#pragma once
// Clean top-banner-driven session & round state machine for UTG Timer v22:
//   - Gamemode (Timed Classic vs. Infinite Classic) is determined PURELY by reading the top
//     banner text ("classic" vs. "infinite classic"), NEVER by whether the countdown clock
//     below is readable. Dimming the timer with the commands list can NEVER flip the mode!
//   - Switching between the two modes (confirmed over 3 consecutive banner frames, or across
//     a map switch) resets the timer & session cleanly into the new mode.
//   - Normal Timed Classic rounds stay locked until the countdown clock touches 275s, count
//     toward `roundsPlayed` (1..2), hold in downtime between maps 1, and auto-end on Round 2.
//   - Infinite Classic starts live immediately, leaves `roundsPlayed` at 0, and shows the
//     match summary immediately when the round ends.

#include <chrono>
#include <cstdint>

namespace utg_speed {

constexpr int TIMED_LOCKOUT_START_SEC = 275;
constexpr int LB_CLASSIC_MAX_ROUNDS   = 2;
constexpr int MODE_SWITCH_CONFIRM_FRAMES = 3;

enum class RoundEndAction {
    None,
    EnterDowntime,   // Timed Classic rounds 1 (or aborted 90s round after prior counted rounds)
    CancelToIdle,    // Aborted 90s Timed Classic round before any round ever touched 275s
    AutoEndMatch     // Infinite Classic ended, OR Timed Classic finished Round 2!
};

enum class ModeSwitchEvent {
    None,
    SwitchedToTimedReset,    // Switched Infinite -> Timed Classic (timer reset!)
    SwitchedToInfiniteReset, // Switched Timed -> Infinite Classic (timer reset!)
    TouchedStart               // Timed Classic round touched 275s -> LIVE + round counted!
};

struct SessionState {
    bool active = false;             // True while a match/session is underway
    bool inRound = false;            // True while "classic" banner is visible
    bool manualPaused = false;
    bool heldAfterEnd = false;

    bool isTimedClassic = false;     // Determined strictly from top banner ("classic" vs "infinite classic")
    bool roundSawAboveStart = false;   // Saw clock > 275s (host set timer to 280s) on current round
    bool roundTouchedStart = false;    // Current Timed Classic round touched 275s -> LIVE!
    bool roundCounted = false;       // Current round has incremented `roundsPlayed`
    bool lastRoleWasRunner = true;

    int  roundsPlayed = 0;           // Counts ONLY normal Timed Classic rounds that touched 275s
    int  lastClockSec = -1;

    // Short consecutive-frame debounce for mode switching & 1-frame clock glitch filtering
    int  modeFlipStreak = 0;
    int  clockConsistentStreak = 0;
    int  prevCandClockSec = -1;

    std::chrono::milliseconds runnerTime{0};
    std::chrono::milliseconds taggerTime{0};
    std::chrono::milliseconds downtimeTime{0};      // Intermission & pre-275s lockout waits (not shown as pause)
    std::chrono::milliseconds midRoundPauseTime{0}; // Live-round pauses only ([F1], ESC menu, Alt-Tab)
    std::chrono::milliseconds endBufferTime{0};
    int lastValidSpeed = -1;
    int speedTotalFrames = 0;
    int speedValidFrames = 0;

    bool isPreStartLocked() const {
        return active && inRound && isTimedClassic && !roundTouchedStart;
    }

    bool isRoundLive() const {
        return active && inRound && (!isTimedClassic || roundTouchedStart);
    }

    // Returns false if speedometer was calibrated and match lasted >= 3s, yet fewer than 50% of
    // live frames produced a readable speed number (prevents sabotaged/covered speedometer passes).
    bool isSpeedVerified(bool speedCalibrated) const {
        if (!speedCalibrated) return false;
        if ((runnerTime + taggerTime).count() < 3000 || speedTotalFrames < 20) return true;
        return (speedValidFrames * 2 >= speedTotalFrames);
    }

    void startNewSession(bool timedClassic) {
        runnerTime            = std::chrono::milliseconds(0);
        taggerTime            = std::chrono::milliseconds(0);
        downtimeTime          = std::chrono::milliseconds(0);
        midRoundPauseTime     = std::chrono::milliseconds(0);
        endBufferTime         = std::chrono::milliseconds(0);
        lastValidSpeed        = -1;
        speedTotalFrames      = 0;
        speedValidFrames      = 0;
        active                = true;
        inRound               = true;
        manualPaused          = false;
        isTimedClassic        = timedClassic;
        roundSawAboveStart      = false;
        roundTouchedStart       = false;
        roundCounted          = false;
        roundsPlayed          = 0;
        lastClockSec          = -1;
        modeFlipStreak        = 0;
        clockConsistentStreak = 0;
        prevCandClockSec      = -1;
    }

    // Resumes after between-round downtime. If the next map switched modes (Timed <-> Infinite),
    // resets the session cleanly into the new mode and returns true.
    bool resumeNextRound(bool timedClassic) {
        if (timedClassic != isTimedClassic) {
            startNewSession(timedClassic);
            return true;
        }
        inRound               = true;
        roundSawAboveStart      = false;
        roundTouchedStart       = false;
        roundCounted          = false;
        lastClockSec          = -1;
        modeFlipStreak        = 0;
        clockConsistentStreak = 0;
        prevCandClockSec      = -1;
        endBufferTime         = std::chrono::milliseconds(0);
        return false;
    }

    void clearSession() {
        runnerTime            = std::chrono::milliseconds(0);
        taggerTime            = std::chrono::milliseconds(0);
        downtimeTime          = std::chrono::milliseconds(0);
        midRoundPauseTime     = std::chrono::milliseconds(0);
        endBufferTime         = std::chrono::milliseconds(0);
        lastValidSpeed        = -1;
        speedTotalFrames      = 0;
        speedValidFrames      = 0;
        active                = false;
        inRound               = false;
        manualPaused          = false;
        isTimedClassic        = false;
        roundSawAboveStart      = false;
        roundTouchedStart       = false;
        roundCounted          = false;
        roundsPlayed          = 0;
        lastClockSec          = -1;
        modeFlipStreak        = 0;
        clockConsistentStreak = 0;
        prevCandClockSec      = -1;
    }

    // Called every frame while the top banner ("classic" / "infinite classic") is visible.
    // Detects mode switches strictly from the banner text ("infinite" present or not).
    // Switching modes resets the timer cleanly!
    ModeSwitchEvent onBannerModeObserved(bool bannerIsTimedClassic) {
        if (!active || !inRound) return ModeSwitchEvent::None;

        if (bannerIsTimedClassic == isTimedClassic) {
            modeFlipStreak = 0;
            return ModeSwitchEvent::None;
        }

        if (++modeFlipStreak >= MODE_SWITCH_CONFIRM_FRAMES) {
            startNewSession(bannerIsTimedClassic);
            return bannerIsTimedClassic
                ? ModeSwitchEvent::SwitchedToTimedReset
                : ModeSwitchEvent::SwitchedToInfiniteReset;
        }
        return ModeSwitchEvent::None;
    }

    // Called during Timed Classic only to track the 280s -> 275s start gate.
    // Missing/dimmed clock frames are simply ignored and NEVER change `isTimedClassic`!
    ModeSwitchEvent onTimedClockPoll(bool hasClock, int clockSec) {
        if (!active || !inRound || !isTimedClassic) return ModeSwitchEvent::None;
        if (!hasClock || clockSec < 0 || clockSec > 350) {
            clockConsistentStreak = 0;
            prevCandClockSec      = -1;
            return ModeSwitchEvent::None;
        }

        if (clockConsistentStreak == 0) {
            clockConsistentStreak = 1;
            prevCandClockSec      = clockSec;
        } else {
            int drop = prevCandClockSec - clockSec;
            if (drop >= 0 && drop <= 2) {
                ++clockConsistentStreak;
                prevCandClockSec = clockSec;
            } else {
                // Jump (e.g. host typed /time 115 -> 88s jumped to 280s, or 1-frame glitch)
                clockConsistentStreak = 1;
                prevCandClockSec      = clockSec;
            }
        }

        // Require 2 consecutive consistent polls (~160ms) so a 1-frame glitch can't trigger 275s
        if (clockConsistentStreak < 2) return ModeSwitchEvent::None;

        lastClockSec = clockSec;
        if (clockSec > TIMED_LOCKOUT_START_SEC) {
            roundSawAboveStart = true;
        }

        if (!roundTouchedStart) {
            bool touchedStart = (clockSec == TIMED_LOCKOUT_START_SEC) ||
                              (roundSawAboveStart && clockSec <= TIMED_LOCKOUT_START_SEC && clockSec >= TIMED_LOCKOUT_START_SEC - 4);
            if (touchedStart) {
                roundTouchedStart = true;
                if (!roundCounted) {
                    roundCounted = true;
                    ++roundsPlayed;
                }
                return ModeSwitchEvent::TouchedStart;
            }
        }
        return ModeSwitchEvent::None;
    }

    // Called when the top-center "classic" banner disappears continuously for ROUND_END_BUFFER_MS.
    RoundEndAction onRoundBannerEnded() {
        if (!active || !inRound) return RoundEndAction::None;

        if (!isTimedClassic) {
            return RoundEndAction::AutoEndMatch;
        }

        if (roundCounted && roundsPlayed >= LB_CLASSIC_MAX_ROUNDS) {
            return RoundEndAction::AutoEndMatch;
        }

        if (roundsPlayed == 0) {
            clearSession();
            return RoundEndAction::CancelToIdle;
        }

        inRound               = false;
        roundSawAboveStart      = false;
        roundTouchedStart       = false;
        roundCounted          = false;
        modeFlipStreak        = 0;
        clockConsistentStreak = 0;
        prevCandClockSec      = -1;
        endBufferTime         = std::chrono::milliseconds(0);
        return RoundEndAction::EnterDowntime;
    }
};

} // namespace utg_speed
