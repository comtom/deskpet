# Task: Rotary encoder imprecision

Status: open — investigation complete, no changes made yet.

Symptom: encoder response is imprecise (missed detents, phantom steps, occasional wrong-direction jumps).

## Investigation summary

Full input path inspected: ISR (`src/inputs.cpp`), event queue/poll, consumption in `loop()` (`src/main.cpp`), and blocking sections that starve polling. The counting model itself is sound — one CLK falling edge per detent is correct for a KY-040-class encoder, the `volatile int32_t encPos` + delta handoff is fine, and the ISR is fast enough (`digitalRead`/`micros` only).

Most likely causes, ranked:

## 1. Debounce latches bounce edges — missed + phantom steps

`src/inputs.cpp:11-24`:

```cpp
void IRAM_ATTR onEncEdge() {
  uint32_t now = micros();
  if (now - lastEdgeTime < ENC_DEBOUNCE_US) return;  // 500 us
  lastEdgeTime = now;                                 // only updated on accepted edge
  bool dt = digitalRead(ENC_DT);
  if (dt) encPos++; else encPos--;
}
```

The filter enforces a minimum interval between *accepted* edges; it does not wait for the signal to settle. Mechanical detent bounce runs ~1–5 ms, but the window is only 0.5 ms. Two failure modes:

- A bounce edge arrives first and is accepted as a step; the real transition comes <500 µs later and is dropped → **missed detent**.
- A bounce burst wider than 500 µs lets a second spurious edge through → **phantom / double step**.

Both modes fire intermittently, which matches "imprecise" rather than consistently broken.

## 2. Queue overflow silently eats steps

`src/inputs.cpp:35-41` (`enqueue`) and `43-52` (delta expansion in `poll`).

`QUEUE = 8`. `poll()` converts the entire accumulated delta into individual events in one call; `enqueue()` drops events when the queue is full; and `lastPos_` is advanced to the new position regardless → dropped counts are never recovered.

Triggers:

- Fast flick: more than 8 detents between two polls (loop runs at ~25 fps) — easy to hit with a quick flick.
- Blocked main loop: `retryNTPSync()` (`src/main.cpp:74,82`) spins on `delay(500)` / `delay(100)` for up to ~15 s total while on the INFO screen; the DHT read blocks ~5 ms every 3 s. During any block `encPos` accumulates freely in the ISR, then a single `poll()` tries to enqueue e.g. 30 events and only 8 survive.

Observable symptom: rotated N detents but the screen moved fewer (or exactly 8).

## 3. Direction sampled on one edge with no confirmation

`src/inputs.cpp:16-23`. DT is read once, at the CLK falling edge. Cheap encoders have phase skew between channels; if DT is mid-transition at that instant (or both channels bounce together), the direction misreads → occasional **backward step**. There is no second-edge cross-check.

## 4. Pull-up/pull-down conflict on DT — verify on the board

`src/inputs.cpp:30` vs the comment at line 4. The code calls `pinMode(ENC_DT, INPUT_PULLUP)` while the in-file comment claims the hardware has external pull-downs (R2, R3) on CLK/DT. If both exist, DT's idle voltage sits at a divider point (the ESP32 internal pullup is only ~45 kΩ), giving a marginal threshold with little noise margin → jittery `digitalRead()` → phantom edges and wrong direction.

Note: `AGENTS.md` says "ENC_DT is INPUT_PULLUP, not external pullup", which contradicts the code comment. One of them is stale; check the actual board schematic.

## Minor

- A single clean CLK glitch (EMI) counts as a step; the debounce window does not catch isolated glitches.
- `AGENTS.md` says the interrupt is on RISING; the code uses FALLING (`src/inputs.cpp:29`). Functionally fine, docs are stale.

## Verification plan (before fixing)

1. Log poll deltas with timestamps to serial and flick the encoder:
   - deltas of 2+ per detent → cause 1 or 3;
   - plateaus at exactly 8 events after a block/fast spin → cause 2.
2. Measure real bounce width: temporarily route DT to a second pin's interrupt and log `micros()` per edge. If bursts exceed 500 µs, cause 1 is confirmed and the window is too small / wrong strategy.
3. Multimeter or oscilloscope on DT at idle: if it is not a clean 0 V or 3.3 V, cause 4 is present.

## Fix directions (for later)

- Settle-based debounce: accept an edge only after the level has been stable for X µs; or switch to a full two-channel quadrature state machine (both edges of A and B → 4× resolution and self-consistent direction).
- Per-poll event cap that does not advance `lastPos_` past what was actually enqueued, so remaining counts carry over instead of being dropped.
- Resolve the DT pull conflict (pick one: internal pullup or external pulldown) after checking the board.
