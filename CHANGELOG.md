# Changelog

Our changes to this InfiniTime clone, newest first.

## 2026-12-22

### Added

- Padel app: a left swipe undoes the last point, up to 7 points back. The undo history is a ring
  buffer of 8 scores (no heap).
- Padel app: the score and undo history survive closing the app (static storage, 66 bytes); they
  are lost when the watch restarts. There is no way yet to start a new match without a restart.

### Changed

- Padel is now the first app in the launcher (`src/displayapp/apps/CMakeLists.txt`).

## 2026-12-21

### Added

- Padel app (`screens/Padel.{h,cpp}`, branch `padel-app`): keeps the score of a padel match. The
  main screen shows the current game (e.g. `30-40`) in the centre, and the sets (orange) and the
  games of the current set at the top; the left number is always "we", the right "they". A tap on
  the left half scores a point for us, on the right half for them.
    - **Scoring**: advantage scoring (`AD-40`), a set at 6 games with a 2-game lead, a tiebreak to 7
      at 6-6, best of 3 sets. Taps are ignored once the match is over.
    - **Font**: `A` and `D` added to `jetbrains_mono_76` for `AD`.
