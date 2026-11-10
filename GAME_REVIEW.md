# Game Review

The human played Black; the engine played White. The score appears legal through `28.Qe5+`. The game is unfinished: Black still has to answer the check, and no result is recorded.

## Main issues

### Black

- **4...a3?!** The pawn advanced from a4 onto a square controlled by White's b-pawn. `5.bxa3` wins it without compensation.
- **11...b5?!** After `12.axb5 cxb5 13.Rxb5`, Black loses both the b- and c-pawns for White's a-pawn. This gives White another net pawn.
- **19...f6?!** The f-pawn moved onto the bishop's diagonal from h4. After `24.Bxf6`, the bishop also attacks Black's queen on d8 along f6–e7–d8.
- **24...Rxd7??** This ignores the queen threat. `24...Qxf6!` appears to capture the bishop safely; in the game, `25.Bxd8` wins Black's queen.
- **25...Rxd5** is a reasonable practical reply after the queen is lost: it takes White's rook and threatens the bishop on d8.

### White engine

- **26.Qe2?!** leaves the bishop on d8 for Black's rook to take with `26...Rxd8`. A candidate such as `26.Bc7` appears to move the bishop off the rook's file while making `...Rxd8` unsafe, and deserves comparison in a deeper analysis. White remains materially ahead after the game move because of the earlier queen win, but gives back material.

## Takeaway

Black's main tactical miss was failing to notice that `24.Bxf6` attacked the queen and that the bishop itself could be captured with `...Qxf6`. The engine found the queen-winning continuation after Black's reply, then appears to have missed a safer bishop retreat on move 26. The final check `28.Qe5+` is not checkmate by itself; the game score needs Black's response before the result can be assessed.
