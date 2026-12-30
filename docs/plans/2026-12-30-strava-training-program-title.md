# Strava training program title

Default off; the existing Strava naming and Peloton description branches are unchanged when no additional title is supplied. The named program is kept on the loaded program object and captured against the session start before Stop clears the rows. The saved title is associated with its FIT path, and the historical-upload entry point never supplies it. The additional title uses the sport read from that FIT. Actual Peloton sessions do not supply a program title.

The snapshot title lives outside compressed training rows, including when a program is finished or missing. Snapshot version 4 reads versions 2 and 3, with an empty additional title for old snapshots. The RPE popup pending flag is consumed before a new session starts; a stale callback cannot save the new workout. A new workout closes the old rating popup (the previous session is saved without rating).

Regression tests in the existing WorkoutSnapshot/ToolTests suite cover the actual C++ title binding helper, Peloton, empty and disabled titles, different FITs, snapshot round-trip without rows, old snapshots and truncation. Full application execution, Android visual evidence, and end-to-end Strava upload are still pending. No merge before validation.
