# ADR-022: the owner's test with a real gate

Run after ADR-020's test (its `sign_off.md`), on the same ESP32, whose image carries both ADRs, once the walk has stored the gate's real ends. It needs powder in the hopper and the real scale: real throws, by your word.

The precharge's wait is proven on the Pico W already (each wait exactly the setting, 0 to 2,000 ms). What only a real gate shows is whether powder gets past it while it closes, which the throw's record gives as its `fall`: what landed after the fine stop, read after the precharge.

| # | Do | Passes when |
|---|---|---|
| 1 | Settings › Charge on the web: Precharge on, Precharge delay 500 (the default), the time and speed as you use them | Precharge delay shows between Precharge and Precharge time, 500 ms |
| 2 | Three throws at your usual target | Each ends as before ADR-022: the console says `Charge: precharge after 500 ms`; each throw's `fall` as you know it on this gate |
| 3 | Precharge delay 0; three throws | `precharge after 0 ms`. Whether `fall` grows is this gate's answer: a larger fall is the powder issue #45 describes; none means this servo closes within its command |
| 4 | Precharge delay back to 500, or longer if row 3 showed powder past the gate; Store | The throws' `fall` back as in row 2 |

Claude can run the throws and read the records (`GET /api/v1/charge/throws`) while you watch the gate, if you say so and the hopper holds powder.

A larger fall at 0 and none at 500 is the ADR's case proven; no difference at either is a pass too (the wait costs nothing it should not), and the release notes' default stands.
