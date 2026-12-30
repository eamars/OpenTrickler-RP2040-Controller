# For the next release's notes

What a change since the last release asks its notes to say, written when the change is made. Step 1 of a release (README) carries each item into its notes and empties this list.

- **An acceptance threshold of its own** (issue #170, ADR-026), in the charge settings, on the screen and on the web: how far from the target a throw is still good. The fine stop threshold now only says how far below the target the fine trickler stops, so stopping 0.04 early and accepting 0.01 go together. An updated unit starts with the acceptance at its own fine stop threshold.
- **A weight exactly on a limit is judged the same at every target:** 0.01 now means up to and including 0.01, by the weight as the screen shows it. Before, it depended on the target, and for some targets the fine trickler also stopped one scale step late.
- **For scripts on the API:** `fine_stop_threshold` no longer sets how a throw is judged; write `acceptance_threshold`.
