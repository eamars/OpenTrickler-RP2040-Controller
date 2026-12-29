# For the next release's notes

What a change since the last release asks its notes to say, written when the change is made. Step 1 of a release (README) carries each item into its notes and empties this list.

- **ESP32-S3-Pico: a setting's save could fail, most often just after an update** ("Charge: not stored by the update"). No setting was lost, and a restart cleared it. The wait for the settings' chip was cut short when the task moved to the other core.
