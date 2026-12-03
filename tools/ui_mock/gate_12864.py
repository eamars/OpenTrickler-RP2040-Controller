"""
ADR-020's walk on the mini 12864: the servo gate set up by watching it, mocked for the owner before gate 5 builds it
(`.agents/skills/embedded-ui-design` is the guideline), in the menu's faces, grid and parts (menu_12864.py), onto
one sheet.

    venv\\Scripts\\python tools\\ui_mock\\gate_12864.py [--out <folder>]

The walk: a dialog lets the servos go so the person sets the gate half open by hand; Continue sends the first pulse,
each shutter at the middle of its stored ends. Then the four ends, one at a time, each on a slider: a job whose turn
acts, the cup's fill's screen (ADR-009), the knob moving that shutter alone 0.5 % a detent, the figure the servo's
position, a line saying what to do, the click Keep, which writes the end into the settings. Last, the speeds, tried by opening and closing
the gate, the speed rows the settings' own, and Save, the settings' save. Back anywhere asks before it discards, and
puts back what the walk wrote. Every screen is a kind and a part the menu has (the README, "One life cycle").

A position is the servo's, 0 to 100 % of its travel: 0 % the unit's shortest pulse (0.40 ms), 100 % its longest
(2.60 ms) (the owner, 2026-12-04). The settings show the ends so too; the EEPROM keeps them as before.

The figures are a unit never set up (shutter 0 closed 63.6 %, open 27.3 %; shutter 1 the other way round, the middle
45.5 %) whose gate the person finds closing at 63.0 and 26.5, open at 28.0 and 64.5.
"""
import argparse
import sys
from pathlib import Path

import menu_12864 as m
import parity_12864 as parity
import setup_12864 as setup
from panel import Panel, REPO, W, write_sheet

DEFAULT_OUT = REPO / "docs" / "developments_plans" / "ADR-020-servo_gate_tuning" / "mockups"



def check_width(text, font=None, room=W - 2):
    """Says a text wider than its room, as every text has a width (rule 9)."""
    font = font or m.TEXT
    if font.width(text) > room:
        print(f"too wide ({font.width(text)} of {room} px): {text!r}")


def slider(panel, end, position, words, title=m.title):
    """
    One end, set by the knob: the cup's fill's screen (calibration_12864.py's fill_job), a job whose turn acts. The
    title names the end and leads back (Back asks before it discards the walk); the figure is the servo's position, the
    slider's reading; the line says what to do; the click keeps the end, written into the settings, and goes on. No bar:
    the figure is the position, and a bar would be a part no screen has.

    Args:
        panel: the Panel.
        end: the end's name, as the settings name it ("Shutter 0 closed").
        position: the shutter's servo position now, 0 to 100 %.
        words: what the person does ("Turn until it just closes").
        title: the title band's drawing: the menu's, or the set-up's with the hotspot's mark.
    """
    check_width("< " + end, m.BOLD, W - 16)
    check_width(words)
    title(panel, end, back=True)
    m.figure(panel, f"{position:.1f}", "%")
    m.context(panel, words)
    m.softkeys(panel, "", "Keep", focus="right")


def speeds(panel, focus, trying=None, editing=None):
    """
    The last step, a control as the cleanup's (parity_12864.cleanup): the gate tried at its speeds, each speed the
    settings' own row, set in place as any row is; Save, the settings' save.

    Args:
        panel: the Panel.
        focus: the focused row (0 Try it, 1 and 2 the speeds), or "left" / "right" for a softkey.
        trying: "2 of 3" while the gate opens and closes, else None.
        editing: whether the focused row's value is being set.
    """
    m.title(panel, "Servo gate", back=True)
    items = [("Try it", trying or "", False), ("Closing speed", "3.0/s", False), ("Opening speed", "5.0/s", False)]
    parity.rows(panel, items, focus if isinstance(focus, int) else None, editing=bool(editing), shown=3)
    m.softkeys(panel, "Cancel", "Save", focus=focus if isinstance(focus, str) else None)


def screens():
    """
    Every screen of the walk, in the order a person meets them.

    Returns:
        (panels, captions).
    """
    out, caps = [], []

    def add(panel, caption):
        out.append(panel)
        caps.append(caption)

    # --- Where it starts
    p = Panel(); m.title(p, "Servo gate", back=True)
    m.rows(p, [("Fitted", "On", False), ("Set up", "", True), ("Check plugs", "", True), ("Shutters", "Closed", False)],
           1, total=10)
    add(p, "Settings > Servo gate: Set up, under Fitted")

    p = Panel(); m.title(p, "Servo gate", back=True)
    m.rows(p, [("Shutter 0 closed", "63.6%", False), ("Shutter 0 open", "27.3%", False),
               ("Shutter 1 closed", "27.3%", False), ("Shutter 1 open", "63.6%", False)], 0, first=4, total=10)
    add(p, "Its ends as rows, as now, in %")

    p = Panel(); m.title(p, "Servo gate")
    check_width("Set the gate half open")
    m.message(p, "Set the gate half open", "by hand first")
    m.softkeys(p, "Cancel", "Continue")
    add(p, "First: servos let go, set by hand")

    # --- The four ends
    p = Panel(); slider(p, "Shutter 0 closed", 45.5, "Turn until it just closes")
    add(p, "Starts where it is: half open")

    p = Panel(); slider(p, "Shutter 0 closed", 63.0, "Turn until it just closes")
    add(p, "0.5% a detent, shutter 0 alone")

    p = Panel(); slider(p, "Shutter 0 open", 63.0, "Turn until fully open")
    add(p, "Next end starts where the shutter is")

    p = Panel(); slider(p, "Shutter 0 open", 28.0, "Turn until fully open")
    add(p, "Kept exactly where it stops")

    p = Panel(); slider(p, "Shutter 1 closed", 26.5, "Turn until it just closes")
    add(p, "Shutter 1: the other way, as fitted")

    p = Panel(); slider(p, "Shutter 1 open", 64.5, "Turn until fully open")
    add(p, "The fourth end, then the speeds")

    # --- The speeds, tried, and Save
    p = Panel(); speeds(p, 0, trying="2 of 3")
    add(p, "Tried: opens and closes 3 times")

    p = Panel(); speeds(p, 1, editing=True)
    add(p, "A speed set in its row, 0.5 a detent")

    p = Panel(); speeds(p, "right")
    add(p, "Save: the settings' own save")

    p = Panel(); m.title(p, "Servo gate")
    m.message(p, "Discard what you set?", "Nothing is stored")
    m.softkeys(p, "Cancel", "Discard", focus="left")
    add(p, "Back, anywhere: asks; puts back")

    # --- In the set-up, after Motors, as the phone shows it
    p = Panel(); setup.title(p, "Set up: Servo gate")
    setup.lines(p, "Is a servo gate fitted?", "Answer on your phone.")
    m.softkeys(p, "Back", "", focus="left")
    add(p, "Set-up: its step after Motors")

    p = Panel(); slider(p, "Shutter 0 closed", 45.5, "Turn until it just closes", title=setup.title)
    add(p, "Set-up, set up by watching: the same walk")
    return out, caps


def check_screens():
    """
    The plugs' check, proposed (2026-12-04, for the owner's word): whether the servos are plugged as the stored ends
    say, seen in a few seconds and touching no stop. The servos let go and the gate set half open by hand, as the walk
    starts; then both shutters move slowly a little way from the middle toward their closed ends, never near an end,
    and the servos let go again; the person says which way they went. Both opened: the plugs are swapped, and Swap
    exchanges the two shutters' stored ends. Anything else: set it up by watching.

    Returns:
        (panels, captions).
    """
    out, caps = [], []

    def add(panel, caption):
        out.append(panel)
        caps.append(caption)

    p = Panel(); m.title(p, "Servo gate", back=True)
    m.rows(p, [("Fitted", "On", False), ("Set up", "", True), ("Check plugs", "", True), ("Shutters", "Closed", False)],
           2, total=8)
    add(p, "Settings > Servo gate: Check plugs")

    p = Panel(); m.title(p, "Check plugs")
    m.message(p, "Set the gate half open", "by hand first")
    m.softkeys(p, "Cancel", "Continue")
    add(p, "Servos let go, set by hand: as the walk")

    p = Panel(); m.title(p, "Check plugs")
    m.message(p, "Watch the gate", "It closes a little")
    m.softkeys(p, "Stop", "", focus="left")
    add(p, "Both a little toward closed, slowly")

    p = Panel(); check_width("< Which way?", m.BOLD, W - 16)
    m.title(p, "Which way?", back=True)
    m.rows(p, [("Both closed", "", False), ("Both opened", "", False), ("Not both the same", "", False)], 0)
    add(p, "Servos let go; the person answers")

    p = Panel(); m.title(p, "Check plugs")
    m.message(p, "The plugs match", "the ends stored")
    m.softkeys(p, "", "Done")
    add(p, "Both closed: nothing to change")

    p = Panel(); m.title(p, "Check plugs")
    check_width("Swap the stored ends?")
    m.message(p, "The plugs are swapped", "Swap the stored ends?")
    m.softkeys(p, "Cancel", "Swap")
    add(p, "Both opened: one Swap, then checked again")

    p = Panel(); m.title(p, "Check plugs")
    check_width("The ends do not match")
    m.message(p, "The ends do not match", "Set it up by watching")
    m.softkeys(p, "Cancel", "Set up")
    add(p, "Anything else: the walk finds all four")
    return out, caps


def main():
    """
    Draw the sheets, and each screen alone.

    Returns:
        The exit code.
    """
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT, help="the folder written")
    args = parser.parse_args()
    m.use_faces(m.DEFAULT_TEXT, m.DEFAULT_BOLD, m.DEFAULT_FIGURE)
    panels, captions = screens()
    write_sheet(args.out / "gate_12864.png", panels, captions, m.CAPTION)
    for idx, panel in enumerate(panels):
        write_sheet(args.out / "gate_screens" / f"{idx:02d}.png", [panel], scale=4, gap=8)
    print(f"{len(panels)} screens: {args.out / 'gate_12864.png'}")
    panels, captions = check_screens()
    write_sheet(args.out / "gate_check_12864.png", panels, captions, m.CAPTION)
    print(f"{len(panels)} screens: {args.out / 'gate_check_12864.png'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
